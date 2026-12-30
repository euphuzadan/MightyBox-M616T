#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <libavcodec/bsf.h>
#include "channel_io.h"
#include "codec_rules.h"
#include "key_search.h"
#include "media_input.h"
#include "media_lines.h"
#include "media_tracks.h"
#include "remux.h"
#include "sound_converter.h"
#include "sound_groups.h"
#include "stream_clock.h"
#include "text_lines.h"

#define OUTPUT_BUFFER_BYTES (188 * 174)
#define KEY_PICTURE_PATIENCE 600
#define UNKNOWN_DELAY_US 200000
#define OLD_MPEG4_FILTERS "mpeg4_unpack_bframes,dump_extra=freq=keyframe"

struct remux {
  AVFormatContext *input;
  AVFormatContext *output;
  AVStream *video_out;
  AVStream *audio_out;
  AVBSFContext *video_filter;
  struct sound_converter *converter;
  struct sound_groups groups;
  int video_in;
  int audio_in;
  int subtitle_in;
  int stream_file;
  int lines_file;
  int64_t origin;
  int64_t lead;
  int started;
  int64_t start_us;
  int64_t last_us;
  int passed_before_key;
  int64_t after_us;
  int64_t place_us;
  int went_forward;
  int at_known_key;
  int64_t last_key_byte;
  struct key_search search;
  int64_t last_dts[2];
  char title[TEXT_TITLE_LIMIT];
  int follows_clock;
  struct stream_clock clock;
};

static int choose_streams(struct remux *remux, const struct remux_choice *choice);
static int open_output(struct remux *remux);
static int add_video(struct remux *remux);
static int add_audio(struct remux *remux);
static int copy_stream(struct remux *remux, int from, AVStream **out);
static void go_to(struct remux *remux, const struct remux_choice *choice);
static void search_place(struct remux *remux);
static int known_key_missed(struct remux *remux, int64_t us);
static int look_before_end(struct remux *remux);
static int went_back(struct remux *remux, const AVPacket *packet);
static void follow_clock(struct remux *remux, AVPacket *packet);
static int take_packet(struct remux *remux, AVPacket *packet);
static int take_video(struct remux *remux, AVPacket *packet);
static int key_before_place(const struct remux *remux, const AVPacket *packet);
static int take_audio(struct remux *remux, AVPacket *packet);
static int write_group(void *context, AVPacket *packet);
static int write_converted(void *context, AVPacket *packet);
static int write_packet(struct remux *remux, AVPacket *packet, AVRational from, AVStream *out);
static int order_packet(struct remux *remux, AVPacket *packet, AVRational base, int which);
static int64_t time_of(const struct remux *remux, const AVPacket *packet);
static void note_start(struct remux *remux, int64_t us);
static void note_key_byte(const struct remux *remux, const AVPacket *packet);
static int write_stream(void *context, const uint8_t *data, int size);
static void close_all(struct remux *remux);
static void pass_title(struct remux *remux);

int remux_run(AVFormatContext *input, const struct remux_choice *choice, int stream_file,
  int lines_file) {
  struct remux remux = {.input = input, .stream_file = stream_file, .lines_file = lines_file,
    .origin = media_tracks_origin(input), .lead = REMUX_LEAD_MS * 1000LL,
    .last_dts = {AV_NOPTS_VALUE, AV_NOPTS_VALUE},
    .follows_clock = choice->names_kind};
  if (choice->after_ms > 0) remux.after_us = remux.origin + (choice->after_ms + 1) * 1000;
  int result = choose_streams(&remux, choice);
  if (!result && choice->names_kind) media_lines_kind(lines_file, remux.video_in >= 0);
  if (choice->sound_only && remux.video_in >= 0) result = -1;
  if (!result) result = open_output(&remux);
  AVPacket *packet = result ? NULL : av_packet_alloc();
  if (packet) go_to(&remux, choice);
  while (packet && result >= 0) {
    alarm(REMUX_STUCK_SECONDS);
    result = av_read_frame(input, packet);
    if (result >= 0 && remux.follows_clock) follow_clock(&remux, packet);
    if (result >= 0) result = take_packet(&remux, packet);
    else if (result == AVERROR_EOF && look_before_end(&remux)) result = 0;
    av_packet_unref(packet);
    if (remux.started) pass_title(&remux);
  }
  const int whole = packet && result == AVERROR_EOF;
  if (whole) sound_groups_finish(&remux.groups, write_group, &remux);
  if (whole) av_write_trailer(remux.output);
  const int finished = whole && !choice->live;
  if (finished) {
    media_lines_note(lines_file, "end", (remux.last_us - remux.origin) / 1000);
  }
  av_packet_free(&packet);
  close_all(&remux);
  return finished ? 0 : -1;
}

static int choose_streams(struct remux *remux, const struct remux_choice *choice) {
  struct media_tracks tracks;
  media_tracks_read(remux->input, &tracks);
  const int audio = choice->audio == REMUX_CHOOSE_AUDIO
    ? media_tracks_first_audio(remux->input, &tracks)
    : choice->audio;
  remux->video_in = tracks.video;
  remux->audio_in = audio >= 0 && audio < tracks.audio_count ? tracks.audio[audio] : -1;
  remux->subtitle_in = choice->subtitle >= 0 && choice->subtitle < tracks.subtitle_count
    ? tracks.subtitles[choice->subtitle]
    : -1;
  if (tracks.video_refusal || (remux->video_in < 0 && remux->audio_in < 0)) return -1;
  for (int i = 0; i < (int)remux->input->nb_streams; i++) {
    const int wanted = i == remux->video_in || i == remux->audio_in || i == remux->subtitle_in;
    if (!wanted) remux->input->streams[i]->discard = AVDISCARD_ALL;
  }
  return 0;
}

static int open_output(struct remux *remux) {
  if (avformat_alloc_output_context2(&remux->output, NULL, "mpegts", NULL) < 0) return -1;
  uint8_t *buffer = av_malloc(OUTPUT_BUFFER_BYTES);
  if (!buffer) return -1;
  remux->output->pb = avio_alloc_context(buffer, OUTPUT_BUFFER_BYTES, 1, remux, NULL,
    write_stream, NULL);
  if (!remux->output->pb) return -1;
  remux->output->flags |= AVFMT_FLAG_CUSTOM_IO;
  if (remux->video_in >= 0 && add_video(remux)) return -1;
  if (remux->audio_in >= 0 && add_audio(remux) && remux->video_in < 0) return -1;
  AVDictionary *options = NULL;
  av_dict_set(&options, "mpegts_flags", "system_b", 0);
  remux->output->max_delay = 0;
  const int result = avformat_write_header(remux->output, &options);
  av_dict_free(&options);
  return result < 0 ? -1 : 0;
}

static int add_video(struct remux *remux) {
  if (copy_stream(remux, remux->video_in, &remux->video_out)) return -1;
  const AVStream *in = remux->input->streams[remux->video_in];
  if (in->codecpar->codec_id != AV_CODEC_ID_MPEG4) return 0;
  if (av_bsf_list_parse_str(OLD_MPEG4_FILTERS, &remux->video_filter) < 0) return -1;
  if (avcodec_parameters_copy(remux->video_filter->par_in, in->codecpar) < 0) return -1;
  remux->video_filter->time_base_in = in->time_base;
  if (av_bsf_init(remux->video_filter) < 0) return -1;
  if (avcodec_parameters_copy(remux->video_out->codecpar, remux->video_filter->par_out) < 0) {
    return -1;
  }
  remux->video_out->codecpar->codec_tag = 0;
  return 0;
}

static int add_audio(struct remux *remux) {
  const AVStream *in = remux->input->streams[remux->audio_in];
  const enum codec_action action = codec_audio_action(in->codecpar, remux->video_in >= 0);
  if (action == CODEC_COPY) {
    const int grouped = in->codecpar->codec_id == AV_CODEC_ID_AC3;
    if (grouped && sound_groups_open(&remux->groups, in->codecpar->sample_rate, in->time_base)) {
      return -1;
    }
    return copy_stream(remux, remux->audio_in, &remux->audio_out);
  }
  if (action == CODEC_CONVERT) {
    remux->converter = sound_converter_open(in->codecpar, in->time_base,
      remux->video_in >= 0);
  }
  if (!remux->converter) {
    remux->audio_in = -1;
    return -1;
  }
  remux->audio_out = avformat_new_stream(remux->output, NULL);
  if (!remux->audio_out) return -1;
  return avcodec_parameters_from_context(remux->audio_out->codecpar,
    sound_converter_output(remux->converter)) < 0;
}

static int copy_stream(struct remux *remux, int from, AVStream **out) {
  *out = avformat_new_stream(remux->output, NULL);
  if (!*out) return -1;
  const AVStream *in = remux->input->streams[from];
  if (avcodec_parameters_copy((*out)->codecpar, in->codecpar) < 0) return -1;
  (*out)->codecpar->codec_tag = 0;
  (*out)->time_base = in->time_base;
  return 0;
}

static void go_to(struct remux *remux, const struct remux_choice *choice) {
  if (choice->from_ms <= 0) return;
  alarm(REMUX_STUCK_SECONDS);
  remux->place_us = remux->origin + choice->from_ms * 1000;
  remux->at_known_key = choice->at_byte > 0 && remux->video_in >= 0 &&
    key_search_keeps_byte(remux->input) && !key_search_go_to_byte(remux->input, choice->at_byte);
  if (!remux->at_known_key) search_place(remux);
}

static void search_place(struct remux *remux) {
  remux->at_known_key = 0;
  if (remux->video_in >= 0) {
    key_search_begin(&remux->search, remux->input, remux->origin, remux->place_us);
  }
  if (!remux->search.active) key_search_go(remux->input, remux->place_us);
}

static int look_before_end(struct remux *remux) {
  if (remux->started) return 0;
  if (remux->at_known_key) {
    search_place(remux);
    return 1;
  }
  if (remux->search.active) {
    key_search_back(&remux->search);
    return 1;
  }
  if (!remux->went_forward) return 0;
  remux->went_forward = 0;
  remux->at_known_key = remux->last_key_byte > 0 &&
    !key_search_go_to_byte(remux->input, remux->last_key_byte);
  if (!remux->at_known_key) search_place(remux);
  return 1;
}

static int known_key_missed(struct remux *remux, int64_t us) {
  if (!remux->at_known_key) return 0;
  if (us > remux->place_us) {
    search_place(remux);
    return 1;
  }
  remux->at_known_key = 0;
  remux->after_us = 0;
  return 0;
}

static int went_back(struct remux *remux, const AVPacket *packet) {
  const int64_t us = time_of(remux, packet);
  const int64_t after = remux->after_us;
  remux->after_us = 0;
  if (!after || us > after) return 0;
  remux->search.active = 0;
  if (key_search_keeps_byte(remux->input)) remux->last_key_byte = packet->pos;
  remux->went_forward = !key_search_none_after(remux->input, packet->stream_index, after) &&
    avformat_seek_file(remux->input, -1, after, after, INT64_MAX, 0) >= 0;
  if (!remux->went_forward) search_place(remux);
  return 1;
}

static void follow_clock(struct remux *remux, AVPacket *packet) {
  const int video = packet->stream_index == remux->video_in;
  if (!video && packet->stream_index != remux->audio_in) return;
  const AVRational base = remux->input->streams[packet->stream_index]->time_base;
  const int64_t stamp = packet->dts == AV_NOPTS_VALUE ? packet->pts : packet->dts;
  if (stamp == AV_NOPTS_VALUE) return;
  const int64_t moved_us = stream_clock_move(&remux->clock, !video,
    av_rescale_q(stamp, base, AV_TIME_BASE_Q), av_rescale_q(packet->duration, base, AV_TIME_BASE_Q));
  const int64_t moved = av_rescale_q(moved_us, AV_TIME_BASE_Q, base);
  if (packet->pts != AV_NOPTS_VALUE) packet->pts += moved;
  if (packet->dts != AV_NOPTS_VALUE) packet->dts += moved;
}

static int take_packet(struct remux *remux, AVPacket *packet) {
  if (!remux->started && key_search_ends(&remux->search)) return 0;
  if (packet->stream_index == remux->video_in) return take_video(remux, packet);
  if (packet->stream_index == remux->audio_in) return take_audio(remux, packet);
  if (packet->stream_index == remux->subtitle_in) {
    media_lines_cue(remux->lines_file, remux->input->streams[packet->stream_index], packet,
      remux->origin);
  }
  return 0;
}

static int take_video(struct remux *remux, AVPacket *packet) {
  const AVRational base = remux->input->streams[remux->video_in]->time_base;
  if (!remux->started) {
    const int64_t decode_us = packet->dts == AV_NOPTS_VALUE
      ? time_of(remux, packet)
      : av_rescale_q(packet->dts, base, AV_TIME_BASE_Q);
    if (key_search_refuses(&remux->search, key_before_place(remux, packet), decode_us)) return 0;
    const int key = packet->flags & AV_PKT_FLAG_KEY ||
      ++remux->passed_before_key > KEY_PICTURE_PATIENCE;
    if (!key || time_of(remux, packet) == AV_NOPTS_VALUE) return 0;
    if (known_key_missed(remux, time_of(remux, packet))) return 0;
    if (went_back(remux, packet)) return 0;
    note_start(remux, time_of(remux, packet));
    note_key_byte(remux, packet);
  }
  if (!remux->video_filter) return write_packet(remux, packet, base, remux->video_out);
  int result = av_bsf_send_packet(remux->video_filter, packet);
  while (result >= 0 && !av_bsf_receive_packet(remux->video_filter, packet)) {
    result = write_packet(remux, packet, base, remux->video_out);
    av_packet_unref(packet);
  }
  return result < 0 && result != AVERROR(EAGAIN) && result != AVERROR_INVALIDDATA ? result : 0;
}

static int key_before_place(const struct remux *remux, const AVPacket *packet) {
  const int64_t us = time_of(remux, packet);
  return packet->flags & AV_PKT_FLAG_KEY && us != AV_NOPTS_VALUE && us <= remux->place_us;
}

static int take_audio(struct remux *remux, AVPacket *packet) {
  const int64_t us = time_of(remux, packet);
  if (!remux->started && remux->video_in >= 0) return 0;
  if (!remux->started && us != AV_NOPTS_VALUE) note_start(remux, us);
  if (us != AV_NOPTS_VALUE && us < remux->start_us) return 0;
  if (remux->converter) {
    return sound_converter_take(remux->converter, packet, write_converted, remux);
  }
  if (remux->groups.waiting) {
    return sound_groups_take(&remux->groups, packet, write_group, remux);
  }
  return write_group(remux, packet);
}

static int write_group(void *context, AVPacket *packet) {
  struct remux *remux = context;
  return write_packet(remux, packet, remux->input->streams[remux->audio_in]->time_base,
    remux->audio_out);
}

static int write_converted(void *context, AVPacket *packet) {
  struct remux *remux = context;
  return write_packet(remux, packet, packet->time_base, remux->audio_out);
}

static int write_packet(struct remux *remux, AVPacket *packet, AVRational from, AVStream *out) {
  if (packet->pts == AV_NOPTS_VALUE) packet->pts = packet->dts;
  if (packet->pts == AV_NOPTS_VALUE || order_packet(remux, packet, from, out->index)) return 0;
  const int64_t us = av_rescale_q(packet->pts, from, AV_TIME_BASE_Q);
  if (us > remux->last_us) remux->last_us = us;
  const int64_t moved = av_rescale_q(remux->lead - remux->origin, AV_TIME_BASE_Q, from);
  packet->pts += moved;
  packet->dts += moved;
  av_packet_rescale_ts(packet, from, out->time_base);
  packet->stream_index = out->index;
  packet->pos = -1;
  const int result = av_interleaved_write_frame(remux->output, packet);
  return result == AVERROR(EINVAL) || result == AVERROR_INVALIDDATA ? 0 : result;
}

static int order_packet(struct remux *remux, AVPacket *packet, AVRational base, int which) {
  int64_t *last = &remux->last_dts[which];
  const int64_t delay = av_rescale_q(UNKNOWN_DELAY_US, AV_TIME_BASE_Q, base);
  if (packet->dts == AV_NOPTS_VALUE) {
    packet->dts = *last == AV_NOPTS_VALUE ? packet->pts - delay : *last + 1;
  }
  if (*last != AV_NOPTS_VALUE && packet->dts <= *last) packet->dts = *last + 1;
  if (packet->dts > packet->pts) return -1;
  *last = packet->dts;
  return 0;
}

static int64_t time_of(const struct remux *remux, const AVPacket *packet) {
  const int64_t stamp = packet->pts == AV_NOPTS_VALUE ? packet->dts : packet->pts;
  return stamp == AV_NOPTS_VALUE ? stamp
    : av_rescale_q(stamp, remux->input->streams[packet->stream_index]->time_base, AV_TIME_BASE_Q);
}

static void note_start(struct remux *remux, int64_t us) {
  remux->started = 1;
  media_input_plays();
  remux->start_us = us;
  remux->last_us = us;
  media_lines_note(remux->lines_file, "start", (us - remux->origin) / 1000);
}

static void note_key_byte(const struct remux *remux, const AVPacket *packet) {
  const int known = packet->flags & AV_PKT_FLAG_KEY && packet->pos > 0;
  if (known && key_search_keeps_byte(remux->input)) {
    media_lines_note(remux->lines_file, "byte", packet->pos);
  }
}

static int write_stream(void *context, const uint8_t *data, int size) {
  const struct remux *remux = context;
  alarm(0);
  const int failed = channel_write(remux->stream_file, data, (size_t)size);
  alarm(REMUX_STUCK_SECONDS);
  return failed ? AVERROR(EPIPE) : size;
}

static void pass_title(struct remux *remux) {
  char title[TEXT_TITLE_LIMIT];
  if (media_input_take_title(title, sizeof title) || !strcmp(title, remux->title)) return;
  memcpy(remux->title, title, sizeof title);
  media_lines_title(remux->lines_file, title);
}

static void close_all(struct remux *remux) {
  sound_converter_close(&remux->converter);
  sound_groups_close(&remux->groups);
  av_bsf_free(&remux->video_filter);
  if (!remux->output) return;
  if (remux->output->pb) av_freep(&remux->output->pb->buffer);
  avio_context_free(&remux->output->pb);
  avformat_free_context(remux->output);
}

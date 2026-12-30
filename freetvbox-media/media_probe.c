#include <string.h>
#include "codec_rules.h"
#include "media_probe.h"
#include "media_tracks.h"
#include "text_lines.h"

#define TAG_TEXT 256
#define LONGEST_TEXT 1024

static void write_video(const AVFormatContext *input, const struct media_tracks *tracks,
  FILE *out);
static void write_audio(const AVFormatContext *input, const struct media_tracks *tracks,
  FILE *out);
static void write_subtitles(const AVFormatContext *input, const struct media_tracks *tracks,
  FILE *out);
static void write_marks(int disposition, FILE *out);
static void write_tag(const AVDictionary *tags, const char *tag, FILE *out);
static void write_text(const char *name, const char *text, FILE *out);
static const char *refusal_of(const struct media_tracks *tracks, int plays_sound);

void media_probe_write_refusal(const char *refusal, FILE *out) {
  fprintf(out, "{\"kind\":\"none\",\"plays\":false,\"refusal\":\"%s\",\"length_ms\":0}\n", refusal);
}

const char *media_probe_refusal(const AVFormatContext *input, const char *site_refusal) {
  struct media_tracks tracks;
  media_tracks_read(input, &tracks);
  const int nothing = tracks.video < 0 && !tracks.audio_count;
  if (nothing && site_refusal) return site_refusal;
  return refusal_of(&tracks, media_tracks_first_audio(input, &tracks) >= 0);
}

void media_probe_write(const AVFormatContext *input, const struct media_probe_source *source,
  FILE *out) {
  struct media_tracks tracks;
  media_tracks_read(input, &tracks);
  const int first_audio = media_tracks_first_audio(input, &tracks);
  const char *refusal = media_probe_refusal(input, source->refusal);
  const long long length_ms = input->duration == AV_NOPTS_VALUE ? 0 : input->duration / 1000;
  fprintf(out, "{\"kind\":\"%s\",\"plays\":%s,\"refusal\":\"%s\",\"length_ms\":%lld",
    tracks.video >= 0 ? "video" : tracks.audio_count ? "music" : "none", refusal ? "false" : "true",
    refusal ? refusal : "", length_ms);
  write_tag(input->metadata, "title", out);
  write_tag(input->metadata, "artist", out);
  write_tag(input->metadata, "album", out);
  if (source->station[0]) write_text("station", source->station, out);
  if (source->captions[0]) write_text("captions", source->captions, out);
  write_video(input, &tracks, out);
  fprintf(out, ",\"first_audio\":%d", first_audio);
  write_audio(input, &tracks, out);
  write_subtitles(input, &tracks, out);
  fprintf(out, "}\n");
}

static void write_video(const AVFormatContext *input, const struct media_tracks *tracks,
  FILE *out) {
  if (tracks->video < 0) return;
  const AVStream *stream = input->streams[tracks->video];
  const AVCodecParameters *video = stream->codecpar;
  fprintf(out, ",\"video\":{\"codec\":\"%s\",\"width\":%d,\"height\":%d,\"rate\":%.3f,"
    "\"waits_for_box_test\":%s}", avcodec_get_name(video->codec_id), video->width, video->height,
    stream->avg_frame_rate.den ? av_q2d(stream->avg_frame_rate) : 0,
    codec_waits_for_box_test(video) ? "true" : "false");
}

static void write_audio(const AVFormatContext *input, const struct media_tracks *tracks,
  FILE *out) {
  static const char *const actions[] = {"refuse", "copy", "convert"};
  fprintf(out, ",\"audio\":[");
  for (int i = 0; i < tracks->audio_count; i++) {
    const AVStream *stream = input->streams[tracks->audio[i]];
    fprintf(out, "%s{\"index\":%d,\"codec\":\"%s\",\"channels\":%d,\"action\":\"%s\","
      "\"waits_for_box_test\":%s,\"described\":%s", i ? "," : "", i,
      avcodec_get_name(stream->codecpar->codec_id), stream->codecpar->ch_layout.nb_channels,
      actions[codec_audio_action(stream->codecpar, tracks->video >= 0)],
      codec_waits_for_box_test(stream->codecpar) ? "true" : "false",
      stream->disposition & AV_DISPOSITION_VISUAL_IMPAIRED ? "true" : "false");
    write_marks(stream->disposition, out);
    write_tag(stream->metadata, "language", out);
    write_tag(stream->metadata, "title", out);
    fprintf(out, "}");
  }
  fprintf(out, "]");
}

static void write_subtitles(const AVFormatContext *input, const struct media_tracks *tracks,
  FILE *out) {
  fprintf(out, ",\"subtitles\":[");
  for (int i = 0; i < tracks->subtitle_count; i++) {
    const AVStream *stream = input->streams[tracks->subtitles[i]];
    fprintf(out, "%s{\"index\":%d", i ? "," : "", i);
    write_marks(stream->disposition, out);
    write_tag(stream->metadata, "language", out);
    write_tag(stream->metadata, "title", out);
    fprintf(out, "}");
  }
  fprintf(out, "]");
}

static void write_marks(int disposition, FILE *out) {
  static const struct {
    int mark;
    const char *name;
  } marks[] = {
    {AV_DISPOSITION_DEFAULT, "default"}, {AV_DISPOSITION_FORCED, "forced"},
    {AV_DISPOSITION_HEARING_IMPAIRED, "hearing_impaired"}, {AV_DISPOSITION_COMMENT, "commentary"},
  };
  for (size_t i = 0; i < sizeof marks / sizeof marks[0]; i++) {
    if (disposition & marks[i].mark) fprintf(out, ",\"%s\":true", marks[i].name);
  }
}

static void write_tag(const AVDictionary *tags, const char *tag, FILE *out) {
  const AVDictionaryEntry *entry = av_dict_get(tags, tag, NULL, 0);
  char text[TAG_TEXT] = "";
  if (entry) text_utf8(entry->value, text, sizeof text);
  write_text(tag, text, out);
}

static void write_text(const char *name, const char *text, FILE *out) {
  char escaped[LONGEST_TEXT * 2] = "";
  text_json(text, escaped, sizeof escaped);
  fprintf(out, ",\"%s\":\"%s\"", name, escaped);
}

static const char *refusal_of(const struct media_tracks *tracks, int plays_sound) {
  if (tracks->video >= 0) return tracks->video_refusal;
  if (!tracks->audio_count) return "nothing_to_play";
  return plays_sound ? NULL : "audio_codec";
}

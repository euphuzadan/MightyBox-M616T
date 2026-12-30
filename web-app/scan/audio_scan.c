#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include "audio_scan.h"
#include "recording_source.h"
#include "scan_turns.h"

#define SILENT_LEVEL 0.0031623
#define SILENT_S16 104
#define SILENT_S32 (104 << 16)
#define MIN_SILENCE_SECONDS 0.3

struct silence_run {
  int silent;
  double start;
};

static int open_decoder(AVFormatContext *format, int stream_index, AVCodecContext **decoder);
static void drain_decoder(AVCodecContext *decoder, AVFrame *frame, double origin, double base,
  struct silence_run *run, double *last_time);
static void measure_frame(const AVFrame *frame, double frame_start, struct silence_run *run);
static int sample_silent(const AVFrame *frame, enum AVSampleFormat packed, int sample);
static void note_sample(struct silence_run *run, int silent, double at);
static double timestamp_of(const AVFrame *frame, double base, double origin, double fallback);

int audio_scan_main(const char *path, const char *how) {
  struct recording_source source;
  struct scan_turns turns;
  if (recording_source_open(&source, path)) return 1;
  scan_turns_begin(&turns, STDIN_FILENO);
  if (how) source.turn = scan_turns_take;
  source.context = &turns;
  AVFormatContext *format = recording_source_format(&source);
  if (!format) return 1;
  const int stream_index = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
  AVCodecContext *decoder = NULL;
  if (stream_index < 0 || open_decoder(format, stream_index, &decoder)) return 1;
  for (unsigned i = 0; i < format->nb_streams; i++) {
    if ((int)i != stream_index) format->streams[i]->discard = AVDISCARD_ALL;
  }
  const AVStream *stream = format->streams[stream_index];
  const double base = av_q2d(stream->time_base);
  const double origin = stream->start_time != AV_NOPTS_VALUE ? stream->start_time * base : 0;
  turns.follows = how && !strcmp(how, "follow");
  AVPacket *packet = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  struct silence_run run = {0, 0};
  double last_time = 0;
  while (packet && frame && av_read_frame(format, packet) >= 0) {
    if (packet->stream_index == stream_index && avcodec_send_packet(decoder, packet) >= 0) {
      drain_decoder(decoder, frame, origin, base, &run, &last_time);
    }
    av_packet_unref(packet);
  }
  avcodec_send_packet(decoder, NULL);
  drain_decoder(decoder, frame, origin, base, &run, &last_time);
  note_sample(&run, 0, last_time);
  printf("END %.3f\n", last_time);
  return fflush(stdout) != 0;
}

static int open_decoder(AVFormatContext *format, int stream_index, AVCodecContext **decoder) {
  const AVCodecParameters *parameters = format->streams[stream_index]->codecpar;
  const AVCodec *codec = avcodec_find_decoder(parameters->codec_id);
  if (!codec) return 1;
  *decoder = avcodec_alloc_context3(codec);
  if (!*decoder || avcodec_parameters_to_context(*decoder, parameters) < 0) return 1;
  return avcodec_open2(*decoder, codec, NULL) < 0;
}

static void drain_decoder(AVCodecContext *decoder, AVFrame *frame, double origin, double base,
  struct silence_run *run, double *last_time) {
  while (avcodec_receive_frame(decoder, frame) >= 0) {
    const double start = timestamp_of(frame, base, origin, *last_time);
    measure_frame(frame, start, run);
    if (frame->sample_rate > 0) *last_time = start + (double)frame->nb_samples / frame->sample_rate;
    av_frame_unref(frame);
  }
}

static void measure_frame(const AVFrame *frame, double frame_start, struct silence_run *run) {
  if (frame->sample_rate <= 0) return;
  const enum AVSampleFormat packed = av_get_packed_sample_fmt(frame->format);
  if (packed != AV_SAMPLE_FMT_FLT && packed != AV_SAMPLE_FMT_S16 && packed != AV_SAMPLE_FMT_S32) {
    return;
  }
  for (int sample = 0; sample < frame->nb_samples; sample++) {
    note_sample(run, sample_silent(frame, packed, sample),
      frame_start + (double)sample / frame->sample_rate);
  }
}

static int sample_silent(const AVFrame *frame, enum AVSampleFormat packed, int sample) {
  const int channels = frame->ch_layout.nb_channels;
  const int planar = av_sample_fmt_is_planar(frame->format);
  for (int channel = 0; channel < channels; channel++) {
    const void *data = frame->extended_data[planar ? channel : 0];
    const int at = planar ? sample : sample * channels + channel;
    if (packed == AV_SAMPLE_FMT_FLT && fabsf(((const float *)data)[at]) >= SILENT_LEVEL) return 0;
    if (packed == AV_SAMPLE_FMT_S16 && abs(((const int16_t *)data)[at]) >= SILENT_S16) return 0;
    if (packed == AV_SAMPLE_FMT_S32 && labs((long)((const int32_t *)data)[at]) >= SILENT_S32) {
      return 0;
    }
  }
  return 1;
}

static void note_sample(struct silence_run *run, int silent, double at) {
  if (silent && !run->silent) run->start = at;
  if (!silent && run->silent && at - run->start >= MIN_SILENCE_SECONDS) {
    printf("SILENCE %.3f %.3f\n", run->start, at);
  }
  run->silent = silent;
}

static double timestamp_of(const AVFrame *frame, double base, double origin, double fallback) {
  if (frame->best_effort_timestamp == AV_NOPTS_VALUE) return fallback;
  const double seconds = frame->best_effort_timestamp * base - origin;
  return seconds >= 0 ? seconds : fallback;
}

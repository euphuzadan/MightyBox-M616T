#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <libavutil/avutil.h>
#include "recording_source.h"
#include "../../freetvboxd/large_file.h"

#define READ_BUFFER_BYTES 65536
#define PROBE_BYTES 5000000
#define ANALYSE_MICROSECONDS 5000000

static int read_source(void *opaque, uint8_t *buffer, int size);
static int64_t seek_source(void *opaque, int64_t offset, int whence);

int recording_source_open(struct recording_source *source, const char *path) {
  *source = (struct recording_source){.fd = large_file_open(path)};
  if (source->fd < 0) {
    fprintf(stderr, "Cannot open %s: %d\n", path, errno);
    return 1;
  }
  source->size = large_file_size(source->fd);
  return 0;
}

AVFormatContext *recording_source_format(struct recording_source *source) {
  av_log_set_level(AV_LOG_QUIET);
  unsigned char *buffer = av_malloc(READ_BUFFER_BYTES);
  AVIOContext *io = buffer
    ? avio_alloc_context(buffer, READ_BUFFER_BYTES, 0, source, read_source, NULL, seek_source)
    : NULL;
  AVFormatContext *format = avformat_alloc_context();
  if (!io || !format) return NULL;
  format->pb = io;
  format->probesize = PROBE_BYTES;
  format->max_analyze_duration = ANALYSE_MICROSECONDS;
  if (avformat_open_input(&format, NULL, av_find_input_format("mpegts"), NULL) < 0) return NULL;
  return avformat_find_stream_info(format, NULL) < 0 ? NULL : format;
}

static int read_source(void *opaque, uint8_t *buffer, int size) {
  struct recording_source *source = opaque;
  if (source->turn) source->turn(source->context, 0, (size_t)size);
  ssize_t got = read(source->fd, buffer, (size_t)size);
  while (got == 0 && source->turn && source->turn(source->context, 1, 0)) {
    got = read(source->fd, buffer, (size_t)size);
  }
  if (got < 0) source->failed = 1;
  if (got < 0) return AVERROR(errno);
  if (got == 0) return AVERROR_EOF;
  source->position += (uint64_t)got;
  return (int)got;
}

static int64_t seek_source(void *opaque, int64_t offset, int whence) {
  struct recording_source *source = opaque;
  if (whence & AVSEEK_SIZE) return (int64_t)source->size;
  const int how = whence & ~AVSEEK_FORCE;
  const int64_t target = how == SEEK_CUR ? (int64_t)source->position + offset
    : how == SEEK_END ? (int64_t)source->size + offset
    : offset;
  if (target < 0 || large_file_seek(source->fd, (uint64_t)target)) return -1;
  source->position = (uint64_t)target;
  return target;
}

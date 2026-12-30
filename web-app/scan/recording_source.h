#ifndef FREETVBOX_WEB_RECORDING_SOURCE_H
#define FREETVBOX_WEB_RECORDING_SOURCE_H

#include <stdint.h>
#include <libavformat/avformat.h>

struct recording_source {
  int fd;
  uint64_t position;
  uint64_t size;
  int failed;
  int (*turn)(void *context, int at_the_end, size_t bytes);
  void *context;
};

int recording_source_open(struct recording_source *source, const char *path);
AVFormatContext *recording_source_format(struct recording_source *source);

#endif

#ifndef FREETVBOX_GROWING_FEED_H
#define FREETVBOX_GROWING_FEED_H

#include <stddef.h>
#include <stdint.h>

#define GROWING_FEED_TAIL_BYTES 188
#define GROWING_FEED_TAIL_LEAST 8
#define GROWING_FEED_REFUSED (-1)

struct growing_feed {
  int fd;
  int refused;
  int joined;
  int reached_the_end;
  uint64_t library_offset;
  uint64_t ahead;
  size_t tail_bytes;
  unsigned char tail[GROWING_FEED_TAIL_BYTES];
};

void growing_feed_reset(struct growing_feed *feed);
int growing_feed_open(struct growing_feed *feed, const char *path);
int growing_feed_is_open(const struct growing_feed *feed);
int growing_feed_failed(const struct growing_feed *feed);
void growing_feed_note(struct growing_feed *feed, const void *bytes, int got);
int growing_feed_read(struct growing_feed *feed, uint64_t library_offset, void *bytes, int size);

#endif

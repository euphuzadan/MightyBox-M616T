#include <string.h>
#include <unistd.h>
#include "growing_feed.h"
#include "large_file.h"

#define CLOSED 0
#define TS_PACKET 188

static int joins_at(struct growing_feed *feed, uint64_t library_offset);
static int whole_packets(uint64_t from, int got, int size);
static int refuse(struct growing_feed *feed);

void growing_feed_reset(struct growing_feed *feed) {
  const int fd = __atomic_exchange_n(&feed->fd, CLOSED, __ATOMIC_ACQ_REL);
  if (fd > CLOSED) close(fd);
  memset(feed, 0, sizeof *feed);
}

int growing_feed_open(struct growing_feed *feed, const char *path) {
  if (growing_feed_is_open(feed)) return 1;
  const int fd = large_file_open(path);
  if (fd <= CLOSED) return 1;
  __atomic_store_n(&feed->fd, fd, __ATOMIC_RELEASE);
  return 0;
}

int growing_feed_is_open(const struct growing_feed *feed) {
  return __atomic_load_n(&feed->fd, __ATOMIC_ACQUIRE) > CLOSED;
}

int growing_feed_failed(const struct growing_feed *feed) {
  return __atomic_load_n(&feed->refused, __ATOMIC_ACQUIRE);
}

void growing_feed_note(struct growing_feed *feed, const void *bytes, int got) {
  if (got <= 0) return;
  const size_t kept = got < GROWING_FEED_TAIL_BYTES ? (size_t)got : GROWING_FEED_TAIL_BYTES;
  memcpy(feed->tail, (const unsigned char *)bytes + got - kept, kept);
  feed->tail_bytes = kept;
  feed->joined = 0;
}

int growing_feed_read(struct growing_feed *feed, uint64_t library_offset, void *bytes, int size) {
  if (!growing_feed_is_open(feed) || growing_feed_failed(feed)) return GROWING_FEED_REFUSED;
  const int goes_on = feed->joined && library_offset == feed->library_offset;
  if (!goes_on && !joins_at(feed, library_offset)) return refuse(feed);
  const uint64_t from = library_offset + feed->ahead;
  const int64_t got = large_file_read_at(feed->fd, from, bytes, (size_t)size);
  if (got < 0) return refuse(feed);
  const int given = whole_packets(from, (int)got, size);
  feed->reached_the_end = got < size;
  feed->ahead += (uint64_t)given;
  return given;
}

static int joins_at(struct growing_feed *feed, uint64_t library_offset) {
  unsigned char written[GROWING_FEED_TAIL_BYTES];
  const size_t wanted = feed->tail_bytes;
  if (wanted < GROWING_FEED_TAIL_LEAST || library_offset < wanted) return 0;
  const int64_t got = large_file_read_at(feed->fd, library_offset - wanted, written, wanted);
  if (got != (int64_t)wanted || memcmp(written, feed->tail, wanted)) return 0;
  feed->joined = 1;
  feed->library_offset = library_offset;
  feed->ahead = 0;
  return 1;
}

static int whole_packets(uint64_t from, int got, int size) {
  const int part = (int)((from + (uint64_t)got) % TS_PACKET);
  if (got == size && size < TS_PACKET) return got;
  return got > part ? got - part : 0;
}

static int refuse(struct growing_feed *feed) {
  __atomic_store_n(&feed->refused, 1, __ATOMIC_RELEASE);
  return GROWING_FEED_REFUSED;
}

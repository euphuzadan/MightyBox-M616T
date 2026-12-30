#ifndef FREETVBOX_MEDIA_STREAM_CLOCK_H
#define FREETVBOX_MEDIA_STREAM_CLOCK_H

#include <stdint.h>

#define STREAM_CLOCK_TRACKS 2
#define STREAM_CLOCK_PARTS 8

struct stream_clock_track {
  int started;
  unsigned part;
  int64_t last_us;
  int64_t next_us;
};

struct stream_clock {
  unsigned newest;
  int64_t moves_us[STREAM_CLOCK_PARTS];
  struct stream_clock_track tracks[STREAM_CLOCK_TRACKS];
};

int64_t stream_clock_move(struct stream_clock *clock, int track, int64_t us, int64_t length_us);

#endif

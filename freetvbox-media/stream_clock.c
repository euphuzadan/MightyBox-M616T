#include <stdlib.h>
#include "stream_clock.h"

#define LATEST_JUMP_US 1000000
#define EARLIEST_JUMP_US 500000
#define SAME_PART_US 2000000

static int64_t latest_of(const struct stream_clock *clock, int track);
static int jumps(const struct stream_clock_track *track, int64_t shown_us, int64_t latest_us);
static void join_part(struct stream_clock *clock, struct stream_clock_track *track, int64_t us,
  int64_t wanted_us);

int64_t stream_clock_move(struct stream_clock *clock, int which, int64_t us, int64_t length_us) {
  struct stream_clock_track *track = &clock->tracks[which];
  const int64_t latest_us = latest_of(clock, which);
  const int alone = latest_us == INT64_MIN;
  if (!track->started) track->part = clock->newest;
  if (clock->newest - track->part >= STREAM_CLOCK_PARTS) {
    track->part = clock->newest - STREAM_CLOCK_PARTS + 1;
  }
  int64_t shown_us = us + clock->moves_us[track->part % STREAM_CLOCK_PARTS];
  if ((track->started || !alone) && jumps(track, shown_us, latest_us)) {
    const int fell_behind = !alone && (!track->started ||
      llabs(track->next_us - latest_us) > SAME_PART_US);
    join_part(clock, track, us, fell_behind ? latest_us : track->next_us);
    shown_us = us + clock->moves_us[track->part % STREAM_CLOCK_PARTS];
  }
  track->started = 1;
  track->last_us = shown_us;
  track->next_us = shown_us + (length_us > 0 ? length_us : 0);
  return shown_us - us;
}

static int64_t latest_of(const struct stream_clock *clock, int track) {
  int64_t latest_us = INT64_MIN;
  for (int i = 0; i < STREAM_CLOCK_TRACKS; i++) {
    const struct stream_clock_track *other = &clock->tracks[i];
    if (i != track && other->started && other->next_us > latest_us) latest_us = other->next_us;
  }
  return latest_us;
}

static int jumps(const struct stream_clock_track *track, int64_t shown_us, int64_t latest_us) {
  if (track->started && shown_us < track->last_us - EARLIEST_JUMP_US) return 1;
  const int64_t expected_us = track->started && track->next_us > latest_us
    ? track->next_us
    : latest_us;
  if (shown_us > expected_us + LATEST_JUMP_US) return 1;
  return !track->started && shown_us < latest_us - SAME_PART_US;
}

static void join_part(struct stream_clock *clock, struct stream_clock_track *track, int64_t us,
  int64_t wanted_us) {
  while (track->part != clock->newest) {
    track->part++;
    const int64_t shown_us = us + clock->moves_us[track->part % STREAM_CLOCK_PARTS];
    if (llabs(shown_us - wanted_us) <= SAME_PART_US) return;
  }
  track->part = ++clock->newest;
  clock->moves_us[track->part % STREAM_CLOCK_PARTS] = wanted_us - us;
}

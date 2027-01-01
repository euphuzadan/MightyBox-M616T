#ifndef FREETVBOX_GROWING_RECORDING_H
#define FREETVBOX_GROWING_RECORDING_H

#include <stdint.h>

#define GROWING_PATH_TEXT 384
#define GROWING_WAIT_BELOW_MS 2000
#define GROWING_PLAYS_ON_FROM_MS 5000
#define GROWING_NO_DATA_MS 10000
#define GROWING_NEW_OPENING_ADDS_MS 3000

struct growing_place {
  int64_t at_ms;
  unsigned library_ms;
  uint32_t pts;
  int64_t seen_ms;
};

struct growing_sight {
  unsigned library_ms;
  uint32_t pts;
  int64_t now_ms;
  int runs;
};

struct growing_opening {
  const char *path;
  uint64_t size;
  unsigned total_ms;
  int written;
};

struct growing_recording {
  char path[GROWING_PATH_TEXT];
  int followed;
  int written;
  int refused;
  uint64_t size;
  int64_t total_ms;
  int64_t opened_ms;
  int fed;
  struct growing_place place;
  uint64_t clock;
  int clock_known;
  int64_t asked_ms;
  int64_t grown_ms;
};

void growing_recording_begin(struct growing_recording *growing,
  const struct growing_opening *opening, int64_t now_ms);
int growing_recording_is_written(const char *path);
void growing_recording_look(struct growing_recording *growing, int64_t now_ms);
int growing_recording_waits(const struct growing_recording *growing, unsigned position_ms,
  int waiting);
int growing_recording_stands_still(const struct growing_recording *growing, int64_t now_ms);
int growing_recording_too_near(const struct growing_recording *growing, unsigned position_ms,
  int speed);
unsigned growing_recording_place(struct growing_recording *growing,
  const struct growing_sight *sight);
int growing_recording_past_the_opening(const struct growing_recording *growing, int64_t at_ms);
int growing_recording_wants_a_new_opening(const struct growing_recording *growing,
  unsigned position_ms, int speed);

#endif

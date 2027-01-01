#include <stdio.h>
#include <string.h>
#include "growing_recording.h"
#include "open_files.h"
#include "recorded_length.h"

#define PROC_ROOT "/proc"
#define ASK_AGAIN_MS 3000
#define CLOCK_LIMIT (1ULL << 33)
#define CLOCK_TICKS_PER_MS 90
#define LONGEST_STEP_MS 3600000
#define FORWARD_MARGIN_MS 8000
#define OPENING_END_MARGIN_MS 2000
#define PTS_PER_MS 45
#define PLACE_SLACK_MS 5000
#define HOLDS_BELOW_MS 5000
#define FASTEST_PLACE 2

static void take_step(struct growing_recording *growing, uint64_t clock);
static int library_holds(const struct growing_recording *growing,
  const struct growing_sight *sight);
static int64_t place_step_ms(const struct growing_place *place, const struct growing_sight *sight);
static int pts_step_known(const struct growing_place *place, const struct growing_sight *sight);
static int32_t pts_step_ms(const struct growing_place *place, const struct growing_sight *sight);

void growing_recording_begin(struct growing_recording *growing,
  const struct growing_opening *opening, int64_t now_ms) {
  const char *path = opening->path;
  const uint64_t size = opening->size;
  memset(growing, 0, sizeof *growing);
  snprintf(growing->path, sizeof growing->path, "%s", path);
  growing->written = opening->written;
  growing->asked_ms = now_ms;
  growing->grown_ms = now_ms;
  growing->size = size;
  growing->total_ms = opening->total_ms;
  growing->opened_ms = opening->total_ms;
  uint64_t size_now = size;
  growing->clock_known = !recorded_clock_before(path, size, &size_now, &growing->clock);
  growing->followed = growing->written || size_now > size;
}

int growing_recording_is_written(const char *path) {
  return open_files_written(PROC_ROOT, path);
}

void growing_recording_look(struct growing_recording *growing, int64_t now_ms) {
  uint64_t size = 0;
  uint64_t clock = 0;
  const int clock_known = !recorded_clock_before(growing->path, UINT64_MAX, &size, &clock);
  if (size > growing->size) {
    growing->size = size;
    growing->asked_ms = now_ms;
    growing->grown_ms = now_ms;
    if (clock_known) take_step(growing, clock);
    return;
  }
  if (!growing->written || now_ms - growing->asked_ms < ASK_AGAIN_MS) return;
  growing->written = open_files_written(PROC_ROOT, growing->path);
  growing->asked_ms = now_ms;
}

int growing_recording_waits(const struct growing_recording *growing, unsigned position_ms,
  int waiting) {
  if (!growing->written || !growing->total_ms) return 0;
  const int64_t left_ms = growing->total_ms - position_ms;
  return left_ms < (waiting ? GROWING_PLAYS_ON_FROM_MS : GROWING_WAIT_BELOW_MS);
}

int growing_recording_stands_still(const struct growing_recording *growing, int64_t now_ms) {
  return growing->written && now_ms - growing->grown_ms >= GROWING_NO_DATA_MS;
}

int growing_recording_too_near(const struct growing_recording *growing, unsigned position_ms,
  int speed) {
  if (!growing->followed || !growing->written || speed <= 1) return 0;
  return growing->total_ms - position_ms < speed * 1000LL + FORWARD_MARGIN_MS;
}

unsigned growing_recording_place(struct growing_recording *growing,
  const struct growing_sight *sight) {
  struct growing_place *place = &growing->place;
  if (!place->seen_ms || !library_holds(growing, sight)) {
    *place = (struct growing_place){sight->library_ms, sight->library_ms, sight->pts,
      sight->now_ms};
    return sight->library_ms;
  }
  place->library_ms = sight->library_ms;
  const int64_t step_ms = place_step_ms(place, sight);
  place->pts = pts_step_known(place, sight) ? place->pts + (uint32_t)(step_ms * PTS_PER_MS)
    : sight->pts;
  place->seen_ms = sight->now_ms;
  place->at_ms += step_ms;
  if (place->at_ms > growing->total_ms) place->at_ms = growing->total_ms;
  return (unsigned)place->at_ms;
}

int growing_recording_past_the_opening(const struct growing_recording *growing, int64_t at_ms) {
  return growing->fed && at_ms > growing->opened_ms - OPENING_END_MARGIN_MS;
}

int growing_recording_wants_a_new_opening(const struct growing_recording *growing,
  unsigned position_ms, int speed) {
  const int64_t added_ms = growing->total_ms - growing->opened_ms;
  if (!growing->fed || speed == 1 || added_ms < GROWING_NEW_OPENING_ADDS_MS) return 0;
  const int64_t ahead_ms = speed > 1 ? speed * 1000LL + FORWARD_MARGIN_MS : 0;
  return growing_recording_past_the_opening(growing, position_ms + ahead_ms);
}

static int library_holds(const struct growing_recording *growing,
  const struct growing_sight *sight) {
  if (!growing->fed) return 0;
  const int stands = sight->library_ms == growing->place.library_ms;
  return sight->library_ms == growing->opened_ms ||
    (stands && sight->library_ms + HOLDS_BELOW_MS >= growing->opened_ms);
}

static int64_t place_step_ms(const struct growing_place *place, const struct growing_sight *sight) {
  if (pts_step_known(place, sight)) return pts_step_ms(place, sight);
  return sight->runs ? sight->now_ms - place->seen_ms : 0;
}

static int pts_step_known(const struct growing_place *place, const struct growing_sight *sight) {
  if (!place->pts || !sight->pts) return 0;
  const int64_t gone_ms = sight->now_ms - place->seen_ms;
  const int32_t step_ms = pts_step_ms(place, sight);
  return step_ms >= 0 && step_ms <= gone_ms * FASTEST_PLACE + PLACE_SLACK_MS;
}

static int32_t pts_step_ms(const struct growing_place *place, const struct growing_sight *sight) {
  return (int32_t)(sight->pts - place->pts) / PTS_PER_MS;
}

static void take_step(struct growing_recording *growing, uint64_t clock) {
  const uint64_t gone = (clock + CLOCK_LIMIT - growing->clock) % CLOCK_LIMIT;
  const int64_t gone_ms = (int64_t)(gone / CLOCK_TICKS_PER_MS);
  const int adds = growing->total_ms && growing->clock_known && gone_ms <= LONGEST_STEP_MS;
  if (adds) growing->total_ms += gone_ms;
  growing->clock = clock;
  growing->clock_known = 1;
}

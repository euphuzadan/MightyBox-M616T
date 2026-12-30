#include <stdio.h>
#include <string.h>
#include "ad_scan_rules.h"

#define NIGHT_TURNS_AT_SECONDS (12 * 3600)
#define DAY_SECONDS 86400

static enum ad_scan_verdict decide_in_standby(const struct ad_scan_inputs *inputs, int *too_hot);
static enum ad_scan_verdict decide_along(const struct ad_scan_inputs *inputs, int *too_hot);
static enum ad_scan_verdict decide_while_on(const struct ad_scan_inputs *inputs, int *too_hot);
static int recording_soon(const struct ad_scan_inputs *inputs, int lead_seconds);
static int heat_allows(const struct ad_scan_inputs *inputs, int *too_hot);
static void hold_until(struct ad_scan_hold *hold, int64_t until_ms);

enum ad_scan_verdict ad_scan_decide(const struct ad_scan_inputs *inputs, int *too_hot) {
  if (!inputs->enabled) return AD_SCAN_OFF;
  const int growing = inputs->job == AD_SCAN_GROWING_FILE;
  if (inputs->mode == AD_SCAN_STANDBY_ONLY && growing) return AD_SCAN_OFF;
  if (growing) return decide_along(inputs, too_hot);
  if (inputs->mode == AD_SCAN_WHILE_ON) return decide_while_on(inputs, too_hot);
  return decide_in_standby(inputs, too_hot);
}

const char *ad_scan_verdict_name(enum ad_scan_verdict verdict) {
  static const char *const names[] = {
    [AD_SCAN_OFF] = "off", [AD_SCAN_WAIT_RECORDING] = "recording",
    [AD_SCAN_WAIT_AWAKE] = "awake", [AD_SCAN_WAIT_HEAT] = "heat",
    [AD_SCAN_WAIT_BUDGET] = "budget", [AD_SCAN_WAIT_GAME] = "game",
    [AD_SCAN_WAIT_HOLD] = "hold", [AD_SCAN_WAIT_PICTURES] = "pictures", [AD_SCAN_RUN] = "run",
  };
  return verdict <= AD_SCAN_RUN ? names[verdict] : "unknown";
}

long ad_scan_night_of(int64_t now, long utc_offset_seconds) {
  const int64_t local = now + utc_offset_seconds - NIGHT_TURNS_AT_SECONDS;
  const int64_t day = local >= 0 ? local / DAY_SECONDS : (local - DAY_SECONDS + 1) / DAY_SECONDS;
  return (long)day;
}

void ad_scan_read_switch(const char *text, enum ad_scan_mode *mode, int *kb_per_second) {
  char word[16] = "";
  int pace = 0;
  *mode = AD_SCAN_FOLLOW_ONLY;
  *kb_per_second = AD_SCAN_ON_KB_PER_SECOND;
  if (!text || sscanf(text, "%15s %d", word, &pace) < 1) return;
  if (!strcmp(word, "standby")) *mode = AD_SCAN_STANDBY_ONLY;
  if (!strcmp(word, "on")) *mode = AD_SCAN_WHILE_ON;
  if (pace >= AD_SCAN_LEAST_KB_PER_SECOND) *kb_per_second = pace;
}

int ad_scan_pace(const struct ad_scan_inputs *inputs, int kb_per_second) {
  const int alone = inputs->standing_by && !inputs->recording_now;
  return alone ? 0 : kb_per_second;
}

int ad_scan_holds(struct ad_scan_hold *hold, const struct ad_scan_sight *sight, int64_t now_ms) {
  if (sight->tunes != hold->tunes_seen) hold_until(hold, now_ms + AD_SCAN_TUNE_HOLD_MS);
  hold->tunes_seen = sight->tunes;
  if (sight->opening) hold_until(hold, now_ms + AD_SCAN_OPENING_HOLD_MS);
  const int moved = sight->should_move && sight->pts && sight->pts != hold->pts_seen;
  const int moves_on = moved && hold->pts_seen;
  if (moved) hold->moved_ms = now_ms;
  hold->moving = sight->should_move && (moves_on || hold->moving);
  hold->pts_seen = sight->pts;
  if (hold->moving && now_ms - hold->moved_ms >= AD_SCAN_STALL_MS) {
    hold_until(hold, now_ms + AD_SCAN_STALL_HOLD_MS);
    hold->moving = 0;
  }
  return now_ms < hold->until_ms;
}

int ad_scan_better(const struct ad_scan_candidate *one, const struct ad_scan_candidate *other) {
  if (one->playing != other->playing) return one->playing;
  if (one->next_episode != other->next_episode) return one->next_episode;
  if (one->next_episode) return one->stop_time < other->stop_time;
  if (one->watched != other->watched) return !one->watched;
  return one->stop_time > other->stop_time;
}

static enum ad_scan_verdict decide_in_standby(const struct ad_scan_inputs *inputs, int *too_hot) {
  if (inputs->recording_now || recording_soon(inputs, AD_SCAN_RECORDING_LEAD_SECONDS)) {
    return AD_SCAN_WAIT_RECORDING;
  }
  if (!inputs->standing_by) return AD_SCAN_WAIT_AWAKE;
  if (!heat_allows(inputs, too_hot)) return AD_SCAN_WAIT_HEAT;
  if (inputs->night_cpu_seconds >= AD_SCAN_NIGHT_CPU_SECONDS) return AD_SCAN_WAIT_BUDGET;
  return AD_SCAN_RUN;
}

static enum ad_scan_verdict decide_along(const struct ad_scan_inputs *inputs, int *too_hot) {
  if (inputs->game_running) return AD_SCAN_WAIT_GAME;
  if (inputs->held) return AD_SCAN_WAIT_HOLD;
  return heat_allows(inputs, too_hot) ? AD_SCAN_RUN : AD_SCAN_WAIT_HEAT;
}

static enum ad_scan_verdict decide_while_on(const struct ad_scan_inputs *inputs, int *too_hot) {
  if (inputs->game_running) return AD_SCAN_WAIT_GAME;
  if (inputs->held) return AD_SCAN_WAIT_HOLD;
  const int about_to_record = inputs->next_recording_start > inputs->now &&
    recording_soon(inputs, AD_SCAN_ON_LEAD_SECONDS);
  if (about_to_record) return AD_SCAN_WAIT_RECORDING;
  if (inputs->making_pictures) return AD_SCAN_WAIT_PICTURES;
  if (!heat_allows(inputs, too_hot)) return AD_SCAN_WAIT_HEAT;
  if (inputs->night_cpu_seconds >= AD_SCAN_NIGHT_CPU_SECONDS) return AD_SCAN_WAIT_BUDGET;
  return AD_SCAN_RUN;
}

static int recording_soon(const struct ad_scan_inputs *inputs, int lead_seconds) {
  if (!inputs->next_recording_start) return 0;
  return inputs->next_recording_start - inputs->now <= lead_seconds;
}

static int heat_allows(const struct ad_scan_inputs *inputs, int *too_hot) {
  const int light = inputs->standing_by || inputs->job == AD_SCAN_GROWING_FILE;
  const int stop = light ? AD_SCAN_STOP_CELSIUS : AD_SCAN_ON_STOP_CELSIUS;
  const int resume = light ? AD_SCAN_RESUME_CELSIUS : AD_SCAN_ON_RESUME_CELSIUS;
  if (inputs->celsius <= 0) return 0;
  if (inputs->celsius >= stop) *too_hot = 1;
  if (*too_hot && inputs->celsius <= resume) *too_hot = 0;
  return !*too_hot;
}

static void hold_until(struct ad_scan_hold *hold, int64_t until_ms) {
  if (until_ms > hold->until_ms) hold->until_ms = until_ms;
}

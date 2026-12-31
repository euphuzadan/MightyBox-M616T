#include <stdio.h>
#include <string.h>
#include "clock_text.h"
#include "player_stopped_message.h"

#define LATE_AFTER_SECONDS 30

static void follow_plan(struct player_stopped_state *state, enum player_rescue_plan plan);
static int seconds_left(struct player_stopped_state *state, int64_t now_ms);
static void describe_restart(const struct player_stopped_words *words, char *out, size_t size);
static void describe_recordings(const struct player_stopped_words *words, char *out, size_t size);
static const char *note_below(const struct player_stopped_words *words);
static int has_buttons(const struct player_stopped_words *words);

struct player_stopped_step player_stopped_step(struct player_stopped_state *state,
  const struct player_stopped_facts *facts) {
  struct player_stopped_step step = {0};
  follow_plan(state, facts->plan);
  if (facts->plan == PLAYER_RESCUE_NONE) return step;
  if (facts->standing_by) state->put_away = 0;
  const int in_the_way = !facts->standing_by && (!facts->can_show || facts->game_open);
  if (in_the_way && !state->restarting) {
    state->counting = 0;
    return step;
  }
  step.leave_player = facts->plays && !facts->standing_by;
  if (step.leave_player) state->put_away = 0;
  if (facts->plan == PLAYER_RESCUE_RESTART) {
    step.seconds_left = seconds_left(state, facts->now_ms);
    step.restart = !step.seconds_left && !state->restarting;
  }
  step.show = !facts->standing_by && (!state->put_away || state->restarting);
  return step;
}

void player_stopped_describe(const struct player_stopped_words *words, struct ui_notice *notice) {
  *notice = (struct ui_notice){.kind = UI_NOTICE_PLAYER_STOPPED};
  snprintf(notice->title, sizeof notice->title, "TV, radio and video can't be played");
  describe_restart(words, notice->detail, sizeof notice->detail);
  notice->stays = words->restarting || words->view.plan == PLAYER_RESCUE_RESTART;
  if (!has_buttons(words)) return;
  snprintf(notice->accept, sizeof notice->accept, "Restart now");
  snprintf(notice->dismiss, sizeof notice->dismiss, "Wait");
  snprintf(notice->note, sizeof notice->note, "%s", note_below(words));
  notice->starts_on_dismiss = 1;
  notice->accept_warns = words->view.plan != PLAYER_RESCUE_BY_HAND;
}

void player_stopped_describe_json(const struct player_stopped_words *words, char *out,
  size_t size) {
  if (words->view.plan == PLAYER_RESCUE_NONE) {
    snprintf(out, size, "null");
    return;
  }
  static const char *const names[] = {"", "after_update", "after_check", "after_recording",
    "after_scan", "by_hand", "restarting"};
  struct ui_notice notice;
  player_stopped_describe(words, &notice);
  snprintf(out, size, "{\"restart\":\"%s\",\"title\":\"%s\",\"detail\":\"%s\"}",
    names[words->view.plan], notice.title, notice.detail);
}

static void follow_plan(struct player_stopped_state *state, enum player_rescue_plan plan) {
  if (plan == PLAYER_RESCUE_NONE && !state->restarting) *state = (struct player_stopped_state){0};
  if (plan == state->plan) return;
  state->plan = plan;
  state->counting = 0;
  if (plan == PLAYER_RESCUE_RESTART || plan == PLAYER_RESCUE_BY_HAND) state->put_away = 0;
}

static int seconds_left(struct player_stopped_state *state, int64_t now_ms) {
  if (!state->counting) state->counting_since_ms = now_ms;
  state->counting = 1;
  const int64_t left_ms = PLAYER_STOPPED_COUNT_SECONDS * 1000 -
    (now_ms - state->counting_since_ms);
  return left_ms > 0 ? (int)((left_ms + 999) / 1000) : 0;
}

static void describe_restart(const struct player_stopped_words *words, char *out, size_t size) {
  const enum player_rescue_plan plan = words->view.plan;
  const int seconds = words->seconds_left;
  if (words->restarting) snprintf(out, size, "Restarting MightyBox.");
  else if (plan == PLAYER_RESCUE_AFTER_RECORDING) describe_recordings(words, out, size);
  else if (plan == PLAYER_RESCUE_AFTER_UPDATE) {
    snprintf(out, size, "MightyBox restarts when the update is finished.");
  } else if (plan == PLAYER_RESCUE_AFTER_CHECK) {
    snprintf(out, size, "MightyBox restarts after a check for recordings.");
  } else if (plan == PLAYER_RESCUE_AFTER_SCAN) {
    snprintf(out, size, "MightyBox restarts when the channel scan ends.");
  } else if (plan == PLAYER_RESCUE_BY_HAND) {
    snprintf(out, size, "Restart MightyBox to play them again.");
  } else if (seconds == PLAYER_STOPPED_SOON) snprintf(out, size, "MightyBox restarts soon.");
  else if (!seconds) snprintf(out, size, "Restarting MightyBox.");
  else {
    snprintf(out, size, "MightyBox restarts in %d second%s.", seconds, seconds == 1 ? "" : "s");
  }
}

static void describe_recordings(const struct player_stopped_words *words, char *out,
  size_t size) {
  const struct player_rescue_recordings *recordings = &words->view.recordings;
  const int late = recordings->ends_at > 0 &&
    words->now > recordings->ends_at + LATE_AFTER_SECONDS;
  const int several = recordings->running + recordings->planned > 1;
  const char *moment = several ? "when all recordings end"
    : !recordings->running ? "after the next recording"
    : late && words->view.clock_known ? "when the late recording ends"
    : "when the recording ends";
  if (late || !words->view.clock_known || recordings->ends_at <= 0) {
    snprintf(out, size, "MightyBox restarts %s.", moment);
    return;
  }
  char ends[16];
  clock_text(recordings->ends_at, words->clock_24_hour, ends, sizeof ends);
  snprintf(out, size, "MightyBox restarts %s, at %s.", moment, ends);
}

static const char *note_below(const struct player_stopped_words *words) {
  const struct player_rescue_view *view = &words->view;
  if (view->plan == PLAYER_RESCUE_AFTER_CHECK) return "Restart now can stop a recording.";
  if (view->plan == PLAYER_RESCUE_AFTER_SCAN) return "Restart now stops the scan.";
  if (view->plan == PLAYER_RESCUE_BY_HAND) {
    return view->recent_restarts >= PLAYER_RESCUE_LIMIT
      ? "Automatic restarts stop after 3 in 24 hours."
      : "";
  }
  if (view->recordings.running > 1) return "Restart now stops the recordings.";
  if (view->recordings.running) return "Restart now stops the recording.";
  return "Restart now can cut the start of the recording.";
}

static int has_buttons(const struct player_stopped_words *words) {
  if (words->restarting || words->child) return 0;
  const enum player_rescue_plan plan = words->view.plan;
  return plan == PLAYER_RESCUE_AFTER_RECORDING || plan == PLAYER_RESCUE_AFTER_CHECK ||
    plan == PLAYER_RESCUE_AFTER_SCAN || plan == PLAYER_RESCUE_BY_HAND;
}

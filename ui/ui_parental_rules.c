#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui_parental_rules.h"

static const enum ui_rating limit_highest[UI_LIMIT_COUNT] = {
  [UI_LIMIT_NONE] = UI_RATING_R18,
  [UI_LIMIT_G] = UI_RATING_G,
  [UI_LIMIT_PG] = UI_RATING_PG,
  [UI_LIMIT_M] = UI_RATING_M,
  [UI_LIMIT_MA15] = UI_RATING_MA15,
};

static void drop_expired(struct ui_unlocks *unlocks, int64_t now);
static void drop_at(struct ui_unlocks *unlocks, int at);
static int find(const struct ui_unlocks *unlocks, const char *key);

int ui_parental_active(const struct ui_parental *parental) {
  if (!parental->pin_set) return 0;
  return parental->unread || parental->limit != UI_LIMIT_NONE || parental->unrated_needs_pin ||
    parental->blocked_count > 0;
}

enum ui_rating_limit ui_rating_limit_checked(int value) {
  return value > UI_LIMIT_NONE && value < UI_LIMIT_COUNT ? (enum ui_rating_limit)value
    : UI_LIMIT_NONE;
}

enum ui_rating ui_rating_limit_highest(enum ui_rating_limit limit) {
  return limit_highest[ui_rating_limit_checked((int)limit)];
}

enum ui_lock_reason ui_parental_reason(const struct ui_parental *parental,
  struct ui_watch_subject subject) {
  if (!ui_parental_active(parental)) return UI_LOCK_NONE;
  if (subject.blocked || parental->unread) return UI_LOCK_CHANNEL;
  if (subject.radio) return UI_LOCK_NONE;
  if (subject.rating == UI_RATING_NONE) {
    return parental->unrated_needs_pin ? UI_LOCK_UNRATED : UI_LOCK_NONE;
  }
  const int above = subject.rating > ui_rating_limit_highest(parental->limit);
  return above ? UI_LOCK_RATING : UI_LOCK_NONE;
}

enum ui_lock_reason ui_parental_reason_at(const struct ui_parental *parental,
  struct ui_watch_subject subject, int minute_of_day) {
  if (!ui_pin_needed_at(&parental->hours, minute_of_day)) return UI_LOCK_NONE;
  return ui_parental_reason(parental, subject);
}

enum ui_lock_reason ui_parental_stream_reason_at(const struct ui_parental *parental, int blocked,
  int radio, int minute_of_day) {
  if (!ui_parental_active(parental) || !ui_pin_needed_at(&parental->hours, minute_of_day)) {
    return UI_LOCK_NONE;
  }
  if (blocked || parental->unread) return UI_LOCK_CHANNEL;
  return radio ? UI_LOCK_NONE : UI_LOCK_UNRATED;
}

int ui_pin_needed_at(const struct ui_pin_hours *hours, int minute_of_day) {
  const int known = minute_of_day >= 0 && minute_of_day < UI_MINUTES_PER_DAY;
  if (!hours->limited || !known || !ui_pin_hours_valid(hours)) return 1;
  const int started = minute_of_day >= hours->from;
  const int before_end = minute_of_day < hours->until;
  return hours->from < hours->until ? started && before_end : started || before_end;
}

int ui_pin_hours_valid(const struct ui_pin_hours *hours) {
  const int from_valid = hours->from >= 0 && hours->from < UI_MINUTES_PER_DAY;
  const int until_valid = hours->until >= 0 && hours->until < UI_MINUTES_PER_DAY;
  return from_valid && until_valid && hours->from != hours->until &&
    hours->from % UI_PIN_HOURS_STEP == 0 && hours->until % UI_PIN_HOURS_STEP == 0;
}

int ui_pin_hours_step(int minute, int other, int step) {
  const int change = step * UI_PIN_HOURS_STEP;
  const int next = (minute + change + UI_MINUTES_PER_DAY) % UI_MINUTES_PER_DAY;
  return next == other ? (next + change + UI_MINUTES_PER_DAY) % UI_MINUTES_PER_DAY : next;
}

int ui_minute_of_day(int64_t moment) {
  const time_t at = (time_t)moment;
  struct tm local;
  return localtime_r(&at, &local) ? local.tm_hour * 60 + local.tm_min : UI_MINUTE_UNKNOWN;
}

int ui_unlock_minutes_valid(int minutes) {
  static const int choices[UI_UNLOCK_CHOICE_COUNT] = UI_UNLOCK_CHOICES;
  for (int i = 0; i < UI_UNLOCK_CHOICE_COUNT; i++) {
    if (choices[i] == minutes) return 1;
  }
  return 0;
}

int64_t ui_unlock_until(int64_t programme_stop, int64_t now, int unlock_minutes) {
  if (unlock_minutes) return now + (int64_t)unlock_minutes * 60;
  return programme_stop > now ? programme_stop : UI_UNLOCK_FOREVER;
}

void ui_unlocks_add(struct ui_unlocks *unlocks, const char *key, int64_t until, int64_t now) {
  if (!key[0]) return;
  drop_expired(unlocks, now);
  const int found = find(unlocks, key);
  if (found >= 0) drop_at(unlocks, found);
  if (unlocks->count == UI_UNLOCK_LIMIT) drop_at(unlocks, 0);
  struct ui_unlock *entry = &unlocks->entries[unlocks->count++];
  snprintf(entry->key, sizeof entry->key, "%s", key);
  entry->until = until;
}

int ui_unlocks_has(const struct ui_unlocks *unlocks, const char *key, int64_t now) {
  const int at = key[0] ? find(unlocks, key) : -1;
  return at >= 0 && unlocks->entries[at].until > now;
}

void ui_unlocks_forget(struct ui_unlocks *unlocks, const char *key) {
  const int at = find(unlocks, key);
  if (at >= 0) drop_at(unlocks, at);
}

void ui_unlocks_clear(struct ui_unlocks *unlocks) {
  memset(unlocks, 0, sizeof *unlocks);
}

static void drop_expired(struct ui_unlocks *unlocks, int64_t now) {
  for (int i = unlocks->count - 1; i >= 0; i--) {
    if (unlocks->entries[i].until <= now) drop_at(unlocks, i);
  }
}

static void drop_at(struct ui_unlocks *unlocks, int at) {
  const int after = unlocks->count - at - 1;
  memmove(&unlocks->entries[at], &unlocks->entries[at + 1],
    sizeof unlocks->entries[0] * (size_t)after);
  unlocks->count--;
  memset(&unlocks->entries[unlocks->count], 0, sizeof unlocks->entries[0]);
}

static int find(const struct ui_unlocks *unlocks, const char *key) {
  for (int i = 0; i < unlocks->count; i++) {
    if (!strcmp(unlocks->entries[i].key, key)) return i;
  }
  return -1;
}

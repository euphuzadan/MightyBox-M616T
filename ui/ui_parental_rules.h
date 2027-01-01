#ifndef FREETVBOX_UI_PARENTAL_RULES_H
#define FREETVBOX_UI_PARENTAL_RULES_H

#include <stdint.h>
#include "ui_ratings.h"

#define UI_UNLOCK_LIMIT 8
#define UI_UNLOCK_KEY_SIZE 72
#define UI_UNLOCK_FOREVER INT64_MAX
#define UI_MINUTES_PER_DAY 1440
#define UI_PIN_HOURS_STEP 15
#define UI_PIN_HOURS_FROM (6 * 60)
#define UI_PIN_HOURS_UNTIL (20 * 60 + 30)
#define UI_MINUTE_UNKNOWN -1
#define UI_UNLOCK_CHOICES {0, 15, 30, 60, 120, 180}
#define UI_UNLOCK_CHOICE_COUNT 6

enum ui_rating_limit { UI_LIMIT_NONE, UI_LIMIT_G, UI_LIMIT_PG, UI_LIMIT_M, UI_LIMIT_MA15,
  UI_LIMIT_COUNT };

enum ui_lock_reason { UI_LOCK_NONE, UI_LOCK_RATING, UI_LOCK_UNRATED, UI_LOCK_CHANNEL };

struct ui_pin_hours {
  int limited;
  int from;
  int until;
};

struct ui_parental {
  int pin_set;
  enum ui_rating_limit limit;
  int unrated_needs_pin;
  int blocked_count;
  struct ui_pin_hours hours;
  int unlock_minutes;
  int unread;
};

struct ui_watch_subject {
  int blocked;
  enum ui_rating rating;
  int radio;
};

struct ui_unlock {
  char key[UI_UNLOCK_KEY_SIZE];
  int64_t until;
};

struct ui_unlocks {
  struct ui_unlock entries[UI_UNLOCK_LIMIT];
  int count;
};

int ui_parental_active(const struct ui_parental *parental);
enum ui_rating_limit ui_rating_limit_checked(int value);
enum ui_rating ui_rating_limit_highest(enum ui_rating_limit limit);
enum ui_lock_reason ui_parental_reason(const struct ui_parental *parental,
  struct ui_watch_subject subject);
enum ui_lock_reason ui_parental_reason_at(const struct ui_parental *parental,
  struct ui_watch_subject subject, int minute_of_day);
enum ui_lock_reason ui_parental_stream_reason_at(const struct ui_parental *parental, int blocked,
  int radio, int minute_of_day);
int ui_pin_needed_at(const struct ui_pin_hours *hours, int minute_of_day);
int ui_pin_hours_valid(const struct ui_pin_hours *hours);
int ui_pin_hours_step(int minute, int other, int step);
int ui_minute_of_day(int64_t moment);
int ui_unlock_minutes_valid(int minutes);
int64_t ui_unlock_until(int64_t programme_stop, int64_t now, int unlock_minutes);
void ui_unlocks_add(struct ui_unlocks *unlocks, const char *key, int64_t until, int64_t now);
int ui_unlocks_has(const struct ui_unlocks *unlocks, const char *key, int64_t now);
void ui_unlocks_forget(struct ui_unlocks *unlocks, const char *key);
void ui_unlocks_clear(struct ui_unlocks *unlocks);

#endif

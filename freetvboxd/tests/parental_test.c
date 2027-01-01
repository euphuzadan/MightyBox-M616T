#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "parental.h"
#include "ui_parental_rules.h"
#include "ui_ratings.h"

#define CHANNEL_A "e2eea9dda2f8a7dbc983e4e82150f676"
#define CHANNEL_B "9e74b5637db0832cd6fbf072537796e8"

static int failures;
static char parental_file[256];

static void expect(int condition, const char *test, const char *what);
static void test_age_map(void);
static void test_codes(void);
static void test_advice_take(void);
static void test_advice_describe(void);
static void test_limits(void);
static void test_ma15_limit(void);
static void test_own_streams(void);
static void test_reasons(void);
static void test_unlocks_until_programme_end(void);
static void test_unlocks_forget_and_clear(void);
static void test_unlocks_full(void);
static void test_hours(void);
static void test_hours_over_midnight(void);
static void test_hours_fail_closed(void);
static void test_hours_steps(void);
static void test_unlock_duration(void);
static void test_store_hours(void);
static void test_store_defaults(void);
static void test_store_round_trip(void);
static void test_store_rejects_bad_input(void);
static void test_store_unread(void);
static void test_store_describe(void);
static void write_file(const char *text);

int main(void) {
  snprintf(parental_file, sizeof parental_file, "/tmp/parental_test.%d", (int)getpid());
  test_age_map();
  test_codes();
  test_advice_take();
  test_advice_describe();
  test_limits();
  test_ma15_limit();
  test_own_streams();
  test_reasons();
  test_unlocks_until_programme_end();
  test_unlocks_forget_and_clear();
  test_unlocks_full();
  test_hours();
  test_hours_over_midnight();
  test_hours_fail_closed();
  test_hours_steps();
  test_unlock_duration();
  test_store_hours();
  test_store_defaults();
  test_store_round_trip();
  test_store_rejects_bad_input();
  test_store_unread();
  test_store_describe();
  unlink(parental_file);
  if (failures) {
    printf("parental_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("parental_test: all passed\n");
  return 0;
}

static void test_age_map(void) {
  expect(ui_rating_from_age(0) == UI_RATING_NONE, "age", "0 has no rating");
  expect(ui_rating_from_age(-3) == UI_RATING_NONE, "age", "a negative age has no rating");
  expect(ui_rating_from_age(7) == UI_RATING_C, "age", "7 is C");
  expect(ui_rating_from_age(9) == UI_RATING_G, "age", "9 is G");
  expect(ui_rating_from_age(11) == UI_RATING_PG, "age", "11 is PG");
  expect(ui_rating_from_age(13) == UI_RATING_M, "age", "13 is M");
  expect(ui_rating_from_age(15) == UI_RATING_MA15, "age", "15 is MA15+");
  expect(ui_rating_from_age(5) == UI_RATING_C, "age", "an unlisted low age counts as C");
  expect(ui_rating_from_age(12) == UI_RATING_M, "age", "an age between steps rounds up");
  expect(ui_rating_from_age(17) == UI_RATING_R18, "age", "above 15 is R18+");
  expect(ui_rating_from_age(19) == UI_RATING_R18, "age", "19 is R18+");
}

static void test_codes(void) {
  expect(!strcmp(ui_rating_code(UI_RATING_PG), "PG"), "codes", "PG");
  expect(!strcmp(ui_rating_code(UI_RATING_MA15), "MA15+"), "codes", "MA15+");
  expect(!strcmp(ui_rating_code(UI_RATING_NONE), ""), "codes", "no rating is empty");
  expect(!strcmp(ui_rating_code((enum ui_rating)42), ""), "codes", "a bad value is empty");
  expect(ui_rating_checked(42) == UI_RATING_NONE, "codes", "a bad value is checked to none");
  expect(ui_rating_checked(UI_RATING_M) == UI_RATING_M, "codes", "a good value is kept");
}

static void test_advice_take(void) {
  char text[200] = "Kingdom. Audio Described (AD). Consumer Advice: A, L, S, V.";
  const unsigned advice = ui_advice_take(text);
  expect(advice == (UI_ADVICE_ADULT_THEMES | UI_ADVICE_LANGUAGE | UI_ADVICE_SEX |
    UI_ADVICE_VIOLENCE), "advice", "letters become bits");
  expect(!strcmp(text, "Kingdom. Audio Described (AD)."), "advice", "the advice is cut out");
  char middle[200] = "Consumer advice: D, H. A ghost story.";
  expect(ui_advice_take(middle) == (UI_ADVICE_DRUGS | UI_ADVICE_HORROR), "advice",
    "lower case label");
  expect(!strcmp(middle, "A ghost story."), "advice", "text after the advice is kept");
  char words[200] = "Consumer Advice: Violence and Nudity";
  expect(ui_advice_take(words) == (UI_ADVICE_VIOLENCE | UI_ADVICE_NUDITY), "advice",
    "whole words count");
  expect(!strcmp(words, ""), "advice", "advice with no full stop is cut to the end");
  char none[200] = "A festive gathering stirs up old family secrets.";
  expect(ui_advice_take(none) == 0, "advice", "no advice gives no bits");
  expect(!strcmp(none, "A festive gathering stirs up old family secrets."), "advice",
    "text with no advice is untouched");
  char no_colon[200] = "Consumer Advice A.";
  expect(ui_advice_take(no_colon) == 0, "advice", "a label with no colon is not advice");
  expect(ui_advice_take(NULL) == 0, "advice", "missing text");
}

static void test_advice_describe(void) {
  char out[80];
  ui_advice_describe(UI_ADVICE_ADULT_THEMES | UI_ADVICE_LANGUAGE, out, sizeof out);
  expect(!strcmp(out, "Adult themes, language"), "describe", "two words");
  ui_advice_describe(0, out, sizeof out);
  expect(!strcmp(out, ""), "describe", "nothing");
  char tiny[10];
  ui_advice_describe(UI_ADVICE_ADULT_THEMES | UI_ADVICE_VIOLENCE, tiny, sizeof tiny);
  expect(strlen(tiny) < sizeof tiny, "describe", "a small buffer does not overflow");
}

static void test_limits(void) {
  expect(ui_rating_limit_highest(UI_LIMIT_G) == UI_RATING_G, "limits", "G allows up to G");
  expect(ui_rating_limit_highest(UI_LIMIT_PG) == UI_RATING_PG, "limits", "PG allows up to PG");
  expect(ui_rating_limit_highest(UI_LIMIT_M) == UI_RATING_M, "limits", "M allows up to M");
  expect(ui_rating_limit_highest(UI_LIMIT_MA15) == UI_RATING_MA15, "limits",
    "MA15+ allows up to MA15+");
  expect(ui_rating_limit_highest(UI_LIMIT_NONE) == UI_RATING_R18, "limits", "no limit");
  expect(ui_rating_limit_checked(9) == UI_LIMIT_NONE, "limits", "a bad value is no limit");
}

static void test_ma15_limit(void) {
  const struct ui_parental parental = {1, UI_LIMIT_MA15, 0, 0, {0}, 0, 0};
  const struct ui_watch_subject ma15 = {0, ui_rating_from_age(15), 0};
  const struct ui_watch_subject av15 = {0, ui_rating_from_age(16), 0};
  const struct ui_watch_subject r18 = {0, ui_rating_from_age(18), 0};
  expect(ui_parental_reason(&parental, ma15) == UI_LOCK_NONE, "ma15", "MA15+ plays");
  expect(ui_parental_reason(&parental, av15) == UI_LOCK_RATING, "ma15", "AV15+ needs the PIN");
  expect(ui_parental_reason(&parental, r18) == UI_LOCK_RATING, "ma15", "R18+ needs the PIN");
  expect(ui_rating_limit_checked(UI_LIMIT_MA15) == UI_LIMIT_MA15, "ma15", "the limit loads");
}

static void test_own_streams(void) {
  struct ui_parental parental = {1, UI_LIMIT_NONE, 0, 1, {0}, 0, 0};
  expect(ui_parental_stream_reason_at(&parental, 0, 0, 720) == UI_LOCK_UNRATED, "streams",
    "a TV stream locks while parental controls are on, with no-rating programmes allowed");
  expect(ui_parental_stream_reason_at(&parental, 0, 1, 720) == UI_LOCK_NONE, "streams",
    "a radio stream plays");
  expect(ui_parental_stream_reason_at(&parental, 1, 1, 720) == UI_LOCK_CHANNEL, "streams",
    "a blocked radio stream locks");
  expect(ui_parental_stream_reason_at(&parental, 1, 0, 720) == UI_LOCK_CHANNEL, "streams",
    "a blocked TV stream says that it is blocked");
  parental.hours = (struct ui_pin_hours){1, 360, 1230};
  expect(ui_parental_stream_reason_at(&parental, 0, 0, 1300) == UI_LOCK_NONE, "streams",
    "it plays outside the set hours");
  expect(ui_parental_stream_reason_at(&parental, 0, 0, UI_MINUTE_UNKNOWN) == UI_LOCK_UNRATED,
    "streams", "it locks while the clock is not set");
  parental.blocked_count = 0;
  expect(ui_parental_stream_reason_at(&parental, 0, 0, 720) == UI_LOCK_NONE, "streams",
    "no limit, no block and no PIN for programmes with no rating is off");
  parental.unrated_needs_pin = 1;
  parental.pin_set = 0;
  expect(ui_parental_stream_reason_at(&parental, 0, 0, 720) == UI_LOCK_NONE, "streams",
    "nothing locks without a PIN");
  struct ui_unlocks unlocks = {0};
  ui_unlocks_add(&unlocks, "stream-0000000000000001", UI_UNLOCK_FOREVER, 100);
  expect(ui_unlocks_has(&unlocks, "stream-0000000000000001", 200) &&
    !ui_unlocks_has(&unlocks, "stream-0000000000000002", 200), "streams",
    "an unlock opens one stream");
}

static void test_reasons(void) {
  struct ui_parental parental = {1, UI_LIMIT_PG, 0, 0, {0}, 0, 0};
  const struct ui_watch_subject c = {0, UI_RATING_C, 0};
  const struct ui_watch_subject pg = {0, UI_RATING_PG, 0};
  const struct ui_watch_subject m = {0, UI_RATING_M, 0};
  const struct ui_watch_subject r18 = {0, UI_RATING_R18, 0};
  const struct ui_watch_subject unrated = {0, UI_RATING_NONE, 0};
  const struct ui_watch_subject blocked_g = {1, UI_RATING_G, 0};
  expect(ui_parental_reason(&parental, c) == UI_LOCK_NONE, "reasons", "C under PG plays");
  expect(ui_parental_reason(&parental, pg) == UI_LOCK_NONE, "reasons", "PG under PG plays");
  expect(ui_parental_reason(&parental, m) == UI_LOCK_RATING, "reasons", "M under PG locks");
  expect(ui_parental_reason(&parental, r18) == UI_LOCK_RATING, "reasons", "R18+ locks");
  expect(ui_parental_reason(&parental, unrated) == UI_LOCK_NONE, "reasons",
    "unrated plays by default");
  expect(ui_parental_reason(&parental, blocked_g) == UI_LOCK_CHANNEL, "reasons",
    "a blocked channel locks whatever the rating");
  parental.unrated_needs_pin = 1;
  expect(ui_parental_reason(&parental, unrated) == UI_LOCK_UNRATED, "reasons",
    "unrated locks when chosen");
  const struct ui_watch_subject radio = {0, UI_RATING_NONE, 1};
  const struct ui_watch_subject blocked_radio = {1, UI_RATING_NONE, 1};
  expect(ui_parental_reason(&parental, radio) == UI_LOCK_NONE, "reasons",
    "radio plays though its programmes carry no rating");
  expect(ui_parental_reason(&parental, blocked_radio) == UI_LOCK_CHANNEL, "reasons",
    "a blocked radio station still locks");
  parental.pin_set = 0;
  expect(ui_parental_reason(&parental, m) == UI_LOCK_NONE, "reasons", "no PIN, no lock");
  expect(!ui_parental_active(&parental), "reasons", "no PIN is not active");
  const struct ui_parental nothing = {1, UI_LIMIT_NONE, 0, 0, {0}, 0, 0};
  expect(!ui_parental_active(&nothing), "reasons", "a PIN alone is not active");
  expect(ui_parental_reason(&nothing, r18) == UI_LOCK_NONE, "reasons", "no limit plays R18+");
  const struct ui_parental blocks_only = {1, UI_LIMIT_NONE, 0, 2, {0}, 0, 0};
  expect(ui_parental_active(&blocks_only), "reasons", "blocked channels alone are active");
  expect(ui_parental_reason(&blocks_only, blocked_g) == UI_LOCK_CHANNEL, "reasons",
    "blocked channel with no limit");
  expect(ui_parental_reason(&blocks_only, m) == UI_LOCK_NONE, "reasons",
    "no limit plays M on other channels");
}

static void test_unlocks_until_programme_end(void) {
  struct ui_unlocks unlocks;
  ui_unlocks_clear(&unlocks);
  const int64_t now = 1000;
  ui_unlocks_add(&unlocks, CHANNEL_A, ui_unlock_until(1600, now, 0), now);
  expect(ui_unlocks_has(&unlocks, CHANNEL_A, now), "programme", "unlocked now");
  expect(ui_unlocks_has(&unlocks, CHANNEL_A, 1599), "programme", "unlocked until the end");
  expect(!ui_unlocks_has(&unlocks, CHANNEL_A, 1600), "programme", "locked at the boundary");
  expect(!ui_unlocks_has(&unlocks, CHANNEL_B, now), "programme", "other channels stay locked");
  expect(ui_unlock_until(0, now, 0) == UI_UNLOCK_FOREVER, "programme",
    "no programme end lasts until standby");
  expect(ui_unlock_until(900, now, 0) == UI_UNLOCK_FOREVER, "programme",
    "an ended programme lasts until standby");
  ui_unlocks_add(&unlocks, CHANNEL_A, 2000, 1700);
  expect(unlocks.count == 1, "programme", "an expired unlock is replaced, not kept");
  expect(ui_unlocks_has(&unlocks, CHANNEL_A, 1900), "programme", "the next unlock counts");
  expect(!ui_unlocks_has(&unlocks, "", now), "programme", "an empty key is never unlocked");
}

static void test_unlocks_forget_and_clear(void) {
  struct ui_unlocks unlocks;
  ui_unlocks_clear(&unlocks);
  ui_unlocks_add(&unlocks, "recording:abc", UI_UNLOCK_FOREVER, 0);
  ui_unlocks_add(&unlocks, CHANNEL_A, UI_UNLOCK_FOREVER, 0);
  ui_unlocks_forget(&unlocks, "recording:abc");
  expect(!ui_unlocks_has(&unlocks, "recording:abc", 5), "forget", "the recording relocks");
  expect(ui_unlocks_has(&unlocks, CHANNEL_A, 5), "forget", "the channel stays unlocked");
  ui_unlocks_clear(&unlocks);
  expect(!ui_unlocks_has(&unlocks, CHANNEL_A, 5), "clear", "standby relocks everything");
  expect(unlocks.count == 0, "clear", "nothing is left");
}

static void test_unlocks_full(void) {
  struct ui_unlocks unlocks;
  ui_unlocks_clear(&unlocks);
  char key[16];
  for (int i = 0; i <= UI_UNLOCK_LIMIT; i++) {
    snprintf(key, sizeof key, "key%d", i);
    ui_unlocks_add(&unlocks, key, UI_UNLOCK_FOREVER, 0);
  }
  expect(unlocks.count == UI_UNLOCK_LIMIT, "full", "the list stays at its limit");
  expect(!ui_unlocks_has(&unlocks, "key0", 1), "full", "the oldest unlock goes first");
  snprintf(key, sizeof key, "key%d", UI_UNLOCK_LIMIT);
  expect(ui_unlocks_has(&unlocks, key, 1), "full", "the newest unlock is kept");
}

static void test_hours(void) {
  const struct ui_pin_hours always = {0, 360, 1230};
  const struct ui_pin_hours day = {1, 360, 1230};
  expect(ui_pin_needed_at(&always, 0), "hours", "Always needs the PIN at midnight");
  expect(!ui_pin_needed_at(&day, 359), "hours", "5:59am plays");
  expect(ui_pin_needed_at(&day, 360), "hours", "6:00am needs the PIN");
  expect(ui_pin_needed_at(&day, 1229), "hours", "8:29pm needs the PIN");
  expect(!ui_pin_needed_at(&day, 1230), "hours", "8:30pm plays");
  const struct ui_parental parental = {1, UI_LIMIT_PG, 0, 1, day, 0, 0};
  const struct ui_watch_subject blocked = {1, UI_RATING_G, 0};
  expect(ui_parental_reason_at(&parental, blocked, 720) == UI_LOCK_CHANNEL, "hours",
    "a blocked channel locks at noon");
  expect(ui_parental_reason_at(&parental, blocked, 1300) == UI_LOCK_NONE, "hours",
    "a blocked channel plays at 9:40pm");
  expect(ui_parental_active(&parental), "hours", "controls stay active outside the hours");
}

static void test_hours_over_midnight(void) {
  const struct ui_pin_hours night = {1, 21 * 60, 7 * 60};
  expect(ui_pin_needed_at(&night, 21 * 60), "midnight", "9pm needs the PIN");
  expect(ui_pin_needed_at(&night, 0), "midnight", "midnight needs the PIN");
  expect(ui_pin_needed_at(&night, 7 * 60 - 1), "midnight", "6:59am needs the PIN");
  expect(!ui_pin_needed_at(&night, 7 * 60), "midnight", "7am plays");
  expect(!ui_pin_needed_at(&night, 12 * 60), "midnight", "noon plays");
}

static void test_hours_fail_closed(void) {
  const struct ui_pin_hours day = {1, 360, 1230};
  const struct ui_pin_hours same = {1, 360, 360};
  const struct ui_pin_hours broken = {1, -5, 9999};
  expect(ui_pin_needed_at(&day, UI_MINUTE_UNKNOWN), "closed", "an unknown clock needs the PIN");
  expect(ui_pin_needed_at(&day, UI_MINUTES_PER_DAY), "closed", "a bad minute needs the PIN");
  expect(ui_pin_needed_at(&same, 0), "closed", "equal times need the PIN all day");
  expect(ui_pin_needed_at(&broken, 720), "closed", "broken hours need the PIN all day");
}

static void test_hours_steps(void) {
  expect(ui_pin_hours_step(360, 1230, 1) == 375, "steps", "one press is 15 minutes");
  expect(ui_pin_hours_step(0, 1230, -1) == 1425, "steps", "before midnight is 11:45pm");
  expect(ui_pin_hours_step(1425, 1230, 1) == 0, "steps", "after 11:45pm is midnight");
  expect(ui_pin_hours_step(1215, 1230, 1) == 1245, "steps", "a step skips the other time");
  expect(ui_pin_hours_step(1245, 1230, -1) == 1215, "steps", "a step back skips it too");
}

static void test_unlock_duration(void) {
  expect(ui_unlock_until(1600, 1000, 15) == 1900, "duration",
    "15 minutes runs past the end of the programme");
  expect(ui_unlock_until(9000, 1000, 15) == 1900, "duration", "15 minutes ends before it");
  expect(ui_unlock_until(0, 1000, 180) == 11800, "duration", "3 hours for a recording");
  expect(ui_unlock_minutes_valid(120) && !ui_unlock_minutes_valid(45), "duration",
    "only the listed choices");
}

static void test_store_hours(void) {
  unlink(parental_file);
  parental_load(parental_file);
  struct ui_pin_hours kept = parental_hours();
  expect(!kept.limited && kept.from == 360 && kept.until == 1230, "store hours",
    "Always, with 6:00am and 8:30pm ready");
  expect(!parental_set_hours(&(struct ui_pin_hours){1, 1260, 420}), "store hours", "hours save");
  expect(parental_set_hours(&(struct ui_pin_hours){1, 420, 420}), "store hours",
    "equal times are refused");
  expect(!parental_set_unlock_minutes(30), "store hours", "the duration saves");
  expect(parental_set_unlock_minutes(31), "store hours", "31 minutes is refused");
  parental_load(parental_file);
  kept = parental_hours();
  expect(kept.limited && kept.from == 1260 && kept.until == 420, "store hours", "hours load");
  expect(parental_unlock_minutes() == 30, "store hours", "the duration loads");
  write_file("hours=1 7 900\nunlock=44\nhours=1 60\nhours=9 0 60\n");
  parental_load(parental_file);
  kept = parental_hours();
  expect(!kept.limited && kept.from == 360 && !parental_unlock_minutes(), "store hours",
    "bad lines leave Always");
}

static void test_store_defaults(void) {
  unlink(parental_file);
  parental_load(parental_file);
  expect(parental_limit() == UI_LIMIT_NONE, "defaults", "no limit");
  expect(!parental_unrated_needs_pin(), "defaults", "unrated allowed");
  expect(parental_blocked_count() == 0, "defaults", "no blocked channels");
  expect(!parental_any_set(), "defaults", "nothing set");
}

static void test_store_round_trip(void) {
  unlink(parental_file);
  parental_load(parental_file);
  const unsigned before = parental_generation();
  expect(!parental_set_limit(UI_LIMIT_PG), "round trip", "limit saves");
  expect(!parental_set_unrated_needs_pin(1), "round trip", "unrated saves");
  expect(!parental_set_channel_blocked(CHANNEL_A, 1), "round trip", "block saves");
  expect(!parental_set_channel_blocked(CHANNEL_B, 1), "round trip", "second block saves");
  expect(!parental_set_channel_blocked(CHANNEL_A, 1), "round trip", "blocking twice is fine");
  expect(parental_generation() != before, "round trip", "changes move the generation");
  parental_load(parental_file);
  expect(parental_limit() == UI_LIMIT_PG, "round trip", "limit loads");
  expect(parental_unrated_needs_pin(), "round trip", "unrated loads");
  expect(parental_blocked_count() == 2, "round trip", "both blocks load once");
  expect(parental_channel_blocked(CHANNEL_A), "round trip", "first block loads");
  expect(!parental_set_channel_blocked("stream-0123456789abcdef", 1) &&
    parental_channel_blocked("stream-0123456789abcdef"), "round trip", "your own stream is blocked");
  expect(!parental_set_channel_blocked("stream-0123456789abcdef", 0), "round trip",
    "and unblocked");
  expect(parental_set_channel_blocked("stream-../../etc", 1) != 0, "round trip",
    "a stream id has one form");
  expect(!parental_set_channel_blocked(CHANNEL_A, 0), "round trip", "unblock saves");
  parental_load(parental_file);
  expect(!parental_channel_blocked(CHANNEL_A), "round trip", "unblock loads");
  expect(parental_channel_blocked(CHANNEL_B), "round trip", "the other block stays");
  expect(parental_any_set(), "round trip", "something is set");
}

static void test_store_rejects_bad_input(void) {
  write_file("limit=7\nunrated=2\nblocked=not-hex!\nblocked=\nnonsense\nblocked=" CHANNEL_A "\n");
  parental_load(parental_file);
  expect(parental_limit() == UI_LIMIT_NONE, "bad", "a bad limit is no limit");
  expect(!parental_unrated_needs_pin(), "bad", "a bad unrated value is allowed");
  expect(parental_blocked_count() == 1, "bad", "only the good uuid is blocked");
  expect(parental_set_channel_blocked("../etc", 1) != 0, "bad", "a bad uuid is refused");
  expect(parental_set_channel_blocked(NULL, 1) != 0, "bad", "a missing uuid is refused");
  expect(!parental_channel_blocked(NULL), "bad", "a missing uuid is not blocked");
}

static void test_store_unread(void) {
  unlink(parental_file);
  parental_load(parental_file);
  expect(!parental_read_again(), "unread", "no file is fine");
  mkdir(parental_file, 0755);
  parental_load(parental_file);
  expect(parental_read_again(), "unread", "a file that gives no data is reported");
  struct ui_parental closed;
  parental_describe(1, &closed);
  const struct ui_watch_subject cartoon = {0, UI_RATING_G, 0};
  const struct ui_watch_subject station = {0, UI_RATING_NONE, 1};
  expect(ui_parental_reason(&closed, cartoon) == UI_LOCK_CHANNEL &&
    ui_parental_reason(&closed, station) == UI_LOCK_CHANNEL &&
    ui_parental_stream_reason_at(&closed, 0, 1, 720) == UI_LOCK_CHANNEL &&
    ui_parental_reason_at(&closed, cartoon, 720) == UI_LOCK_CHANNEL, "unread",
    "everything asks for the PIN at each hour");
  parental_describe(0, &closed);
  expect(ui_parental_reason(&closed, cartoon) == UI_LOCK_NONE, "unread", "with no PIN nothing does");
  expect(parental_any_set() && parental_limit() == UI_LIMIT_G && !parental_hours().limited, "unread",
    "the settings show closed values");
  const struct ui_pin_hours evening = {1, 1260, 420};
  expect(parental_set_limit(UI_LIMIT_M) && parental_set_unrated_needs_pin(0) &&
    parental_set_hours(&evening) && parental_set_unlock_minutes(30) &&
    parental_set_channel_blocked(CHANNEL_B, 1), "unread", "each change is refused");
  expect(parental_limit() == UI_LIMIT_G && !parental_channel_blocked(CHANNEL_B), "unread",
    "and changes nothing");
  rmdir(parental_file);
  write_file("limit=2\nblocked=" CHANNEL_A "\n");
  expect(!parental_set_unlock_minutes(30) && parental_limit() == UI_LIMIT_PG &&
    parental_channel_blocked(CHANNEL_A), "unread", "a change reads the file first and keeps it");
  parental_load(parental_file);
  expect(parental_limit() == UI_LIMIT_PG && parental_channel_blocked(CHANNEL_A) &&
    parental_unlock_minutes() == 30, "unread", "the file has the old limits and the change");
  parental_describe(1, &closed);
  expect(ui_parental_reason(&closed, cartoon) == UI_LOCK_NONE, "unread", "and G plays again");
  expect(!parental_read_again() && parental_channel_blocked(CHANNEL_A), "unread",
    "and read again later");
  write_file("blocked=" CHANNEL_B "\n");
  expect(!parental_read_again() && !parental_channel_blocked(CHANNEL_B), "unread",
    "a file that was read is left alone");
}

static void test_store_describe(void) {
  unlink(parental_file);
  parental_load(parental_file);
  parental_set_limit(UI_LIMIT_M);
  parental_set_channel_blocked(CHANNEL_B, 1);
  struct ui_parental described;
  parental_describe(1, &described);
  expect(described.pin_set && described.limit == UI_LIMIT_M && described.blocked_count == 1 &&
    !described.unrated_needs_pin, "describe", "the store fills the rules");
  const struct ui_watch_subject ma = {0, UI_RATING_MA15, 0};
  expect(ui_parental_reason(&described, ma) == UI_LOCK_RATING, "describe", "MA15+ locks under M");
  parental_set_channel_blocked(CHANNEL_A, 1);
  char blocked[PARENTAL_BLOCKED_LIMIT][UI_CHANNEL_UUID_SIZE];
  expect(parental_copy_blocked(blocked, PARENTAL_BLOCKED_LIMIT) == 2, "describe",
    "the copy holds both blocked channels");
  expect(!strcmp(blocked[0], CHANNEL_B) && !strcmp(blocked[1], CHANNEL_A), "describe",
    "the copy keeps the block order");
  expect(parental_copy_blocked(blocked, 1) == 1, "describe", "the copy stops at the limit");
}

static void write_file(const char *text) {
  FILE *file = fopen(parental_file, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

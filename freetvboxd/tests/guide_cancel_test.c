#include <pthread.h>

#ifdef __APPLE__
#define pthread_condattr_setclock(attributes, clock) ((void)(attributes))
#endif
#include "guide.c"
#include "fake_tvheadend.h"

static void test_programme(void);
static void test_programme_that_starts(void);
static void test_programme_already_recording(void);
static void test_series_episode(void);
static void test_series_cancel_with_a_waiting_entry(void);
static void test_series_cancel_stops_the_next_episode(void);
static void test_live_step(void);
static void test_record_after_the_recorder_moves_the_programme(void);
static void test_marks_follow_the_shown_programme(void);
static void test_new_guide_comes_with_its_marks(void);
static void test_stop_after_a_new_number(void);
static void test_number_of_another_programme(void);
static void test_next_programme_is_never_the_one_on_now(void);
static void test_booked_by_a_series(void);
static void test_show_that_ended(void);
static void test_minute_check(void);
static void test_unknown_programme(void);
static void test_recorder_refuses_a_second_entry(void);
static void test_booked_by_the_web_app_at_the_same_time(void);
static void test_next_episode_of_a_recorded_one(void);
static void test_stop_between_two_episodes(void);
static void test_stop_of_an_episode_that_started_early(void);
static void test_number_of_another_booking(void);
static void test_series_cancelled_after_the_episode_ended(void);
static void test_series_cancelled_after_the_next_programme_began(void);
static void test_live_programme_that_the_recorder_lost(void);
static void test_new_numbers_at_each_read(void);
static void test_network_without_a_guide(void);
static void show_two_episodes(int64_t change);
static struct fake_entry *add_episode(const char *uuid, unsigned id, int64_t start, int64_t stop);
static int entry_with_start(int64_t start);
static int recorder_refuses(unsigned event_id);
static cJSON *create_by_time(const char *form);
static struct fake_entry *add_event_entry(const char *uuid, unsigned event_id);
static void show_guide(const struct fake_event *events, int count);
static void on_air(unsigned id, const char *title, int64_t start, int64_t stop);
static const char *press(enum ui_guide_action action, uint32_t event_id);
static int mark_of_event(uint32_t event_id);
static struct fake_entry *book(const char *uuid, unsigned event_id, const char *rule);

static int noted;
static unsigned created_event;
static int created_count;
static long long timed_seconds;
static int web_app_books_first;

int main(void) {
  test_programme();
  test_programme_that_starts();
  test_programme_already_recording();
  test_series_episode();
  test_series_cancel_with_a_waiting_entry();
  test_series_cancel_stops_the_next_episode();
  test_live_step();
  test_record_after_the_recorder_moves_the_programme();
  test_marks_follow_the_shown_programme();
  test_new_guide_comes_with_its_marks();
  test_stop_after_a_new_number();
  test_number_of_another_programme();
  test_next_programme_is_never_the_one_on_now();
  test_booked_by_a_series();
  test_show_that_ended();
  test_minute_check();
  test_unknown_programme();
  test_recorder_refuses_a_second_entry();
  test_booked_by_the_web_app_at_the_same_time();
  test_next_episode_of_a_recorded_one();
  test_stop_between_two_episodes();
  test_stop_of_an_episode_that_started_early();
  test_number_of_another_booking();
  test_series_cancelled_after_the_episode_ended();
  test_series_cancelled_after_the_next_programme_began();
  test_live_programme_that_the_recorder_lost();
  test_new_numbers_at_each_read();
  test_network_without_a_guide();
  return fake_finish("guide_cancel_test");
}

static void test_network_without_a_guide(void) {
  const unsigned char none[] = {0};
  const unsigned char some[] = {1};
  char text[UI_LONG_TEXT] = "";
  guide_channel_count = tvh_read_guide_channels(guide_channels, 1);
  note_guide_gaps(none, 1);
  finish_update(1);
  expect(guide_take_message(text, sizeof text) &&
    !strcmp(text, "Guide updated. No guide for SBS ONE"), "an update names the network it missed");
  note_guide_gaps(some, 1);
  finish_update(1);
  expect(!guide_take_message(text, sizeof text), "a full guide needs no words");
}

static void test_programme(void) {
  fake_reset();
  struct fake_entry *entry = book("aa01", 7, "");
  expect(!strcmp(cancel(7), "Recording cancelled"), "Guide cancels a programme");
  expect(entry->state == FAKE_FREED && !fake_crashes, "the entry is removed without a crash");
}

static void test_programme_that_starts(void) {
  fake_reset();
  struct fake_entry *entry = book("aa01", 7, "");
  fake_starts_before = "/api/idnode/save";
  expect(!strcmp(cancel(7), "Recording cancelled"), "the programme starts during the cancel");
  expect(entry->state == FAKE_ENDED && entry->has_file, "it stops and keeps its file");
}

static void test_programme_already_recording(void) {
  fake_reset();
  struct fake_entry *entry = book("aa01", 7, "");
  entry->state = FAKE_RECORDING;
  entry->has_file = 1;
  expect(!strcmp(cancel_entry("aa01", "Recording cancelled", "Recording stopped"),
    "Recording stopped"), "a recording that runs is stopped");
  expect(entry->state == FAKE_ENDED && entry->has_file && !fake_deletes, "with its file");
}

static void test_series_episode(void) {
  fake_reset();
  struct fake_entry *entry = book("aa01", 7, "eeee");
  noted = 0;
  expect(!strcmp(cancel(7), "Recording cancelled"), "Guide cancels an episode");
  expect(entry->off && entry->state == FAKE_SCHEDULED && noted == 1 && !fake_deletes,
    "the episode stays off");
}

static void test_series_cancel_with_a_waiting_entry(void) {
  fake_reset();
  snprintf(fake_rule.uuid, sizeof fake_rule.uuid, "eeee");
  snprintf(fake_rule.name, sizeof fake_rule.name, "Harbour Patrol");
  fake_rule.books = 7;
  struct fake_entry *entry = book("aa01", 7, "eeee");
  expect(!strcmp(stop_and_cancel_series(7), ""), "stop and cancel the series");
  fake_reschedule();
  expect(entry->state == FAKE_FREED && fake_entry_count == 1 && !fake_rule.uuid[0] &&
    !fake_crashes, "the rule and its entry are gone");
}

static void test_series_cancel_stops_the_next_episode(void) {
  static const char *const names[] = {"aa01", "bb02", "cc03", "dd04"};
  static const char *const rules[] = {"eeee", "eeee", "ffff", "eeee"};
  struct fake_entry *entries[4];
  fake_reset();
  snprintf(fake_rule.uuid, sizeof fake_rule.uuid, "eeee");
  snprintf(fake_rule.name, sizeof fake_rule.name, "Harbour Patrol");
  memset(upcoming, 0, sizeof upcoming[0] * 4);
  upcoming_count = 4;
  for (int i = 0; i < 4; i++) {
    entries[i] = fake_add(names[i], 7 + (unsigned)i, i < 3 ? FAKE_RECORDING : FAKE_SCHEDULED);
    snprintf(entries[i]->autorec, sizeof entries[i]->autorec, "%s", rules[i]);
    upcoming[i].event_id = 7 + (unsigned)i;
    upcoming[i].recording = i < 3;
    snprintf(upcoming[i].uuid, sizeof upcoming[i].uuid, "%s", names[i]);
    snprintf(upcoming[i].autorec, sizeof upcoming[i].autorec, "%s", rules[i]);
    snprintf(upcoming[i].title, sizeof upcoming[i].title, "Harbour Patrol");
  }
  expect(!strcmp(stop_and_cancel_series(7), ""), "cancel a series with two running episodes");
  expect(entries[0]->state == FAKE_ENDED, "the episode on now stops");
  expect(entries[1]->state == FAKE_ENDED, "the next episode, already recording, stops too");
  expect(entries[2]->state == FAKE_RECORDING, "another series goes on");
  expect(!fake_rule.uuid[0] && !fake_crashes, "the rule is gone");
}

static void test_live_step(void) {
  fake_reset();
  struct fake_entry *entry = book("aa01", 0, "");
  const struct live_record_step step = {LIVE_RECORD_CANCEL, "aa01"};
  expect(!run_step(&step)[0], "the live banner cancels a manual recording that waits");
  expect(entry->state == FAKE_FREED && !fake_crashes, "without a crash");
}

static void test_record_after_the_recorder_moves_the_programme(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{10697, "The Long Film", now - 3600, now + 3600}}, 1);
  on_air(11153, "The Long Film", now - 3524, now + 3676);
  expect(!strcmp(press(UI_GUIDE_RECORD_LIVE, 10697), ""), "Record works after a new number");
  expect(created_event == 11153 && created_count == 1, "it records the programme on the screen");
  expect(guide_changed, "and the guide is read again");
}

static void test_marks_follow_the_shown_programme(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{10697, "The Long Film", now - 3600, now + 3600}}, 1);
  on_air(11153, "The Long Film", now - 3524, now + 3676);
  press(UI_GUIDE_RECORD_LIVE, 10697);
  refresh_marks(0);
  expect(mark_of_event(10697) == UI_GUIDE_RECORDING, "the programme on the screen has its mark");
  fake_entries[0].broadcast = 0;
  refresh_marks(0);
  expect(mark_of_event(10697) == UI_GUIDE_RECORDING, "also when the recorder drops the link");
  show_guide((struct fake_event[]){{11153, "The Long Film", now - 3524, now + 3676}}, 1);
  fake_entries[0].broadcast = 11153;
  refresh_marks(0);
  expect(mark_of_event(11153) == UI_GUIDE_RECORDING && mark_of_event(10697) < 0,
    "and the mark moves with the next guide");
}

static void test_new_guide_comes_with_its_marks(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{12193, "Harbour Patrol", now - 1800, now + 1800}}, 1);
  struct fake_entry *entry = fake_add("aa01", 12193, FAKE_RECORDING);
  entry->start = now - 1800;
  entry->stop = now + 1800;
  refresh_marks(0);
  static struct ui_guide_event event;
  event = (struct ui_guide_event){.start = now - 1795, .stop = now + 1810, .id = 12195, .title = 1};
  static struct ui_guide fresh = {.events = &event, .event_count = 1, .channel_count = 1,
    .text = "\0Harbour Patrol", .text_size = 16};
  fresh.channels[0].number = 10;
  const unsigned generation = marks_generation;
  publish_guide_with_marks(&fresh);
  expect(published == &fresh && mark_of_event(12195) == UI_GUIDE_RECORDING,
    "a new guide arrives with the mark of a recording that runs");
  expect(marks_generation != generation, "and the screen takes the mark");
  published = NULL;
}

static void test_stop_after_a_new_number(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{10697, "The Long Film", now - 3600, now + 3600}}, 1);
  on_air(11153, "The Long Film", now - 3524, now + 3676);
  press(UI_GUIDE_RECORD_LIVE, 10697);
  expect(!strcmp(press(UI_GUIDE_CANCEL, 10697), "Recording stopped"), "Stop finds the recording");
  expect(fake_entries[0].state == FAKE_ENDED, "and stops it");
}

static void test_number_of_another_programme(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{500, "The Long Film", now - 3600, now + 3600}}, 1);
  on_air(500, "Late News", now + 20000, now + 21800);
  on_air(501, "The Long Film", now - 3600, now + 3600);
  press(UI_GUIDE_RECORD, 500);
  expect(created_event == 501, "a number that now belongs to another programme is not recorded");
}

static void test_next_programme_is_never_the_one_on_now(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{60, "Quiz", now - 1700, now + 60},
    {61, "Evening Drama", now + 60, now + 3660}}, 2);
  on_air(60, "Quiz", now - 1700, now + 60);
  const char *result = press(UI_GUIDE_RECORD_LIVE, 61);
  expect(!created_count && result[0], "a next programme that is gone does not record this one");
  on_air(77, "Evening Drama", now + 120, now + 3720);
  press(UI_GUIDE_RECORD_LIVE, 61);
  expect(created_event == 77, "a next programme with a new number is recorded");
}

static void test_booked_by_a_series(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{70, "Harbour Patrol", now + 600, now + 4200}}, 1);
  on_air(90, "Harbour Patrol", now + 660, now + 4260);
  struct fake_entry *entry = fake_add("aa01", 90, FAKE_SCHEDULED);
  entry->start = now + 660;
  entry->stop = now + 4260;
  refresh_marks(0);
  expect(mark_of_event(70) == UI_GUIDE_SCHEDULED, "a series booking shows on the old number");
  expect(!strcmp(press(UI_GUIDE_RECORD, 70), "Recording scheduled") && !created_count,
    "and Record does not book it twice");
}

static void test_show_that_ended(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{80, "Quiz", now - 1800, now + 30}}, 1);
  on_air(81, "Evening Drama", now - 5, now + 3600);
  expect(strstr(press(UI_GUIDE_RECORD_LIVE, 80), "Evening Drama") && created_event == 81,
    "Record on live TV records what is on, and names it, when the old programme is gone");
}

static void test_minute_check(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{10697, "The Long Film", now - 3600, now + 3600}}, 1);
  on_air(10697, "The Long Film", now - 3600, now + 3600);
  guide_read_at = monotonic_seconds() - 100;
  look_for_moved_programmes();
  expect(!guide_changed, "a guide that fits is left alone");
  fake_events[0].id = 11153;
  look_for_moved_programmes();
  expect(guide_changed, "a new number on air makes the box read the guide again");
  guide_changed = 0;
  look_for_moved_programmes();
  expect(!guide_changed, "but only once for each number");
}

static void test_unknown_programme(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{10697, "The Long Film", now - 3600, now + 3600}}, 1);
  expect(!strcmp(press(UI_GUIDE_RECORD, 10697), "That programme is no longer in the guide"),
    "a programme that is gone is refused");
  refresh_marks(0);
  expect(!created_count && mark_of_event(10697) < 0, "with no mark");
}

static void test_recorder_refuses_a_second_entry(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{70, "Evening Drama", now + 600, now + 4200}}, 1);
  on_air(70, "Evening Drama", now + 600, now + 4200);
  struct fake_entry *by_time = add_episode("aa01", 0, now + 600, now + 1200);
  snprintf(by_time->title, sizeof by_time->title, "Ten 7:30pm");
  expect(!strcmp(press(UI_GUIDE_RECORD, 70), "The recording could not be scheduled"),
    "Record says so when the recorder makes no recording");
  expect(!strcmp(press(UI_GUIDE_RECORD_LIVE, 70), "The recording could not be scheduled"),
    "also on live TV");
}

static void test_booked_by_the_web_app_at_the_same_time(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{70, "Harbour Patrol", now + 600, now + 4200}}, 1);
  on_air(70, "Harbour Patrol", now + 600, now + 4200);
  web_app_books_first = 1;
  expect(!strcmp(press(UI_GUIDE_RECORD, 70), "Recording scheduled"),
    "Record is right when the web app books the programme first");
  web_app_books_first = 0;
}

static void test_next_episode_of_a_recorded_one(void) {
  const int64_t change = (int64_t)time(NULL) + 600;
  show_two_episodes(change);
  add_episode("aa01", 7, change - 1800, change + 120)->state = FAKE_RECORDING;
  press(UI_GUIDE_RECORD, 8);
  expect(created_event == 8, "Record books the next episode while the first one overlaps it");
}

static void test_stop_between_two_episodes(void) {
  const int64_t change = (int64_t)time(NULL) + 600;
  show_two_episodes(change);
  struct fake_entry *next = add_episode("bb02", 12, change - 120, change + 1680);
  struct fake_entry *first = add_episode("aa01", 11, change - 1800, change - 120);
  first->state = FAKE_RECORDING;
  refresh_marks(0);
  expect(mark_of_event(7) == UI_GUIDE_RECORDING && mark_of_event(8) == UI_GUIDE_SCHEDULED,
    "each episode has its own mark after new numbers");
  press(UI_GUIDE_CANCEL, 7);
  expect(first->state == FAKE_ENDED && next->state == FAKE_SCHEDULED,
    "Stop stops the episode on now and keeps the next one");
}

static void test_stop_of_an_episode_that_started_early(void) {
  const int64_t change = (int64_t)time(NULL) + 100;
  show_two_episodes(change);
  struct fake_entry *next = add_episode("bb02", 8, change, change + 1800);
  next->state = FAKE_RECORDING;
  refresh_marks(0);
  expect(mark_of_event(7) == -1 && mark_of_event(8) == UI_GUIDE_RECORDING,
    "only the next episode is marked as recording");
  press(UI_GUIDE_CANCEL, 8);
  expect(next->state == FAKE_ENDED, "Stop ends an episode that started before its time");
}

static void test_number_of_another_booking(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{500, "The Long Film", now - 3600, now + 3600}}, 1);
  struct fake_entry *news = add_episode("aa01", 500, now + 20000, now + 21800);
  snprintf(news->title, sizeof news->title, "Late News");
  struct fake_entry *film = add_episode("bb02", 501, now - 3600, now + 3600);
  snprintf(film->title, sizeof film->title, "The Long Film");
  film->state = FAKE_RECORDING;
  refresh_marks(0);
  press(UI_GUIDE_CANCEL, 500);
  expect(news->state == FAKE_SCHEDULED && film->state == FAKE_ENDED,
    "a number that now belongs to another booking does not cancel it");
}

static void test_series_cancelled_after_the_episode_ended(void) {
  static const enum ui_guide_action answers[] = {UI_GUIDE_STOP_AND_CANCEL_SERIES,
    UI_GUIDE_CANCEL_SERIES};
  for (int i = 0; i < 2; i++) {
    const int64_t change = (int64_t)time(NULL) - 5;
    show_two_episodes(change);
    snprintf(fake_rule.uuid, sizeof fake_rule.uuid, "eeee");
    snprintf(fake_rule.name, sizeof fake_rule.name, "Harbour Patrol");
    snprintf(fake_rule.comment, sizeof fake_rule.comment, RECORDING_RULES_SERIES_COMMENT);
    struct fake_entry *first = add_episode("aa01", 7, change - 1800, change);
    first->state = FAKE_ENDED;
    struct fake_entry *next = add_episode("bb02", 8, change, change + 1800);
    snprintf(next->autorec, sizeof next->autorec, "eeee");
    next->state = FAKE_RECORDING;
    press(answers[i], 7);
    expect(!fake_rule.uuid[0], "the series goes although its episode ended before the answer");
    expect(next->state == (i ? FAKE_RECORDING : FAKE_ENDED),
      "Stop and cancel also stops the episode on now");
  }
}

static void test_series_cancelled_after_the_next_programme_began(void) {
  const int64_t change = (int64_t)time(NULL) - 5;
  show_two_episodes(change);
  snprintf(fake_rule.uuid, sizeof fake_rule.uuid, "eeee");
  snprintf(fake_rule.name, sizeof fake_rule.name, "Harbour Patrol");
  snprintf(fake_rule.comment, sizeof fake_rule.comment, RECORDING_RULES_SERIES_COMMENT);
  static const char *const titles[] = {"Harbour Patrol", "Harbour Patrol", "Harbour Patrol",
    "Late News"};
  static const char *const rules[] = {"eeee", "", "ffff", ""};
  static const char *const names[] = {"aa01", "bb02", "cc03", "dd04"};
  struct fake_entry *entries[4];
  for (int i = 0; i < 4; i++) {
    entries[i] = add_episode(names[i], i ? 6 + (unsigned)i : 8, i ? change - 1800 : change,
      i ? change + 600 : change + 1800);
    entries[i]->state = FAKE_RECORDING;
    snprintf(entries[i]->title, sizeof entries[i]->title, "%s", titles[i]);
    snprintf(entries[i]->autorec, sizeof entries[i]->autorec, "%s", rules[i]);
  }
  press(UI_GUIDE_STOP_AND_CANCEL_SERIES, 8);
  expect(!fake_rule.uuid[0] && entries[0]->state == FAKE_ENDED,
    "the series and the programme on now end");
  expect(entries[1]->state == FAKE_ENDED,
    "the recording that Record started just before the programme changed ends too");
  expect(entries[2]->state == FAKE_RECORDING, "a recording of another series goes on");
  expect(entries[3]->state == FAKE_RECORDING, "a recording of another show goes on");
}

static void test_live_programme_that_the_recorder_lost(void) {
  const int64_t now = (int64_t)time(NULL);
  show_guide((struct fake_event[]){{22902, "Test Cricket", now - 1200, now + 3600},
    {5967, "Seven News", now + 3600, now + 7200}}, 2);
  on_air(5967, "Seven News", now + 3600, now + 7200);
  timed_seconds = 0;
  expect(!strcmp(press(UI_GUIDE_RECORD_LIVE, 22902), ""),
    "Record works for the programme on the screen when the recorder has lost it");
  expect(!created_count && timed_seconds >= 3600 + 600 && timed_seconds <= 3660 + 600,
    "it records by time to the end of the programme and the extra minutes");
}

static void test_new_numbers_at_each_read(void) {
  static const int before_change[] = {90, 20, 0, -5, -60};
  fake_new_ids = 1;
  for (size_t i = 0; i < sizeof before_change / sizeof before_change[0]; i++) {
    const int64_t change = (int64_t)time(NULL) + before_change[i];
    show_two_episodes(change);
    press(UI_GUIDE_RECORD_LIVE, 8);
    press(UI_GUIDE_RECORD_LIVE, 8);
    expect(created_count == 1 && entry_with_start(change) == FAKE_RECORDING,
      "two presses of Record make one recording of the episode on the screen");
    press(UI_GUIDE_CANCEL, 8);
    expect(entry_with_start(change) == FAKE_ENDED, "Stop stops it");
    press(UI_GUIDE_RECORD_LIVE, 8);
    expect(created_count == 2, "Record makes a new recording after Stop");
    press(UI_GUIDE_CANCEL, 8);
    expect(fake_entries[1].state == FAKE_ENDED && !fake_crashes, "and Stop stops that one");
  }
  fake_new_ids = FAKE_NEW_IDS;
}

static void show_two_episodes(int64_t change) {
  show_guide((struct fake_event[]){{7, "Harbour Patrol", change - 1800, change},
    {8, "Harbour Patrol", change, change + 1800}}, 2);
  on_air(7, "Harbour Patrol", change - 1800, change);
  on_air(8, "Harbour Patrol", change, change + 1800);
}

static struct fake_entry *add_episode(const char *uuid, unsigned id, int64_t start, int64_t stop) {
  struct fake_entry *entry = fake_add(uuid, id, FAKE_SCHEDULED);
  entry->start = start;
  entry->stop = stop;
  return entry;
}

static int entry_with_start(int64_t start) {
  for (int i = 0; i < fake_entry_count; i++) {
    if (fake_entries[i].start == start) return (int)fake_entries[i].state;
  }
  return -1;
}

static void show_guide(const struct fake_event *events, int count) {
  static struct ui_guide_event shown[8];
  static char text[256];
  static struct ui_guide guide;
  const int keeps_recording = created_count > 0 && events[0].id == created_event;
  if (!keeps_recording) fake_reset();
  fake_now = (long long)time(NULL);
  size_t used = 1;
  for (int i = 0; i < count; i++) {
    shown[i] = (struct ui_guide_event){.start = events[i].start, .stop = events[i].stop,
      .id = events[i].id, .title = (uint32_t)used};
    used += (size_t)snprintf(text + used, sizeof text - used, "%s", events[i].title) + 1;
  }
  guide.channels[0].number = 10;
  guide.channel_count = 1;
  guide.events = shown;
  guide.event_count = count;
  guide.text = text;
  guide.text_size = (uint32_t)used;
  hold_guide(&guide);
  snprintf(config_uuid, sizeof config_uuid, "cccc");
  if (!keeps_recording) created_event = 0;
  if (!keeps_recording) created_count = 0;
  guide_changed = 0;
}

static void on_air(unsigned id, const char *title, int64_t start, int64_t stop) {
  fake_events[fake_event_count++] = (struct fake_event){id, title, start, stop};
}

static const char *press(enum ui_guide_action action, uint32_t event_id) {
  const struct request request = {.kind = REQUEST_EVENT, .action = action, .event_id = event_id,
    .forced = 1};
  read_upcoming();
  return perform_event(&request);
}

static int mark_of_event(uint32_t event_id) {
  for (int i = 0; i < mark_count; i++) {
    if (marks[i].event_id == event_id) return marks[i].state;
  }
  return -1;
}

static struct fake_entry *book(const char *uuid, unsigned event_id, const char *rule) {
  struct fake_entry *entry = fake_add(uuid, event_id, FAKE_SCHEDULED);
  snprintf(entry->autorec, sizeof entry->autorec, "%s", rule);
  upcoming_count = 1;
  memset(&upcoming[0], 0, sizeof upcoming[0]);
  upcoming[0].event_id = event_id;
  snprintf(upcoming[0].uuid, sizeof upcoming[0].uuid, "%s", uuid);
  snprintf(upcoming[0].autorec, sizeof upcoming[0].autorec, "%s", rule);
  return entry;
}

int tvh_stop_recording(const char *uuid) {
  char form[FAKE_FORM];
  snprintf(form, sizeof form, "uuid=%s", uuid);
  return tvh_post_form("/api/dvr/entry/stop", form);
}

int stopped_episodes_note(const char *uuid) {
  (void)uuid;
  return ++noted;
}

int tvh_read_series_rules(struct tvh_series_rule *rules, int limit) {
  if (!fake_rule.uuid[0] || limit < 1) return 0;
  memset(rules, 0, sizeof *rules);
  snprintf(rules->uuid, sizeof rules->uuid, "%s", fake_rule.uuid);
  snprintf(rules->name, sizeof rules->name, "%s", fake_rule.name);
  snprintf(rules->comment, sizeof rules->comment, "%s", fake_rule.comment);
  snprintf(rules->channel, sizeof rules->channel, "c1");
  rules->enabled = 1;
  return 1;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

cJSON *tvh_post_json(const char *path, const char *form) {
  if (!strcmp(path, "/api/dvr/entry/create")) return create_by_time(form);
  if (!strstr(path, "create_by_event")) return NULL;
  created_event = (unsigned)strtoul(strstr(form, "event_id=") + strlen("event_id="), NULL, 10);
  if (web_app_books_first) add_event_entry("ff01", created_event);
  if (recorder_refuses(created_event)) {
    created_event = 0;
    return cJSON_CreateObject();
  }
  created_count++;
  char uuid[16];
  snprintf(uuid, sizeof uuid, "dd%02d", created_count);
  struct fake_entry *entry = add_event_entry(uuid, created_event);
  cJSON *created = cJSON_CreateObject();
  cJSON_AddStringToObject(created, "uuid", entry->uuid);
  return created;
}

static cJSON *create_by_time(const char *form) {
  const char *start = strstr(form, "%22start%22%3A");
  const char *stop = strstr(form, "%22stop%22%3A");
  if (!start || !stop) return NULL;
  timed_seconds = strtoll(stop + strlen("%22stop%22%3A"), NULL, 10) -
    strtoll(start + strlen("%22start%22%3A"), NULL, 10);
  cJSON *created = cJSON_CreateObject();
  cJSON_AddStringToObject(created, "uuid", "ab12");
  return created;
}

static int recorder_refuses(unsigned event_id) {
  for (int i = 0; i < fake_event_count; i++) {
    if (fake_events[i].id != event_id) continue;
    const int state = entry_with_start(fake_events[i].start);
    return state == FAKE_SCHEDULED || state == FAKE_RECORDING;
  }
  return 1;
}

static struct fake_entry *add_event_entry(const char *uuid, unsigned event_id) {
  struct fake_entry *entry = fake_add(uuid, event_id, FAKE_RECORDING);
  for (int i = 0; i < fake_event_count; i++) {
    if (fake_events[i].id != event_id) continue;
    snprintf(entry->title, sizeof entry->title, "%s", fake_events[i].title);
    entry->start = fake_events[i].start;
    entry->stop = fake_events[i].stop;
  }
  return entry;
}

int tvh_remove_recording(const char *uuid) {
  (void)uuid;
  return 1;
}

int tvh_read_guide_channels(struct tvh_guide_channel *channels, int limit) {
  if (limit < 1) return 0;
  memset(channels, 0, sizeof *channels);
  channels->number = 10;
  snprintf(channels->uuid, sizeof channels->uuid, "c1");
  return 1;
}

int signal_check_channels(struct signal_channel *out, int limit) {
  if (limit < 1) return 0;
  *out = (struct signal_channel){184500000, 3, 0, "SBS ONE", "c1"};
  return 1;
}

int tvh_read_live_service(const char *uuid, struct tvh_live_service *service) {
  (void)uuid;
  (void)service;
  return 1;
}

int guide_builder_init(struct guide_builder *builder) {
  (void)builder;
  return 0;
}

int guide_builder_add_channel(struct guide_builder *builder, int number, const char *name) {
  (void)builder;
  (void)number;
  (void)name;
  return 0;
}

int guide_builder_add_events(struct guide_builder *builder, int channel, const cJSON *entries) {
  (void)builder;
  (void)channel;
  (void)entries;
  return 0;
}

struct ui_guide *guide_builder_finish(struct guide_builder *builder, int live) {
  (void)builder;
  (void)live;
  return NULL;
}

void guide_builder_discard(struct guide_builder *builder) { (void)builder; }

void guide_store_free(struct ui_guide *guide) { (void)guide; }

int guide_store_save(const struct ui_guide *guide, const char *path) {
  (void)guide;
  (void)path;
  return 0;
}

struct ui_guide *guide_store_load(const char *path, int64_t keep_after) {
  (void)path;
  (void)keep_after;
  return NULL;
}

int64_t guide_history_start(int64_t now) { return now; }

struct ui_guide *guide_store_with_history(const struct ui_guide *fresh,
  const struct ui_guide *previous, int64_t now, int *carried) {
  (void)fresh;
  (void)previous;
  (void)now;
  (void)carried;
  return NULL;
}

void guide_icons_update(const struct tvh_guide_channel *channels, int count) {
  (void)channels;
  (void)count;
}

int subscriptions_record_on(const cJSON *subscriptions, uint32_t frequency_hz) {
  (void)subscriptions;
  (void)frequency_hz;
  return 0;
}

int schedule_channel_records(const char *channel_uuid, int channels) {
  (void)channel_uuid;
  (void)channels;
  return 1;
}

int schedule_recording_channels(int channels) { return channels; }

void schedule_refresh(void) {}

void schedule_watch_event(uint32_t event_id) { (void)event_id; }

int settings_clock_24_hour(void) { return 0; }

int settings_finish_late(void) { return 10; }

int settings_start_early(void) { return 2; }

int settings_watch_channels(void) { return 0; }

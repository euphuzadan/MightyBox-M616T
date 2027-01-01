#include <pthread.h>

#ifdef __APPLE__
#define pthread_condattr_setclock(attributes, clock) ((void)(attributes))
#endif
#define DATA_FOLDER "build/tests/no-such-folder"
#include "schedule.c"
#include "ended_recordings.h"
#include "fake_tvheadend.h"

#define SHOWN 3

static const struct ui_recording shown[SHOWN] = {
  {.uuid = "cc01", .recording_now = 1, .stop_time = 1000},
  {.uuid = "dd01", .recording_now = 1, .stop_time = 5000},
  {.uuid = "ee01", .stop_time = 1000},
};

static void test_the_schedule_names_an_end(void);
static void test_a_look_soon_after_each_end(void);
static struct fake_entry *book(const char *uuid, enum fake_state state);

int main(void) {
  test_the_schedule_names_an_end();
  test_a_look_soon_after_each_end();
  return fake_finish("ended_recordings_test");
}

static void test_the_schedule_names_an_end(void) {
  static struct schedule_snapshot copy;
  fake_reset();
  struct fake_entry *cricket = book("cc01", FAKE_RECORDING);
  struct fake_entry *news = book("dd01", FAKE_RECORDING);
  book("ff01", FAKE_SCHEDULED);
  expect(refresh(), "the schedule is read");
  schedule_copy(&copy);
  expect(copy.recording_count == 1, "Scheduled holds no running recording");
  expect(!ended_recordings_shown(shown, SHOWN, schedule_records), "both still record");
  schedule_request(UI_SCHEDULE_STOP, "cc01");
  expect(!ended_recordings_shown(shown, SHOWN, schedule_records),
    "a stop that the recorder has not done yet is no end");
  cricket->state = FAKE_ENDED;
  refresh();
  expect(ended_recordings_shown(shown, SHOWN, schedule_records), "one ended");
  expect(!ended_recordings_shown(shown + 1, SHOWN - 1, schedule_records), "the other did not");
  news->state = FAKE_SCHEDULED;
  refresh();
  expect(ended_recordings_shown(shown + 1, 1, schedule_records), "booked is not recording");
  expect(!ended_recordings_shown(shown + 2, 1, schedule_records),
    "a finished recording is no reason");
}

static void test_a_look_soon_after_each_end(void) {
  const int64_t due = 1000 + ENDED_RECORDINGS_LOOK_SECONDS;
  expect(!ended_recordings_due(shown, SHOWN, 990, due - 1), "no look before the end");
  expect(ended_recordings_due(shown, SHOWN, due - 1, due), "one look just after the end");
  expect(!ended_recordings_due(shown, SHOWN, due, due + 1), "and no second look");
  expect(ended_recordings_due(shown, SHOWN, due - 1, due + 30), "a late look still counts");
  expect(!ended_recordings_due(shown + 2, 1, due - 1, due), "a finished recording needs no look");
}

static struct fake_entry *book(const char *uuid, enum fake_state state) {
  struct fake_entry *entry = fake_add(uuid, 7, state);
  entry->start = (long long)time(NULL) - 600;
  entry->stop = entry->start + 3600;
  return entry;
}

int tvh_stop_recording(const char *uuid) {
  (void)uuid;
  return 1;
}

int tvh_read_guide_channels(struct tvh_guide_channel *list, int limit) {
  (void)list;
  (void)limit;
  return 0;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

int stopped_episodes_note(const char *uuid) {
  (void)uuid;
  return 1;
}

int stopped_episodes_enforce(const cJSON *upcoming) {
  (void)upcoming;
  return 0;
}

int stopped_episodes_turn_off(const cJSON *entry) {
  (void)entry;
  return 0;
}

void stopped_episodes_remove_aborted(void) {}

int stopped_episodes_next_check(int longest_wait) {
  return longest_wait;
}

int recording_state_gone(const char *uuid) {
  (void)uuid;
  return 0;
}

int settings_follow_late_programmes(void) { return 1; }

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "box_control.h"
#include "cjson/cJSON.h"

static int failures;

static void test_sleep(void);
static void test_reminder(void);
static void test_reminders_json(void);
static void test_favourites(void);
static void test_favourites_json(void);
static void test_watch(void);
static void test_restart(void);
static void expect_restart(struct restart_facts facts, enum box_control_answer answer,
  const char *refusal);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_sleep();
  test_reminder();
  test_reminders_json();
  test_favourites();
  test_favourites_json();
  test_watch();
  test_restart();
  if (failures) {
    fprintf(stderr, "box_control_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("box_control_test: ok\n");
  return 0;
}

static void test_restart(void) {
  expect_restart((struct restart_facts){0, 0, 0}, BOX_CONTROL_OK, "");
  expect_restart((struct restart_facts){1, 1, 1}, BOX_CONTROL_RECORDING,
    "MightyBox can't restart during a recording");
  expect_restart((struct restart_facts){0, 1, 0}, BOX_CONTROL_RECORDING_SOON,
    "MightyBox can't restart just before a recording");
  expect_restart((struct restart_facts){0, 0, 1}, BOX_CONTROL_SCANNING,
    "MightyBox can't restart during a channel scan");
}

static void expect_restart(struct restart_facts facts, enum box_control_answer answer,
  const char *refusal) {
  const char *text = box_control_restart_refusal(answer);
  expect(box_control_restart(&facts) == answer, "restart", *refusal ? refusal : "it restarts");
  expect(!strcmp(text ? text : "", refusal), "restart words", refusal);
}

static void test_sleep(void) {
  const char *test = "sleep";
  int minutes = 0;
  expect(!box_control_read_sleep("{\"minutes\":90}", &minutes) && minutes == 90, test,
    "90 minutes is a TV choice");
  expect(box_control_read_sleep("{\"minutes\":45}", &minutes), test, "45 is not a TV choice");
  expect(box_control_read_sleep("{\"minutes\":150}", &minutes), test, "150 is too long");
  expect(box_control_read_sleep("{\"minutes\":0}", &minutes), test, "0 is not a timer");
  expect(box_control_read_sleep("{\"minutes\":\"30\"}", &minutes), test, "text is refused");
  expect(box_control_read_sleep(NULL, &minutes), test, "no body");
  const struct sleep_state state = {60, 42};
  char *json = box_control_sleep_json(&state);
  expect(!strcmp(json, "{\"minutes\":60,\"minutes_left\":42}"), test, "the state as JSON");
  free(json);
}

static void test_reminder(void) {
  const char *test = "reminder";
  struct ui_reminder reminder;
  const char *body = "{\"event_id\":77,\"start\":2000,\"stop\":3800,\"channel_number\":9,"
    "\"channel_uuid\":\"abc\",\"channel\":\"9HD\",\"title\":\"The News\"}";
  expect(!box_control_read_reminder(body, &reminder), test, "a full reminder");
  expect(reminder.event_id == 77 && reminder.start == 2000 && reminder.stop == 3800, test,
    "times and id");
  expect(reminder.channel_number == 9 && !strcmp(reminder.channel_uuid, "abc"), test, "channel");
  expect(!strcmp(reminder.title, "The News"), test, "title");
  expect(box_control_read_reminder("{\"event_id\":77,\"start\":2000,\"stop\":1000,"
    "\"channel_number\":9,\"channel_uuid\":\"\",\"channel\":\"\",\"title\":\"x\"}", &reminder),
    test, "a stop before the start");
  expect(box_control_read_reminder("{\"event_id\":77,\"start\":2000,\"stop\":3000,"
    "\"channel_number\":9,\"channel_uuid\":\"\",\"channel\":\"\",\"title\":\"\"}", &reminder),
    test, "no title");
}

static void test_reminders_json(void) {
  const char *test = "reminders json";
  struct ui_reminder list[1] = {{2000, 3800, 9, 77, "abc", "9HD", "The News"}};
  char *text = box_control_reminders_json(list, 1);
  cJSON *json = cJSON_Parse(text);
  free(text);
  const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "reminders"), 0);
  expect(cJSON_GetObjectItem(first, "event_id")->valueint == 77, test, "event id");
  expect(!strcmp(cJSON_GetObjectItem(first, "title")->valuestring, "The News"), test, "title");
  cJSON_Delete(json);
}

static void test_favourites(void) {
  const char *test = "favourites";
  struct favourite_pick picks[4];
  expect(box_control_read_favourites("{\"channels\":[9,2,7]}", picks, 4) == 3, test,
    "three channels");
  expect(picks[0].number == 9 && picks[1].number == 2 && picks[2].number == 7, test, "in the sent order");
  expect(box_control_read_favourites("{\"channels\":[]}", picks, 4) == 0, test,
    "an empty list clears the favourites");
  expect(box_control_read_favourites("{\"channels\":[9,9]}", picks, 4) < 0, test,
    "a repeated channel");
  expect(box_control_read_favourites("{\"channels\":[1,2,3,4,5]}", picks, 4) < 0, test,
    "too many channels");
  expect(box_control_read_favourites("{\"channels\":[\"stream-1\",9]}", picks, 4) == 2 &&
    !strcmp(picks[0].uuid, "stream-1") && picks[0].number == -1 && picks[1].number == 9 &&
    !picks[1].uuid[0], test, "channel ids and numbers in one list");
  expect(box_control_read_favourites("{\"channels\":[\"a\",\"a\"]}", picks, 4) < 0, test,
    "a repeated id");
  expect(box_control_read_favourites("{\"channels\":[\"\"]}", picks, 4) < 0, test, "an empty id");
  expect(box_control_read_favourites("{\"channels\":["
    "\"0123456789012345678901234567890123456789\"]}", picks, 4) < 0, test, "an id that is too long");
  expect(box_control_read_favourites("{\"channels\":9}", picks, 4) < 0, test, "not a list");
}

static void test_favourites_json(void) {
  const char *test = "favourites json";
  const struct favourite_channel list[1] = {{9, "9HD Sydney", "abc", 0}};
  char *json = box_control_favourites_json(list, 1);
  expect(!strcmp(json, "{\"channels\":[{\"number\":9,\"name\":\"9HD Sydney\",\"uuid\":\"abc\","
    "\"radio\":false}]}"),
    test, "the list as JSON");
  free(json);
}

static void test_watch(void) {
  const char *test = "watch";
  struct watch_request request;
  expect(!box_control_read_watch("{\"channel\":9}", &request), test, "a channel number");
  expect(request.kind == WATCH_CHANNEL && request.number == 9 && request.tv_wanted, test,
    "channel 9 with the TV");
  expect(!box_control_read_watch("{\"channel\":\"abc\",\"tv\":false}", &request), test,
    "a channel uuid");
  expect(request.number == -1 && !strcmp(request.uuid, "abc") && !request.tv_wanted, test,
    "uuid without the TV");
  expect(!box_control_read_watch("{\"recording\":\"def\"}", &request), test, "a recording");
  expect(request.kind == WATCH_RECORDING && !strcmp(request.uuid, "def"), test, "recording uuid");
  expect(box_control_read_watch("{\"channel\":9,\"recording\":\"def\"}", &request), test,
    "both at once");
  expect(box_control_read_watch("{}", &request), test, "neither");
  expect(box_control_read_watch("{\"channel\":9,\"tv\":1}", &request), test, "tv not a switch");
  expect(box_control_read_watch("{\"recording\":\"\"}", &request), test, "an empty uuid");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "box_control_test %s: %s\n", test, what);
}

#include <arpa/inet.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "recorded_length.h"
#include "stopped_episodes.h"
#include "tvh.h"

#define ENTRY(uuid, status) "{\"uuid\":\"" uuid "\",\"disp_title\":\"" uuid "\"," \
  "\"filename\":\"/recordings/" uuid ".ts\",\"sched_status\":\"" status "\",\"duration\":60," \
  "\"start_real\":900,\"create\":1000,\"removal\":2147483647}"
#define DAMAGED "{\"uuid\":\"f\",\"filename\":\"/recordings/f.ts\",\"sched_status\":" \
  "\"completed\",\"duration\":600,\"data_errors\":600}"
#define FINISHED "{\"entries\":[" ENTRY("a", "completed") "," ENTRY("b", "completed") "," \
  ENTRY("c", "completed") "," DAMAGED "]}"
#define UPCOMING "{\"entries\":[" ENTRY("d", "recording") "," ENTRY("e", "scheduled") "]}"

#define CHANNELS "{\"entries\":[" \
  "{\"uuid\":\"aa\",\"enabled\":true,\"number\":2,\"name\":\"ABC\",\"tags\":[\"t1\"]}," \
  "{\"uuid\":\"bb\",\"enabled\":true,\"number\":25,\"name\":\"Jazz\",\"tags\":[\"t2\"]}," \
  "{\"uuid\":\"cc\",\"enabled\":true,\"number\":99,\"name\":\"Data\",\"tags\":[]}]}"
#define TAGS "{\"entries\":[{\"uuid\":\"t1\",\"name\":\"TV channels\"}," \
  "{\"uuid\":\"t2\",\"name\":\"Radio channels\"}]}"
#define NO_TAGS "{\"entries\":[]}"

static int server;
static const char *volatile unanswered;
static const char *volatile tags = TAGS;
static int failures;

unsigned short test_port;

static void test_deleted_come_last(void);
static void test_half_an_answer(void);
static void test_channels_without_tags(void);
static const char *body_for(const char *request);
static void test_lookup(void);
static int start_server(void);
static void *serve(void *argument);
static int gone(const char *uuid);
static void expect(int ok, const char *what);

int main(void) {
  if (start_server()) return 1;
  test_deleted_come_last();
  test_half_an_answer();
  test_channels_without_tags();
  test_lookup();
  if (failures) return 1;
  printf("tvh_recordings_test: ok\n");
  return 0;
}

static void test_deleted_come_last(void) {
  static struct ui_recording list[8];
  expect(tvh_read_recordings(list, 8, gone) == 5, "every finished and running recording is read");
  expect(!strcmp(list[0].uuid, "d") && list[0].recording_now, "the running one comes first");
  expect(list[0].began_at == 1000 && !list[1].began_at,
    "a recording set part way through began when it was set");
  expect(!strcmp(list[1].uuid, "a") && !strcmp(list[2].uuid, "c"), "then the kept ones");
  expect(!strcmp(list[3].uuid, "f") && list[3].damaged, "a recording full of errors is damaged");
  expect(!list[0].damaged && !list[1].damaged, "the others are not");
  expect(!strcmp(list[4].uuid, "b"), "the deleted one comes last");
  expect(tvh_read_recordings(list, 4, gone) == 4 && !strcmp(list[3].uuid, "f"),
    "a full list drops the deleted one, never a kept one");
}

static void test_half_an_answer(void) {
  static struct ui_recording list[8];
  unanswered = "grid_upcoming";
  expect(tvh_read_recordings(list, 8, gone) == -1,
    "no answer about running recordings is not the same as none running");
  unanswered = "grid_finished";
  expect(tvh_read_recordings(list, 8, gone) == -1, "nor is one about finished recordings");
  unanswered = NULL;
}

static void test_channels_without_tags(void) {
  static struct ui_channel channels[8];
  static struct tvh_guide_channel guide[8];
  expect(tvh_read_channels(channels, 8) == 2 && !channels[0].radio && channels[1].radio,
    "the tags tell TV from radio");
  unanswered = "channeltag";
  expect(tvh_read_channels(channels, 8) == -1, "no answer about tags keeps the channel list");
  expect(tvh_read_guide_channels(guide, 8) == -1, "and the guide");
  unanswered = NULL;
  tags = NO_TAGS;
  expect(tvh_read_channels(channels, 8) == 3, "a recorder without tags lists every channel");
  tags = TAGS;
}

static void test_lookup(void) {
  struct tvh_finished found;
  expect(tvh_find_finished("b", &found) == TVH_FOUND, "a finished recording is found");
  expect(!strcmp(found.path, "/recordings/b.ts") && found.protected, "with its file and its lock");
  expect(tvh_find_finished("d", &found) == TVH_NOT_FOUND, "a running recording is not finished");
  expect(tvh_still_records("d"), "a running recording still records");
  expect(!tvh_still_records("e") && !tvh_still_records("a"),
    "a scheduled and a finished one do not");
#ifdef __linux__
  /* close alone can leave a concurrent accept waiting for one more client. */
  expect(shutdown(server, SHUT_RDWR) == 0, "the test listener stops accepting connections");
#endif
  close(server);
  usleep(100000);
  expect(tvh_still_records("a"), "no answer changes nothing");
  expect(tvh_find_finished("b", &found) == TVH_NO_ANSWER, "no recorder is not the same as no recording");
}

static int start_server(void) {
  server = socket(AF_INET, SOCK_STREAM, 0);
  const int yes = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(server, (struct sockaddr *)&address, sizeof address) || listen(server, 8)) return 1;
  socklen_t size = sizeof address;
  if (getsockname(server, (struct sockaddr *)&address, &size)) return 1;
  test_port = ntohs(address.sin_port);
  pthread_t thread;
  return pthread_create(&thread, NULL, serve, NULL);
}

static void *serve(void *argument) {
  (void)argument;
  for (;;) {
    const int client = accept(server, NULL, NULL);
    if (client < 0) return NULL;
    char request[1024] = "";
    const int asked = read(client, request, sizeof request - 1) > 0;
    if (asked && !(unanswered && strstr(request, unanswered))) {
      dprintf(client, "HTTP/1.0 200 OK\r\n\r\n%s", body_for(request));
    }
    close(client);
  }
}

static const char *body_for(const char *request) {
  if (strstr(request, "grid_upcoming")) return UPCOMING;
  if (strstr(request, "/channel/grid")) return CHANNELS;
  if (strstr(request, "channeltag")) return tags;
  return FINISHED;
}

static int gone(const char *uuid) {
  return !strcmp(uuid, "b");
}

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  fprintf(stderr, "tvh_recordings_test: %s\n", what);
}

int recorded_length_of_file(const char *path, int planned_seconds) {
  (void)path;
  return planned_seconds;
}

int stopped_episodes_note(const char *uuid) {
  (void)uuid;
  return 1;
}

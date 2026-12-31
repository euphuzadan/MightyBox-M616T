#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef __linux__
#include <sys/proc.h>
#include <sys/sysctl.h>
#endif
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include "ad_scan.h"
#include "ad_scan_rules.h"
#include "library.h"
#include "outside_stream.h"
#include "player.h"
#include "recording_pictures.h"
#include "recording_state.h"
#include "schedule.h"
#include "sensors.h"
#include "settings.h"
#include "tvh.h"

#define ROOT AD_SCAN_ROOT
#define NEWS "/recordings/News.ts"
#define GROWS "/recordings/Grows.ts"
#define OLD "/recordings/Old.ts"
#define SWITCH ROOT "/ad-scan.mode"
#define FILE_BYTES (3 * 1024 * 1024)

#define LISTED 8
#define NO_PROCESS -1

#define WAIT_FOR(condition) \
  for (int step = 0; step < 400 && !(condition); step++) usleep(25000)

static struct ui_recording list[LISTED];
static volatile int listed;
static volatile int standing_by;
static volatile int game_running;
static volatile int gone = -1;
static volatile unsigned generation = 1;
static int failures;

static void prepare(void);
static void add(int index, const char *path, int recording_now, int seconds_ago);
static void write_text(const char *path, const char *text, mode_t mode);
static void test_standby_only(void);
static void test_growing_file(void);
static void test_tune_pauses(void);
static void test_finish(void);
static void test_watched_first(void);
static void test_release(void);
static void test_setting_and_switch_stop(void);
static void test_turned_on_in_the_middle(void);
static void test_many_at_once(void);
static void test_deleted_while_it_records(void);
static void test_joined_after_a_power_cut(void);
static int followers(void);
static void start_again(void);
static int asked(const char *text);
static int scanner_pid(const char *path);
static int stopped(int pid);
static int alive(int pid);
static int process_state(int pid);
static int marks(const char *path);
static int exists(const char *path);
static int is_standing_by(void);
static int is_game_running(void);
static void expect(int condition, const char *what);

static volatile int enabled = 1;

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  prepare();
  const struct ad_scan_hooks hooks = {is_standing_by, is_game_running};
  expect(!ad_scan_start(&hooks), "it starts");
  test_standby_only();
  test_growing_file();
  test_tune_pauses();
  test_finish();
  test_watched_first();
  test_release();
  test_setting_and_switch_stop();
  test_turned_on_in_the_middle();
  test_many_at_once();
  test_deleted_while_it_records();
  test_joined_after_a_power_cut();
  if (failures) return 1;
  printf("ad_scan_test: ok\n");
  return 0;
}

static void prepare(void) {
  mkdir(ROOT, 0755);
  mkdir(ROOT "/recordings", 0755);
  const char *const old_files[] = {SWITCH, ROOT "/asked", ROOT "/ad-scan.state",
    ROOT "/recordings/News.edl", ROOT "/recordings/Grows.edl", ROOT "/recordings/Old.edl",
    ROOT "/quick", ROOT "/slow", ROOT "/finishing"};
  for (size_t i = 0; i < sizeof old_files / sizeof old_files[0]; i++) unlink(old_files[i]);
  write_text(ROOT "/scanner",
    "#!/bin/sh\n"
    "echo \"$$ $*\" >> " ROOT "/asked\n"
    "for at in 100 130 160 190; do echo \"SILENCE $at.0 $at.4\"; done\n"
    "if [ -f " ROOT "/quick ]; then echo 'END 500'; exit 0; fi\n"
    "while read -r order; do\n"
    "  [ \"$order\" = FINISH ] && { : > " ROOT "/finishing;"
    " while [ -f " ROOT "/slow ]; do sleep 0.1; done;"
    " echo 'SILENCE 220.0 220.4'; echo 'END 500'; exit 0; }\n"
    "done\n", 0755);
  write_text(SWITCH, "standby\n", 0644);
  add(0, NEWS, 0, 1000);
  add(1, GROWS, 1, 600);
  add(2, OLD, 0, 9000);
}

static void add(int index, const char *path, int recording_now, int seconds_ago) {
  char host[256];
  snprintf(host, sizeof host, "%s%s", ROOT, path);
  const int file = open(host, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (file < 0 || ftruncate(file, FILE_BYTES)) exit(1);
  close(file);
  const time_t at = time(NULL) - (recording_now ? 0 : seconds_ago);
  utime(host, &(struct utimbuf){at, at});
  list[index] = (struct ui_recording){.recording_now = recording_now,
    .start_time = time(NULL) - seconds_ago, .stop_time = recording_now ? time(NULL) + 600 : at};
  snprintf(list[index].path, sizeof list[index].path, "%s", path);
  snprintf(list[index].title, sizeof list[index].title, "%s", path);
  snprintf(list[index].uuid, sizeof list[index].uuid, "%d", index);
}

static void write_text(const char *path, const char *text, mode_t mode) {
  const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (file < 0 || write(file, text, strlen(text)) != (ssize_t)strlen(text)) exit(1);
  close(file);
}

static void test_standby_only(void) {
  listed = 1;
  sleep(2);
  expect(!asked("whole"), "the standby mode does not run while the box is on");
  standing_by = 1;
  WAIT_FOR(asked("News.ts whole"));
  expect(asked("News.ts whole"), "the standby mode runs in standby");
  standing_by = 0;
  const int pid = scanner_pid("News.ts whole");
  WAIT_FOR(stopped(pid));
  expect(stopped(pid), "and pauses when the box wakes");
  listed = 2;
  sleep(2);
  expect(!asked("follow"), "the standby mode follows no recording");
}

static void test_growing_file(void) {
  write_text(SWITCH, "on 2048\n", 0644);
  const unsigned before = ad_scan_marks_generation();
  WAIT_FOR(asked("Grows.ts follow") && marks(GROWS) == 1);
  expect(asked("Grows.ts follow"), "it follows a recording while the box is on");
  expect(marks(GROWS) == 1, "marks come while the file still grows");
  expect(ad_scan_marks_generation() != before, "and the player can see that they are new");
  expect(!exists(ROOT "/recordings/Grows.edl"), "a growing file has no saved marks");
  const int pid = scanner_pid("News.ts whole");
  WAIT_FOR(!stopped(pid));
  expect(alive(pid) && !stopped(pid), "a finished file goes on beside a recording");
}

static void test_tune_pauses(void) {
  const int finished = scanner_pid("News.ts whole");
  const int follower = scanner_pid("Grows.ts follow");
  ad_scan_note_tune();
  usleep(600000);
  expect(stopped(finished) && stopped(follower), "a tune pauses both within 0.6 s");
  usleep((AD_SCAN_TUNE_HOLD_MS + 1500) * 1000);
  expect(!stopped(finished) && !stopped(follower), "and both go on later");
  game_running = 1;
  usleep(600000);
  expect(stopped(finished) && stopped(follower), "a game pauses both within 0.6 s");
  game_running = 0;
  WAIT_FOR(!stopped(finished) && !stopped(follower));
  expect(!stopped(finished) && !stopped(follower), "and both go on after the game");
}

static void test_finish(void) {
  list[1].recording_now = 0;
  list[1].stop_time = time(NULL);
  WAIT_FOR(exists(ROOT "/recordings/Grows.edl"));
  expect(exists(ROOT "/recordings/Grows.edl"), "the marks are saved after the end");
  struct ad_break breaks[4];
  const int count = ad_scan_read_breaks(GROWS, breaks, 4);
  expect(count == 1 && breaks[0].end > 220, "with the last part of the recording");
  expect(!asked("Grows.ts whole"), "and the file is not read a second time");
}

static void test_watched_first(void) {
  const int before = scanner_pid("News.ts whole");
  listed = 3;
  generation++;
  ad_scan_watch(&list[2]);
  WAIT_FOR(asked("Old.ts whole"));
  expect(asked("Old.ts whole") && !alive(before), "the recording that plays goes first");
  WAIT_FOR(marks(OLD) == 1);
  expect(marks(OLD) == 1, "its marks come before its scan ends");
}

static void test_release(void) {
  const int pid = scanner_pid("Old.ts whole");
  gone = 2;
  ad_scan_release(OLD);
  expect(!alive(pid), "a delete ends the scan of that file first");
  ad_scan_leave();
}

static void test_setting_and_switch_stop(void) {
  gone = -1;
  add(1, GROWS, 1, 600);
  unlink(ROOT "/recordings/Grows.edl");
  unlink(ROOT "/asked");
  generation++;
  WAIT_FOR(asked("follow"));
  const int follower = scanner_pid("Grows.ts follow");
  expect(alive(follower), "a new recording is followed");
  write_text(SWITCH, "standby\n", 0644);
  WAIT_FOR(!alive(follower));
  expect(!alive(follower), "the standby mode ends the follower");
  unlink(SWITCH);
  unlink(ROOT "/asked");
  WAIT_FOR(asked("follow"));
  const int second = scanner_pid("Grows.ts follow");
  expect(alive(second), "without the switch file it follows");
  enabled = 0;
  WAIT_FOR(!alive(second));
  expect(!alive(second), "the setting ends everything");
}

static void test_turned_on_in_the_middle(void) {
  start_again();
  sleep(2);
  expect(!asked("follow"), "nothing runs with the setting off");
  enabled = 1;
  WAIT_FOR(marks(GROWS) == 1);
  expect(asked("Grows.ts follow") && marks(GROWS) == 1,
    "turned on in the middle, it reads the recording from its start");
}

static void test_many_at_once(void) {
  static const char *const paths[] = {"/recordings/A.ts", "/recordings/B.ts", "/recordings/C.ts",
    "/recordings/D.ts"};
  for (int i = 0; i < 4; i++) add(3 + i, paths[i], 1, 600);
  listed = 7;
  generation++;
  WAIT_FOR(followers() == 4);
  sleep(2);
  expect(followers() == 4, "four recordings are followed at once, and a fifth waits");
  list[1].recording_now = 0;
  WAIT_FOR(exists(ROOT "/recordings/Grows.edl") && asked("D.ts follow"));
  expect(exists(ROOT "/recordings/Grows.edl"), "one that ends beside others gets its marks");
  WAIT_FOR(marks("/recordings/D.ts") == 1);
  expect(asked("D.ts follow") && marks("/recordings/D.ts") == 1, "and the fifth takes its place");
}

static void test_deleted_while_it_records(void) {
  const int pid = scanner_pid("A.ts follow");
  gone = 3;
  WAIT_FOR(!alive(pid));
  expect(!alive(pid) && !exists(ROOT "/recordings/A.edl"), "a deleted one ends with no marks");
  listed = 6;
  generation++;
  const int lost = scanner_pid("D.ts follow");
  WAIT_FOR(!alive(lost));
  expect(!alive(lost) && !exists(ROOT "/recordings/D.edl"), "one that left the list ends too");
}

static void test_joined_after_a_power_cut(void) {
  gone = -1;
  start_again();
  enabled = 1;
  WAIT_FOR(asked("Grows.ts follow"));
  const int pid = scanner_pid("Grows.ts follow");
  WAIT_FOR(marks(GROWS) == 1);
  write_text(ROOT "/slow", "", 0644);
  list[1].recording_now = 0;
  WAIT_FOR(exists(ROOT "/finishing"));
  truncate(ROOT GROWS, FILE_BYTES * 2);
  unlink(ROOT "/slow");
  WAIT_FOR(!alive(pid));
  sleep(2);
  expect(!alive(pid) && !exists(ROOT "/recordings/Grows.edl"),
    "marks of one part are not saved for the joined recording");
}

static int followers(void) {
  static const char *const words[] = {"Grows.ts follow", "A.ts follow", "B.ts follow",
    "C.ts follow", "D.ts follow"};
  int count = 0;
  for (int i = 0; i < 5; i++) count += alive(scanner_pid(words[i]));
  return count;
}

static void start_again(void) {
  enabled = 0;
  sleep(2);
  unlink(ROOT "/asked");
  unlink(ROOT "/finishing");
  unlink(ROOT "/recordings/Grows.edl");
  add(1, GROWS, 1, 600);
  listed = 2;
  generation++;
}

static int asked(const char *text) {
  return scanner_pid(text) != 0;
}

static int scanner_pid(const char *path) {
  char line[1024];
  int found = 0;
  FILE *file = fopen(ROOT "/asked", "r");
  if (!file) return 0;
  while (fgets(line, sizeof line, file)) {
    if (strstr(line, path)) found = atoi(line);
  }
  fclose(file);
  return found;
}

static int stopped(int pid) {
#ifdef __linux__
  return process_state(pid) == 'T';
#else
  return process_state(pid) == SSTOP;
#endif
}

static int alive(int pid) {
  return pid && process_state(pid) != NO_PROCESS;
}

static int process_state(int pid) {
#ifdef __linux__
  char path[64], line[256], state;
  snprintf(path, sizeof path, "/proc/%d/status", pid);
  FILE *status = fopen(path, "r");
  if (!status) return NO_PROCESS;
  int result = NO_PROCESS;
  while (fgets(line, sizeof line, status)) {
    if (sscanf(line, "State: %c", &state) == 1) {
      result = state;
      break;
    }
  }
  fclose(status);
  return result;
#else
  struct kinfo_proc facts;
  size_t size = sizeof facts;
  int question[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
  if (sysctl(question, 4, &facts, &size, NULL, 0) || !size) return NO_PROCESS;
  return facts.kp_proc.p_stat;
#endif
}

static int marks(const char *path) {
  struct ad_break breaks[4];
  return ad_scan_read_breaks(path, breaks, 4);
}

static int exists(const char *path) {
  return access(path, F_OK) == 0;
}

static int is_standing_by(void) {
  return standing_by;
}

static int is_game_running(void) {
  return game_running;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "ad_scan_test: %s\n", what);
}

void library_copy(struct library_snapshot *snapshot) {
  memcpy(snapshot->recordings, list, sizeof list);
  snapshot->recording_count = listed;
  snapshot->generation = generation;
}

void schedule_copy(struct schedule_snapshot *snapshot) {
  snapshot->recording_count = 0;
}

cJSON *tvh_get_json(const char *path) {
  (void)path;
  return cJSON_Parse("{\"entries\":[]}");
}

const char *tvh_string(const cJSON *object, const char *key) {
  (void)object;
  (void)key;
  return "";
}

int settings_ad_break_detection(void) {
  return enabled;
}

int sensors_box_celsius_now(void) {
  return 75;
}

int outside_stream_active(void) {
  return 0;
}

int recording_state_gone(const char *uuid) {
  return gone >= 0 && atoi(uuid) == gone;
}

int recording_pictures_making_for_watched(void) {
  return 0;
}

void player_read(struct player_view *view) {
  memset(view, 0, sizeof *view);
}

uint32_t player_video_pts(void) {
  return 0;
}

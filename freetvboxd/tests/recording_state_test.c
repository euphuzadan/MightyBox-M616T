#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "ad_scan.h"
#include "deleted_api.h"
#include "open_files.h"
#include "recording_pictures.h"
#include "recording_state.h"
#include "saved_clock.h"
#include "tvh.h"

#define A "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define B "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
#define C "cccccccccccccccccccccccccccccccc"
#define E "ffffffffffffffffffffffffffffffff"
#define D "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee"

enum state_file {PROGRESS, DELETED, HIDDEN, PINS, FILE_COUNT};

#define WAIT_FOR(condition) \
  for (int step = 0; step < 600 && !(condition); step++) usleep(50000)

static struct ui_recording grid[3];
static struct ui_recording deleted[3];
static int deleted_count;
static volatile int removals;
static char removed[8][UI_TEXT];
static double removed_at[8];
static volatile int file_open;
static char pictures_forgotten[256];
static int failures;
static int keep_deleted = 1;
static char paths[FILE_COUNT][64];

static void test_unready_api(void);
static void test_routes(void);
static void test_move_through_the_api(void);
static void test_filter(void);
static void test_restore(void);
static void test_pins_and_last_watched(void);
static void test_paced_purge(void);
static void test_refused_auto_delete(void);
static void test_old_episodes(void);
static void test_keep_deleted_off(void);
static int look(void);
static void name_files(void);
static void write_cut_off_purge(void);
static int file_has(enum state_file name, const char *text);
static int run(const char *method, const char *path);
static double seconds(void);
static void expect(int ok, const char *what);

int main(void) {
  test_unready_api();
  test_routes();
  name_files();
  write_cut_off_purge();
  const struct recording_state_files files = {paths[PROGRESS], paths[DELETED], paths[HIDDEN],
    paths[PINS]};
  recording_state_start(&files);
  WAIT_FOR(removals == 1);
  expect(removals == 1 && !strcmp(removed[0], C), "a purge cut off by a restart runs again");
  sleep(2);
  test_move_through_the_api();
  test_filter();
  test_restore();
  test_pins_and_last_watched();
  test_paced_purge();
  test_refused_auto_delete();
  test_old_episodes();
  test_keep_deleted_off();
  for (int i = 0; i < FILE_COUNT; i++) unlink(paths[i]);
  if (failures) return 1;
  printf("recording_state_test: ok\n");
  return 0;
}

static void test_unready_api(void) {
  expect(run("GET", "/recordings/deleted ") == 503, "no list before the state is loaded");
}

static void test_routes(void) {
  char uuid[DELETED_API_UUID];
  expect(deleted_api_action_of("GET", "/recordings/deleted HTTP", uuid) == DELETED_API_LIST,
    "the list");
  expect(deleted_api_action_of("POST", "/recordings/deleted/" A " ", uuid) == DELETED_API_MOVE &&
    !strcmp(uuid, A), "a move");
  expect(deleted_api_action_of("POST", "/recordings/deleted/" A "/restore ", uuid) ==
    DELETED_API_RESTORE, "a restore");
  expect(deleted_api_action_of("DELETE", "/recordings/deleted/" A " ", uuid) ==
    DELETED_API_DELETE_NOW, "a final delete");
  expect(deleted_api_action_of("DELETE", "/recordings/deleted ", uuid) == DELETED_API_NONE &&
    deleted_api_action_of("DELETE", "/recordings/deleted/abc ", uuid) == DELETED_API_NONE &&
    deleted_api_action_of("POST", "/recordings/deleted/" A "/x ", uuid) == DELETED_API_NONE,
    "anything else is unknown");
}

static void test_move_through_the_api(void) {
  expect(run("POST", "/recordings/deleted/" A " ") == 200, "the API moves a recording");
  expect(run("POST", "/recordings/deleted/" A " ") == 404, "but not twice");
  expect(run("POST", "/recordings/deleted/dddddddddddddddddddddddddddddddd ") == 404,
    "and not one the recorder does not list as finished");
  WAIT_FOR(file_has(DELETED, A) && file_has(HIDDEN, "/recordings/" A ".ts"));
  expect(file_has(DELETED, A) && file_has(HIDDEN, "/recordings/" A ".ts"),
    "both files name it at once");
  expect(removals == 1, "no file is removed");
}

static void test_filter(void) {
  expect(look() == 1 && !strcmp(grid[0].uuid, B), "a deleted recording leaves the list");
  expect(deleted_count == 1 && !strcmp(deleted[0].uuid, A), "and shows in Deleted");
  expect(deleted[0].deleted_at > 0, "with its date");
  expect(recording_state_gone(A) && !recording_state_gone(B), "every other reader can ask");
}

static void test_restore(void) {
  expect(run("POST", "/recordings/deleted/" A "/restore ") == 200, "the API restores");
  expect(look() == 2 && deleted_count == 0, "the recording is back in the list");
  WAIT_FOR(!file_has(DELETED, A) && !file_has(HIDDEN, A));
  expect(!file_has(DELETED, A) && !file_has(HIDDEN, A), "both files forget it");
}

static void test_pins_and_last_watched(void) {
  recording_state_pin(A, 1);
  recording_state_pin_series("Hard Quiz", 1);
  recording_state_note(B, 0, 60000, 0);
  look();
  expect(grid[0].pinned && !grid[1].pinned, "a pin marks its recording");
  expect(!grid[0].series_pinned && !grid[1].series_pinned, "a series pin marks its series only");
  expect(!grid[0].played_at && grid[1].played_at > 0, "playing dates a recording at once");
  WAIT_FOR(file_has(PINS, "series:hard quiz") && file_has(PROGRESS, B));
  expect(file_has(PINS, "recording:" A) && file_has(PINS, "series:hard quiz"), "pins are saved");
  expect(file_has(PROGRESS, B), "the last play is saved, even from the start");
}

static void test_paced_purge(void) {
  expect(run("DELETE", "/recordings/deleted/" A " ") == 404, "only a deleted recording is purged");
  pictures_forgotten[0] = 0;
  recording_state_move_to_deleted(A, "/recordings/" A ".ts");
  recording_state_move_to_deleted(B, "/recordings/" B ".ts");
  expect(!pictures_forgotten[0], "the small pictures stay while a recording is in Deleted");
  const int before = removals;
  recording_state_delete_now(A, "");
  recording_state_delete_now(B, "");
  expect(look() == 0 && deleted_count == 0, "both leave every list at once");
  expect(recording_state_deleting(), "the purge is under way");
  WAIT_FOR(removals == before + 2 && !recording_state_deleting());
  expect(removals == before + 2, "both go");
  expect(removed_at[before + 1] - removed_at[before] >= 0.9, "with the gap between them");
  expect(!strcmp(removed[before], A), "in the order asked");
  expect(!recording_state_deleting(), "nothing left to purge");
  expect(!strcmp(pictures_forgotten, "/recordings/" B ".ts"), "the small pictures go too");
  WAIT_FOR(!file_has(PINS, A));
  expect(!file_has(PINS, A), "a purged recording leaves no pin");
  WAIT_FOR(!file_has(PROGRESS, B));
  expect(!file_has(PROGRESS, B), "and no place, so that places of kept recordings have room");
}

static void test_refused_auto_delete(void) {
  sleep(1);
  const unsigned refusals = recording_state_refusals();
  const int before = removals;
  file_open = 1;
  recording_state_auto_delete(C, "/recordings/" C ".ts");
  WAIT_FOR(recording_state_refusals() != refusals);
  expect(removals == before, "an open file is not removed by Make room");
  expect(recording_state_refusals() == refusals + 1, "the refusal is counted");
}

static void test_old_episodes(void) {
  file_open = 0;
  const int before = removals;
  expect(recording_state_drop_old_episode(E, "/recordings/" E ".ts", 1),
    "the series limit takes an old episode");
  expect(recording_state_kept_in_deleted(E), "to Deleted while Keep is on");
  sleep(2);
  expect(removals == before, "and removes no file");
  expect(recording_state_restore(E), "so that it can come back");
  expect(recording_state_drop_old_episode(E, "/recordings/" E ".ts", 0),
    "with Keep off the series limit deletes");
  WAIT_FOR(removals == before + 1);
  expect(removals == before + 1 && !strcmp(removed[before], E), "and the file goes");
}

static void test_keep_deleted_off(void) {
  file_open = 0;
  keep_deleted = 0;
  const int before = removals;
  expect(run("POST", "/recordings/deleted/" D " ") == 200, "with Keep off, the API deletes");
  expect(!recording_state_kept_in_deleted(D), "and Deleted does not hold it");
  WAIT_FOR(removals == before + 1);
  expect(removals == before + 1 && !strcmp(removed[before], D), "the recorder removes the file");
  keep_deleted = 1;
}

static int look(void) {
  memset(grid, 0, sizeof grid);
  snprintf(grid[0].uuid, sizeof grid[0].uuid, A);
  snprintf(grid[1].uuid, sizeof grid[1].uuid, B);
  return recording_state_apply(grid, 2, deleted, &deleted_count);
}

static void name_files(void) {
  static const char *const names[FILE_COUNT] = {"progress", "deleted", "hidden", "pins"};
  for (int i = 0; i < FILE_COUNT; i++) {
    snprintf(paths[i], sizeof paths[i], "build/tests/state-%d-%s.txt", (int)getpid(), names[i]);
  }
}

static void write_cut_off_purge(void) {
  unlink(paths[PROGRESS]);
  unlink(paths[PINS]);
  FILE *file = fopen(paths[DELETED], "w");
  fprintf(file, "%s\t1765270000\t1\tpurge\t/recordings/%s.ts\n", C, C);
  fclose(file);
}

static int file_has(enum state_file name, const char *text) {
  char body[2048] = "";
  FILE *file = fopen(paths[name], "r");
  if (!file) return 0;
  body[fread(body, 1, sizeof body - 1, file)] = 0;
  fclose(file);
  return strstr(body, text) != NULL;
}

static int run(const char *method, const char *path) {
  char uuid[DELETED_API_UUID];
  char *json = NULL;
  const enum deleted_api_action action = deleted_api_action_of(method, path, uuid);
  const int status = deleted_api_run(action, uuid, keep_deleted, &json);
  free(json);
  return status;
}

static double seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  fprintf(stderr, "recording_state_test: %s\n", what);
}

enum tvh_finding tvh_find_finished(const char *uuid, struct tvh_finished *out) {
  const int known = !strcmp(uuid, A) || !strcmp(uuid, B) || !strcmp(uuid, C) || !strcmp(uuid, D) ||
    !strcmp(uuid, E);
  if (!known) return TVH_NOT_FOUND;
  snprintf(out->path, sizeof out->path, "/recordings/%s.ts", uuid);
  out->protected = 0;
  return TVH_FOUND;
}

int tvh_remove_recording(const char *uuid) {
  snprintf(removed[removals], UI_TEXT, "%s", uuid);
  removed_at[removals] = seconds();
  removals++;
  return 0;
}

int tvh_stop_recording(const char *uuid) {
  (void)uuid;
  return 0;
}

int tvh_set_recording_protected(const char *uuid, int protected) {
  (void)uuid;
  (void)protected;
  return 0;
}

int saved_clock_synced(void) {
  return 1;
}

void ad_scan_forget(const char *recording_path) {
  (void)recording_path;
}

void ad_scan_release(const char *recording_path) {
  (void)recording_path;
}

void recording_pictures_release(const char *recording_path) {
  (void)recording_path;
}

void recording_pictures_forget(const char *recording_path) {
  snprintf(pictures_forgotten, sizeof pictures_forgotten, "%s", recording_path);
}

int open_files_any(const char *proc_root, const char *path) {
  (void)proc_root;
  (void)path;
  return file_open;
}

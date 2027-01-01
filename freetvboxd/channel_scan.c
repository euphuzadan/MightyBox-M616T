#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "channel_scan.h"
#include "channel_scan_channels.h"
#include "channel_scan_compare.h"
#include "channel_scan_fresh.h"
#include "channel_scan_known.h"
#include "channel_scan_move.h"
#include "channel_scan_numbers.h"
#include "channel_scan_offered.h"
#include "channel_scan_readings.h"
#include "channel_scan_report.h"
#include "channel_scan_signal.h"
#include "channel_scan_weak.h"
#include "cjson/cJSON.h"
#include "freetvboxd.h"
#include "monotonic.h"
#include "parental.h"
#include "signal_check.h"
#include "signal_table.h"
#include "tvh.h"
#include "tvh_node.h"

#ifndef CHANNEL_SCAN_FOLDER
#define CHANNEL_SCAN_FOLDER "/tmp/sda1/freetvbox"
#endif
#define TIMEZONE_FILE CHANNEL_SCAN_FOLDER "/alpine/etc/timezone"
#define RUNNING_FILE CHANNEL_SCAN_FOLDER "/channel-scan.running"
#define KNOWN_FILE CHANNEL_SCAN_FOLDER "/channel-scan.known"
#define OFFERED_FILE CHANNEL_SCAN_FOLDER "/channel-scan.offered"
#define MOVE_FILE CHANNEL_SCAN_FOLDER "/channel-scan.move"
#define WEAK_FILE CHANNEL_SCAN_FOLDER "/weak-channels.txt"
#define REPORT_FILE CHANNEL_SCAN_FOLDER "/channel-scan-last.json"
#define LIST_TRIES 3
#ifndef CHANNEL_SCAN_RETIRE_WAIT_SECONDS
#define CHANNEL_SCAN_RETIRE_WAIT_SECONDS 75
#endif
#define RECOVER_WAIT_SECONDS 600
#define RECHECK_EVERY 5
#define POLL_SECONDS 5
#define SCAN_LIMIT_SECONDS CHANNEL_SCAN_SCAN_SECONDS
#define MAP_LIMIT_SECONDS CHANNEL_SCAN_MAP_SECONDS
#define MAP_START_GRACE_SECONDS 15
#define NETWORK_NAME "Freetvbox"
#define NETWORK_STREAMS 4
#define NETWORK_WAIT_SECONDS 20
#define SCAN_IDLE 0
#define SCAN_WAITS 1
#define SCAN_FAILED 2
#define MUX_STOP_SECONDS 1
#define IN_USE_WAIT_SECONDS 5
#define BOOKING_LIMIT 256
#define SERVICE_LIMIT 64
#define RADIO_SERVICE 2
#define RADIO_SERVICE_ADVANCED 10

struct group_job {
  uint32_t frequency_hz;
  int add_anyway;
};

static pthread_mutex_t view_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ui_channel_scan_status view;
static int running;
static int stop_asked;
static int settle_later;
static int adding_cut;
static int64_t scan_began;
static int looks_twice;
static int frequencies_locked;
static uint32_t faint_hz[CHANNEL_SCAN_PLAN_LIMIT];
static int faint_count;
static struct group_job group_job;
static int64_t offered_at;
static int memory_ignored;

static void *scan_thread(void *argument);
static void run_scan(void);
static int stop_due(void);
static int begin_adding(void);
static int comparison_ends(void);
static int pause_unless_stopped(int seconds);
static void undo_scan(void);
static void cancel_waiting_scans(const char *network);
static int list_muxes(const char *network, struct channel_scan_mux *muxes);
static void show_stopped(void);
static enum ui_channel_scan_refusal current_refusal(int window_seconds);
static void finish_done(int before, int added_count);
static int no_signal_anywhere(const struct channel_scan_mux *muxes, int count);
static void note_no_signal(void);
static int refused_for(enum ui_channel_scan_stage stage, int frequencies_left);
static int tidy_leftovers(const char *network, struct channel_scan_mux *muxes);
static int finish_cut_move(const struct channel_scan_mux *muxes, int count);
static void note_running(int scanning);
static void *recover_thread(void *argument);
static int settle_leftovers(void);
static void end_cut_adding(int settled);
static int read_bookings(struct channel_scan_booking *out, int limit);
static int find_or_create_network(char *uuid, size_t size);
static int another_network_has_box_muxes(void);
static int create_network(void);
static int find_network(char *uuid, size_t size);
static int read_muxes(const char *network, struct channel_scan_mux *out, int limit);
static void read_zone(char *out, size_t size);
static int read_plan(struct channel_scan_tuning *plan);
static enum ui_channel_scan_refusal start_group_job(uint32_t frequency_hz, int add_anyway);
static void *group_thread(void *argument);
static enum ui_weak_outcome run_group_job(const struct ui_weak_group *group, int *added);
static void note_no_services(const struct ui_weak_group *group);
static enum ui_weak_outcome refused_group_outcome(void);
static enum ui_weak_outcome check_group_signal(uint32_t frequency_hz);
static enum ui_weak_outcome add_group(const char *network, uint32_t frequency_hz, int *added);
static int already_added(const char *network, uint32_t frequency_hz);
static int scan_group(const char *network, uint32_t frequency_hz, struct channel_scan_mux *out);
static int find_mux(const struct channel_scan_mux *muxes, int count, uint32_t frequency_hz);
static void finish_group_job(const struct ui_channel_scan_status *before,
  const struct ui_weak_group *group, enum ui_weak_outcome outcome, int added);
static const char *outcome_name(enum ui_weak_outcome outcome);
static void add_weak_json(cJSON *json, const struct ui_channel_scan_status *status);
static int check_frequencies(const char *network, const struct channel_scan_mux *muxes,
  int mux_count);
static int channels_break_up(const struct channel_scan_mux *muxes, int count);
static struct channel_scan_reading read_new_frequency(const struct channel_scan_tuning *tuning);
static enum channel_scan_finding find_near(struct channel_scan_tuning *tuning, int *offsets_left);
static enum channel_scan_finding find_beside(struct channel_scan_tuning *tuning);
static enum channel_scan_finding note_reading(const struct channel_scan_tuning *tuning,
  const struct channel_scan_reading *reading);
static int bandwidth_of(uint32_t frequency_hz);
static int add_mux(const char *network, const struct channel_scan_tuning *tuning);
static int scan_every_frequency(const char *network, struct channel_scan_mux *muxes);
static int rescan_failed_new_muxes(const char *network, const struct channel_scan_mux *muxes,
  int count);
static void wait_for_numbers(const char *network, const struct channel_scan_mux *muxes, int count);
static int count_unsure(const struct channel_scan_mux *muxes, int count, int scan_again);
static int has_unsure_service(const cJSON *grid, const struct channel_scan_mux *muxes, int count,
  int at);
static void rescan_mux(const char *uuid);
static int set_mux_field(const char *uuid, const char *name, int value);
static int wait_for_scan(const char *network, uint32_t only_hz, int limit_seconds);
static int count_pending(const cJSON *grid, const char *network, uint32_t only_hz, int *total);
static int read_by_another(const cJSON *mux);
static void mark_added(struct channel_scan_mux *muxes, int count);
static void compare_copies(struct channel_scan_mux *muxes, int count);
static int recording_soon(void);
static void show_comparison(int done, int total);
static void note_judged(const struct channel_scan_mux *mux);
static int move_to_better_copies(const char *network, struct channel_scan_mux *muxes, int count);
static int move_channels(struct channel_scan_mux *from, const struct channel_scan_mux *to);
static int count_channels_again(const char *network, struct channel_scan_mux *muxes, int count);
static int left_in_use(struct channel_scan_mux *mux);
static void name_channels_that_break_up(const struct channel_scan_mux *muxes, int count);
static void retire_old_copies(const char *network, const struct channel_scan_mux *muxes, int count);
static void retire(const struct channel_scan_mux *now, int count, const char *uuid);
static void save_report(void);
static void remove_duplicates(struct channel_scan_mux *muxes, int count);
static int delete_mux(const struct channel_scan_mux *mux);
static void mark_weak(struct channel_scan_mux *muxes, int count);
static int is_faint(uint32_t frequency_hz);
static int count_faint_added(const struct channel_scan_mux *muxes, int count);
static void set_weak_aside(const struct channel_scan_mux *muxes, int count);
static void name_weak_group(const struct channel_scan_mux *mux);
static int read_service_names(const char *mux_uuid, uint32_t frequency_hz,
  struct signal_channel *out, int limit);
static int add_new_services(const struct channel_scan_mux *muxes, int count);
static int map_new_services(const struct channel_scan_mux *muxes, int count);
static int unmapped_service(const cJSON *grid, const cJSON *service,
  const struct channel_scan_mux *muxes, int count);
static int left_out_before(const cJSON *service, const struct channel_scan_mux *mux);
static int is_leftover(const cJSON *grid, const cJSON *service, const struct channel_scan_mux *mux);
static int load_memory(const struct channel_scan_mux *muxes, int count);
static void save_memory(const struct channel_scan_mux *muxes, int count);
static int read_homes(const struct channel_scan_mux *muxes, int count);
static struct channel_scan_reading read_twice(uint32_t frequency_hz);
static int moved_house(const struct channel_scan_mux *muxes, int count);
static int confirm_arrival(const struct channel_scan_mux *muxes, int count);
static void repair_joined(const struct channel_scan_mux *muxes, int count);
static int number_channels(const struct channel_scan_mux *muxes, int count, int house_moved);
static void clear_changes(struct ui_channel_scan_status *status);
static void add_changes(struct ui_channel_scan_status *status,
  const struct ui_channel_scan_status *more);
static int waits_for_number(const cJSON *grid, const cJSON *service,
  const struct channel_scan_mux *mux);
static int tidy_channels(void);
static int has_new_channels(const struct channel_scan_mux *muxes, int count, uint32_t frequency_hz);
static void note_offered(const struct channel_scan_mux *muxes, int count);
static enum channel_scan_pairing on_another_copy(const cJSON *grid, const cJSON *service,
  const struct channel_scan_mux *muxes, int count, int at);
static int mux_of(const cJSON *service, const struct channel_scan_mux *muxes, int count);
static int has_channel(const cJSON *service);
static int wait_for_mapper(void);
static int count_channels(void);
static void set_stage(enum ui_channel_scan_stage stage);
static void fail(const char *problem);
static void finish(void);
static const char *stage_name(enum ui_channel_scan_stage stage);
static const char *refusal_name(enum ui_channel_scan_refusal answer);

enum ui_channel_scan_refusal channel_scan_start(void) {
  pthread_mutex_lock(&view_lock);
  if (running) {
    pthread_mutex_unlock(&view_lock);
    return UI_CHANNEL_SCAN_ALREADY_RUNNING;
  }
  running = 1;
  stop_asked = 0;
  const struct ui_weak_result last_result = view.weak_result;
  memset(&view, 0, sizeof view);
  view.weak_result = last_result;
  view.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  pthread_mutex_unlock(&view_lock);
  pthread_t thread;
  if (pthread_create(&thread, NULL, scan_thread, NULL)) {
    fail("The scan could not start");
    finish();
    return UI_CHANNEL_SCAN_ALLOWED;
  }
  pthread_detach(thread);
  return UI_CHANNEL_SCAN_ALLOWED;
}

int channel_scan_stop(void) {
  pthread_mutex_lock(&view_lock);
  const int reads_signals = view.stage == UI_CHANNEL_SCAN_CHECKING_FREQUENCIES ||
    view.stage == UI_CHANNEL_SCAN_SCANNING;
  const int stops = running && reads_signals && !view.weak_checking_hz;
  if (stops) {
    stop_asked = view.stopping = 1;
    channel_scan_cut_readings(1);
  }
  pthread_mutex_unlock(&view_lock);
  return stops;
}

enum ui_channel_scan_refusal channel_scan_check_again(uint32_t frequency_hz) {
  return start_group_job(frequency_hz, 0);
}

enum ui_channel_scan_refusal channel_scan_add_anyway(uint32_t frequency_hz) {
  return start_group_job(frequency_hz, 1);
}

void channel_scan_recover(void) {
  weak_groups_load(WEAK_FILE);
  if (access(RUNNING_FILE, F_OK)) return;
  pthread_mutex_lock(&view_lock);
  const int busy = running;
  running = 1;
  if (!busy) {
    clear_changes(&view);
    view.stage = UI_CHANNEL_SCAN_ADDING_CHANNELS;
  }
  pthread_mutex_unlock(&view_lock);
  if (busy) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, recover_thread, NULL)) {
    finish();
    return;
  }
  pthread_detach(thread);
}

int channel_scan_running(void) {
  pthread_mutex_lock(&view_lock);
  const enum ui_channel_scan_stage stage = view.stage;
  pthread_mutex_unlock(&view_lock);
  return stage == UI_CHANNEL_SCAN_CHECKING_FREQUENCIES || stage == UI_CHANNEL_SCAN_SCANNING ||
    stage == UI_CHANNEL_SCAN_ADDING_CHANNELS;
}

void channel_scan_copy(struct ui_channel_scan_status *out) {
  pthread_mutex_lock(&view_lock);
  *out = view;
  pthread_mutex_unlock(&view_lock);
  out->weak_count = weak_groups_copy(out->weak, UI_WEAK_GROUPS);
}

char *channel_scan_describe_json(void) {
  struct ui_channel_scan_status copy;
  channel_scan_copy(&copy);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "stage", stage_name(copy.stage));
  cJSON_AddStringToObject(json, "refusal", refusal_name(copy.refusal));
  cJSON_AddNumberToObject(json, "frequencies_checked", copy.frequencies_checked);
  cJSON_AddNumberToObject(json, "frequencies_total", copy.frequencies_total);
  cJSON_AddNumberToObject(json, "frequencies_found", copy.frequencies_found);
  cJSON_AddNumberToObject(json, "muxes_scanned", copy.muxes_scanned);
  cJSON_AddNumberToObject(json, "muxes_total", copy.muxes_total);
  cJSON_AddNumberToObject(json, "channels_before", copy.channels_before);
  cJSON_AddNumberToObject(json, "channels_after", copy.channels_after);
  cJSON_AddNumberToObject(json, "channels_moved", copy.channels_moved);
  cJSON_AddNumberToObject(json, "weak_added", copy.faint_added);
  cJSON_AddNumberToObject(json, "channels_separated", copy.channels_separated);
  cJSON_AddNumberToObject(json, "channels_replaced", copy.channels_replaced);
  cJSON_AddNumberToObject(json, "channels_renumbered", copy.channels_renumbered);
  cJSON_AddNumberToObject(json, "first_new_number", copy.first_new_number);
  cJSON_AddNumberToObject(json, "listed_renumbered", copy.listed_renumbered);
  cJSON_AddNumberToObject(json, "numbers_shared", copy.numbers_shared);
  cJSON_AddNumberToObject(json, "channels_in_use", copy.channels_in_use);
  cJSON_AddBoolToObject(json, "not_compared", copy.not_compared);
  cJSON_AddBoolToObject(json, "no_signal", copy.no_signal);
  cJSON_AddBoolToObject(json, "stopping", copy.stopping);
  cJSON_AddBoolToObject(json, "stopped", copy.stopped);
  cJSON_AddStringToObject(json, "still_break_up", copy.still_break_up);
  cJSON_AddStringToObject(json, "problem", copy.problem);
  add_weak_json(json, &copy);
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

static void add_weak_json(cJSON *json, const struct ui_channel_scan_status *status) {
  cJSON *weak = cJSON_AddArrayToObject(json, "weak");
  for (int i = 0; i < status->weak_count; i++) {
    const struct ui_weak_group *group = &status->weak[i];
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "frequency", group->frequency_hz);
    cJSON_AddStringToObject(item, "names", group->names);
    cJSON_AddNumberToObject(item, "channels", group->channels);
    cJSON_AddNumberToObject(item, "strength", group->strength_percent);
    cJSON_AddNumberToObject(item, "errors", group->errors);
    cJSON_AddNumberToObject(item, "checked_at", (double)group->checked_at);
    cJSON_AddItemToArray(weak, item);
  }
  cJSON_AddNumberToObject(json, "weak_checking", status->weak_checking_hz);
  cJSON *result = cJSON_AddObjectToObject(json, "weak_result");
  cJSON_AddNumberToObject(result, "number", status->weak_result.number);
  cJSON_AddStringToObject(result, "outcome", outcome_name(status->weak_result.outcome));
  cJSON_AddStringToObject(result, "name", status->weak_result.name);
  cJSON_AddNumberToObject(result, "channels_added", status->weak_result.channels_added);
}

static void *scan_thread(void *argument) {
  (void)argument;
  settle_later = adding_cut = 0;
  scan_began = (int64_t)time(NULL);
  channel_scan_report_begin();
  run_scan();
  if (stop_due()) undo_scan();
  save_report();
  const int leftovers = access(RUNNING_FILE, F_OK) == 0 && !settle_later;
  const int settled = leftovers && settle_leftovers();
  if (adding_cut) end_cut_adding(settled);
  scan_began = 0;
  finish();
  return NULL;
}

static void end_cut_adding(int settled) {
  pthread_mutex_lock(&view_lock);
  const int before = view.channels_before;
  pthread_mutex_unlock(&view_lock);
  if (settled) finish_done(before, 0);
  else fail("Adding channels did not finish");
  save_report();
}

static int stop_due(void) {
  pthread_mutex_lock(&view_lock);
  const int due = stop_asked;
  pthread_mutex_unlock(&view_lock);
  return due;
}

static int begin_adding(void) {
  pthread_mutex_lock(&view_lock);
  const int stopped = stop_asked;
  if (!stopped) view.stage = UI_CHANNEL_SCAN_ADDING_CHANNELS;
  pthread_mutex_unlock(&view_lock);
  return !stopped;
}

static int pause_unless_stopped(int seconds) {
  for (int waited = 0; waited < seconds; waited++) {
    if (stop_due()) return 1;
    sleep(1);
  }
  return stop_due();
}

static void undo_scan(void) {
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  char network[40];
  const int unknown = find_network(network, sizeof network);
  if (!unknown) cancel_waiting_scans(network);
  const int count = unknown ? 0 : list_muxes(network, muxes);
  note_running(0);
  int left = 0;
  for (int i = 0; i < count; i++) {
    if (muxes[i].added_now && !muxes[i].channels) left += delete_mux(&muxes[i]) != 0;
  }
  show_stopped();
  printf("FREETVBOXD CHANNEL SCAN STOPPED MUXES=%d LEFT=%d\n", count, left);
}

static void cancel_waiting_scans(const char *network) {
  cJSON *grid = tvh_get_json("/api/mpegts/mux/grid?limit=500");
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(tvh_string(mux, "network_uuid"), network)) continue;
    if ((int)tvh_number(mux, "scan_state") == SCAN_IDLE) continue;
    set_mux_field(tvh_string(mux, "uuid"), "scan_state", SCAN_IDLE);
  }
  cJSON_Delete(grid);
}

static int list_muxes(const char *network, struct channel_scan_mux *muxes) {
  int count = -1;
  for (int tries = 0; count < 0 && tries < LIST_TRIES; tries++) {
    if (tries) sleep(1);
    count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  }
  return count;
}

static void show_stopped(void) {
  pthread_mutex_lock(&view_lock);
  const struct ui_weak_result last_result = view.weak_result;
  memset(&view, 0, sizeof view);
  view.weak_result = last_result;
  view.stopped = 1;
  channel_scan_cut_readings(0);
  snprintf(view.problem, sizeof view.problem, "The scan was stopped");
  stop_asked = 0;
  pthread_mutex_unlock(&view_lock);
}

static void run_scan(void) {
  if (refused_for(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, CHANNEL_SCAN_PLAN_LIMIT)) return;
  char network[40];
  if (find_or_create_network(network, sizeof network)) {
    fail("TVHeadend has no Freetvbox network");
    return;
  }
  note_running(1);
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  int mux_count = tidy_leftovers(network, muxes);
  if (mux_count < 0) {
    fail("TVHeadend did not list the frequencies");
    return;
  }
  const int before = count_channels();
  pthread_mutex_lock(&view_lock);
  view.channels_before = before;
  pthread_mutex_unlock(&view_lock);
  channel_scan_readings_clear();
  if (load_memory(muxes, mux_count)) {
    fail("TVHeadend did not list the channels");
    return;
  }
  looks_twice = channels_break_up(muxes, mux_count);
  const int added_count = check_frequencies(network, muxes, mux_count);
  if (added_count < 0 || refused_for(UI_CHANNEL_SCAN_SCANNING, 0)) return;
  if (stop_due()) return;
  if (!mux_count && !frequencies_locked) {
    note_no_signal();
    note_running(0);
    finish_done(before, 0);
    return;
  }
  set_stage(UI_CHANNEL_SCAN_SCANNING);
  mux_count = scan_every_frequency(network, muxes);
  if (mux_count < 0 || stop_due()) return;
  if (!frequencies_locked && no_signal_anywhere(muxes, mux_count)) note_no_signal();
  wait_for_numbers(network, muxes, mux_count);
  compare_copies(muxes, mux_count);
  if (read_homes(muxes, mux_count)) return;
  if (refused_for(UI_CHANNEL_SCAN_ADDING_CHANNELS, 0) || !begin_adding()) return;
  if (move_to_better_copies(network, muxes, mux_count)) {
    settle_later = 1;
    fail("Moving channels did not finish");
    return;
  }
  channel_scan_report_muxes(muxes, mux_count);
  remove_duplicates(muxes, mux_count);
  set_weak_aside(muxes, mux_count);
  const int house_moved = moved_house(muxes, mux_count);
  const int followed = house_moved ? channel_scan_follow_transmitter(muxes, mux_count,
    MOVE_FILE) : 0;
  if (followed < 0 && access(MOVE_FILE, F_OK)) settle_later = 1;
  if (!house_moved) repair_joined(muxes, mux_count);
  pthread_mutex_lock(&view_lock);
  view.channels_moved += followed > 0 ? followed : 0;
  pthread_mutex_unlock(&view_lock);
  if (followed < 0 || add_new_services(muxes, mux_count) ||
    number_channels(muxes, mux_count, house_moved)) {
    adding_cut = 1;
    return;
  }
  save_memory(muxes, mux_count);
  const int faint_added = count_faint_added(muxes, mux_count);
  pthread_mutex_lock(&view_lock);
  view.faint_added = faint_added;
  pthread_mutex_unlock(&view_lock);
  if (!settle_later) note_offered(muxes, mux_count);
  retire_old_copies(network, muxes, mux_count);
  if (!settle_later) note_running(0);
  name_channels_that_break_up(muxes, mux_count);
  finish_done(before, added_count);
}

static int no_signal_anywhere(const struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    if (muxes[i].scanned_ok || freetvboxd_frequency_streams(muxes[i].frequency_hz)) return 0;
  }
  return 1;
}

static void note_no_signal(void) {
  pthread_mutex_lock(&view_lock);
  view.no_signal = 1;
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN NO_SIGNAL\n");
}

static void finish_done(int before, int added_count) {
  const int after = count_channels();
  pthread_mutex_lock(&view_lock);
  view.channels_after = after;
  view.stage = UI_CHANNEL_SCAN_DONE;
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN DONE BEFORE=%d AFTER=%d NEW_FREQUENCIES=%d\n", before, after,
    added_count);
}

static int refused_for(enum ui_channel_scan_stage stage, int frequencies_left) {
  const int window = channel_scan_worst_case_seconds(stage, frequencies_left);
  const enum ui_channel_scan_refusal answer = current_refusal(window);
  if (answer == UI_CHANNEL_SCAN_ALLOWED) return 0;
  pthread_mutex_lock(&view_lock);
  view.refusal = answer;
  pthread_mutex_unlock(&view_lock);
  fail(answer == UI_CHANNEL_SCAN_RECORDING_NOW
    ? "A recording is in progress"
    : "A recording starts before the scan could finish");
  return 1;
}

static int tidy_leftovers(const char *network, struct channel_scan_mux *muxes) {
  int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  if (count > 0 && !access(MOVE_FILE, F_OK)) {
    if (finish_cut_move(muxes, count)) return -1;
    count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  }
  if (count <= 0) return count;
  remove_duplicates(muxes, count);
  set_weak_aside(muxes, count);
  return read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
}

static int finish_cut_move(const struct channel_scan_mux *muxes, int count) {
  if (!channel_scan_offered_load(OFFERED_FILE)) return 0;
  return channel_scan_finish_move(muxes, count, MOVE_FILE);
}

static void note_running(int scanning) {
  if (scanning && access(RUNNING_FILE, F_OK)) remove(MOVE_FILE);
  if (scanning) channel_scan_fresh_open(RUNNING_FILE);
  else channel_scan_fresh_close(RUNNING_FILE);
}

static enum ui_channel_scan_refusal start_group_job(uint32_t frequency_hz, int add_anyway) {
  pthread_mutex_lock(&view_lock);
  const int busy = running;
  const int known = weak_groups_find(frequency_hz, NULL);
  if (!busy && known) {
    running = 1;
    group_job = (struct group_job){frequency_hz, add_anyway};
    view.weak_checking_hz = frequency_hz;
  }
  pthread_mutex_unlock(&view_lock);
  if (busy) return UI_CHANNEL_SCAN_ALREADY_RUNNING;
  if (!known) return UI_CHANNEL_SCAN_NOT_WEAK;
  pthread_t thread;
  if (!pthread_create(&thread, NULL, group_thread, NULL)) {
    pthread_detach(thread);
    return UI_CHANNEL_SCAN_ALLOWED;
  }
  pthread_mutex_lock(&view_lock);
  view.weak_checking_hz = 0;
  pthread_mutex_unlock(&view_lock);
  finish();
  return UI_CHANNEL_SCAN_ALREADY_RUNNING;
}

static void *group_thread(void *argument) {
  (void)argument;
  pthread_mutex_lock(&view_lock);
  const struct ui_channel_scan_status before = view;
  view.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  view.frequencies_checked = 0;
  view.frequencies_total = 1;
  clear_changes(&view);
  pthread_mutex_unlock(&view_lock);
  struct ui_weak_group group = {0};
  weak_groups_find(group_job.frequency_hz, &group);
  int added = 0;
  const enum ui_weak_outcome outcome = run_group_job(&group, &added);
  if (access(RUNNING_FILE, F_OK) == 0) settle_leftovers();
  finish_group_job(&before, &group, outcome, added);
  finish();
  return NULL;
}

static enum ui_weak_outcome run_group_job(const struct ui_weak_group *group, int *added) {
  const enum ui_weak_outcome refused = refused_group_outcome();
  if (refused != UI_WEAK_NOTHING) return refused;
  char network[40];
  if (find_network(network, sizeof network)) return UI_WEAK_FAILED;
  if (already_added(network, group->frequency_hz)) return UI_WEAK_STRONG_NOW;
  enum ui_weak_outcome signal = UI_WEAK_ADDED_ANYWAY;
  if (!group_job.add_anyway) {
    signal = check_group_signal(group->frequency_hz);
    if (signal != UI_WEAK_STRONG_NOW && signal != UI_WEAK_CLEAN_NOW) return signal;
  }
  enum ui_weak_outcome outcome = add_group(network, group->frequency_hz, added);
  if (outcome == UI_WEAK_STRONG_NOW && signal == UI_WEAK_CLEAN_NOW) outcome = signal;
  if (outcome == UI_WEAK_STILL_WEAK) note_no_services(group);
  return outcome;
}

static void note_no_services(const struct ui_weak_group *group) {
  const struct channel_scan_reading reading = {
    .strength_percent = group->strength_percent, .errors = group->errors,
  };
  weak_groups_note(group->frequency_hz, &reading, 1, (int64_t)time(NULL));
}

static enum ui_weak_outcome refused_group_outcome(void) {
  const enum ui_channel_scan_refusal answer = current_refusal(CHANNEL_SCAN_GROUP_SECONDS);
  if (answer == UI_CHANNEL_SCAN_RECORDING_NOW) return UI_WEAK_RECORDING_NOW;
  return answer == UI_CHANNEL_SCAN_RECORDING_SOON ? UI_WEAK_RECORDING_SOON : UI_WEAK_NOTHING;
}

static enum ui_weak_outcome check_group_signal(uint32_t frequency_hz) {
  const struct channel_scan_tuning tuning = {frequency_hz, bandwidth_of(frequency_hz)};
  const struct channel_scan_reading reading = channel_scan_read_signal(&tuning);
  if (!reading.tuner_found) return UI_WEAK_TUNERS_BUSY;
  if (channel_scan_faint(&reading)) return UI_WEAK_CLEAN_NOW;
  if (reading.locked && !channel_scan_weak(&reading)) return UI_WEAK_STRONG_NOW;
  weak_groups_note(frequency_hz, &reading, 1, (int64_t)time(NULL));
  return UI_WEAK_STILL_WEAK;
}

static int bandwidth_of(uint32_t frequency_hz) {
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  const int count = read_plan(plan);
  for (int i = 0; i < count; i++) {
    if (channel_scan_near(plan[i].frequency_hz, frequency_hz)) return plan[i].bandwidth_mhz;
  }
  return plan[0].bandwidth_mhz;
}

static enum ui_weak_outcome add_group(const char *network, uint32_t frequency_hz, int *added) {
  const int before = count_channels();
  const int cut_scan_waits = access(RUNNING_FILE, F_OK) == 0;
  note_running(1);
  set_stage(UI_CHANNEL_SCAN_SCANNING);
  const struct channel_scan_tuning tuning = {frequency_hz, bandwidth_of(frequency_hz)};
  if (add_mux(network, &tuning)) return UI_WEAK_FAILED;
  struct channel_scan_mux mux;
  if (scan_group(network, frequency_hz, &mux)) return UI_WEAK_FAILED;
  if (!mux.scanned_ok || !mux.services) {
    if (!delete_mux(&mux) && !cut_scan_waits) note_running(0);
    return UI_WEAK_STILL_WEAK;
  }
  set_stage(UI_CHANNEL_SCAN_ADDING_CHANNELS);
  if (refused_group_outcome() == UI_WEAK_RECORDING_NOW) return UI_WEAK_RECORDING_NOW;
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  const int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  const int at = find_mux(muxes, count, frequency_hz);
  if (at < 0) return UI_WEAK_FAILED;
  for (int i = 0; i < count; i++) muxes[i].left_alone = i != at;
  muxes[at].weak = 0;
  channel_scan_readings_clear();
  if (load_memory(muxes, count) || add_new_services(muxes, count) ||
    number_channels(muxes, count, 0)) return UI_WEAK_FAILED;
  save_memory(muxes, count);
  if (channel_scan_rival(muxes, count, at) >= 0) delete_mux(&muxes[at]);
  if (!settle_later) note_offered(&mux, 1);
  weak_groups_remove(frequency_hz);
  if (!cut_scan_waits) note_running(0);
  const int after = count_channels();
  *added = before >= 0 && after > before ? after - before : 0;
  return group_job.add_anyway ? UI_WEAK_ADDED_ANYWAY : UI_WEAK_STRONG_NOW;
}

static int already_added(const char *network, uint32_t frequency_hz) {
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  const int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  return count > 0 && !weak_groups_find(frequency_hz, NULL);
}

static int scan_group(const char *network, uint32_t frequency_hz, struct channel_scan_mux *out) {
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  for (int attempt = 0; attempt < 2; attempt++) {
    if (wait_for_scan(network, frequency_hz, CHANNEL_SCAN_GROUP_SECONDS / 2)) return 1;
    const int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
    const int at = find_mux(muxes, count, frequency_hz);
    if (at < 0) return 1;
    *out = muxes[at];
    if (out->scanned_ok) return 0;
    if (!attempt) rescan_mux(out->uuid);
  }
  return 0;
}

static int find_mux(const struct channel_scan_mux *muxes, int count, uint32_t frequency_hz) {
  for (int i = 0; i < count; i++) if (muxes[i].frequency_hz == frequency_hz) return i;
  return -1;
}

static void finish_group_job(const struct ui_channel_scan_status *before,
  const struct ui_weak_group *group, enum ui_weak_outcome outcome, int added) {
  pthread_mutex_lock(&view_lock);
  const struct ui_channel_scan_status changes = view;
  view = *before;
  if (view.stage == UI_CHANNEL_SCAN_DONE) {
    view.channels_after += added;
    view.numbers_shared = 0;
    add_changes(&view, &changes);
  }
  view.weak_checking_hz = 0;
  view.weak_result.number++;
  view.weak_result.outcome = outcome;
  view.weak_result.channels_added = added;
  snprintf(view.weak_result.name, sizeof view.weak_result.name, "%s", group->name);
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN WEAK FREQUENCY=%u OUTCOME=%s ADDED=%d\n", group->frequency_hz,
    outcome_name(outcome), added);
}

static void *recover_thread(void *argument) {
  (void)argument;
  int waited = 0;
  while (!tvh_answering() && waited < RECOVER_WAIT_SECONDS) {
    sleep(POLL_SECONDS);
    waited += POLL_SECONDS;
  }
  settle_leftovers();
  set_stage(UI_CHANNEL_SCAN_IDLE);
  finish();
  return NULL;
}

static int settle_leftovers(void) {
  if (current_refusal(0) != UI_CHANNEL_SCAN_ALLOWED) return 0;
  settle_later = 0;
  note_running(1);
  char network[40];
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  const int count = find_network(network, sizeof network) ? -1 : tidy_leftovers(network, muxes);
  channel_scan_readings_clear();
  const int failed = count < 0 || load_memory(muxes, count) || add_new_services(muxes, count) ||
    number_channels(muxes, count, 0);
  printf("FREETVBOXD CHANNEL SCAN SETTLED MUXES=%d RC=%d\n", count, failed);
  if (!failed) save_memory(muxes, count);
  if (failed || settle_later) return !failed;
  note_offered(muxes, count);
  note_running(0);
  return 1;
}

static enum ui_channel_scan_refusal current_refusal(int window_seconds) {
  static struct channel_scan_booking bookings[BOOKING_LIMIT];
  const int count = read_bookings(bookings, BOOKING_LIMIT);
  if (count < 0) return UI_CHANNEL_SCAN_RECORDING_SOON;
  return channel_scan_refusal(bookings, count, (int64_t)time(NULL), window_seconds);
}

static int read_bookings(struct channel_scan_booking *out, int limit) {
  cJSON *grid = tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  if (!grid) return -1;
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    const double real_start = tvh_number(entry, "start_real");
    const double real_stop = tvh_number(entry, "stop_real");
    struct channel_scan_booking *booking = &out[count++];
    booking->start = (int64_t)(real_start > 0 ? real_start : tvh_number(entry, "start"));
    booking->stop = (int64_t)(real_stop > 0 ? real_stop : tvh_number(entry, "stop"));
    booking->recording_now = !strncmp(tvh_string(entry, "sched_status"), "recording", 9);
  }
  cJSON_Delete(grid);
  return count;
}

static int find_or_create_network(char *uuid, size_t size) {
  if (!find_network(uuid, size)) return 0;
  if (another_network_has_box_muxes() || create_network()) return 1;
  return find_network(uuid, size);
}

static int another_network_has_box_muxes(void) {
  cJSON *grid = tvh_get_json("/api/mpegts/mux/grid?limit=500");
  if (!grid) return 1;
  int found = 0;
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(grid, "entries")) {
    found |= channel_scan_mux_frequency(tvh_string(mux, "iptv_url")) != 0;
  }
  cJSON_Delete(grid);
  return found;
}

static int create_network(void) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddStringToObject(conf, "networkname", NETWORK_NAME);
  cJSON_AddStringToObject(conf, "pnetworkname", NETWORK_NAME);
  cJSON_AddNumberToObject(conf, "max_streams", NETWORK_STREAMS);
  cJSON_AddNumberToObject(conf, "max_bandwidth", 0);
  cJSON_AddNumberToObject(conf, "max_timeout", NETWORK_WAIT_SECONDS);
  cJSON_AddNumberToObject(conf, "scan_create", 1);
  cJSON_AddNumberToObject(conf, "service_sid", 0);
  cJSON_AddNumberToObject(conf, "bouquet", 0);
  const int failed = tvh_post_node("/api/mpegts/network/create", "class=iptv_network&conf", conf);
  cJSON_Delete(conf);
  printf("FREETVBOXD CHANNEL SCAN NETWORK_CREATED RC=%d\n", failed);
  return failed;
}

static int find_network(char *uuid, size_t size) {
  cJSON *grid = tvh_get_json("/api/mpegts/network/grid?limit=100");
  if (!grid) return 1;
  int missing = 1;
  const cJSON *network;
  cJSON_ArrayForEach(network, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(tvh_string(network, "networkname"), NETWORK_NAME)) continue;
    snprintf(uuid, size, "%s", tvh_string(network, "uuid"));
    missing = 0;
    break;
  }
  cJSON_Delete(grid);
  return missing;
}

static int read_muxes(const char *network, struct channel_scan_mux *out, int limit) {
  cJSON *grid = tvh_get_json("/api/mpegts/mux/grid?limit=500");
  if (!grid) return -1;
  int count = 0;
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (strcmp(tvh_string(mux, "network_uuid"), network)) continue;
    struct channel_scan_mux *entry = &out[count++];
    memset(entry, 0, sizeof *entry);
    snprintf(entry->uuid, sizeof entry->uuid, "%s", tvh_string(mux, "uuid"));
    entry->frequency_hz = channel_scan_mux_frequency(tvh_string(mux, "iptv_url"));
    entry->scanned_ok = (int)tvh_number(mux, "scan_result") == 1;
    entry->scan_failed = (int)tvh_number(mux, "scan_result") == SCAN_FAILED;
    entry->scanned_at = (int64_t)tvh_number(mux, "scan_last");
    entry->services = (int)tvh_number(mux, "num_svc");
    entry->onid = (int)tvh_number(mux, "onid");
    entry->tsid = (int)tvh_number(mux, "tsid");
    entry->channels = (int)tvh_number(mux, "num_chn");
  }
  cJSON_Delete(grid);
  mark_weak(out, count);
  mark_added(out, count);
  return count;
}

static void read_zone(char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(TIMEZONE_FILE, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  out[strcspn(out, "\r\n")] = 0;
}

static int check_frequencies(const char *network, const struct channel_scan_mux *muxes,
  int mux_count) {
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  struct channel_scan_tuning unknown[CHANNEL_SCAN_PLAN_LIMIT];
  const int plan_count = read_plan(plan);
  const int unknown_count = channel_scan_unknown(plan, plan_count, muxes, mux_count, unknown);
  pthread_mutex_lock(&view_lock);
  view.frequencies_total = unknown_count;
  pthread_mutex_unlock(&view_lock);
  int found = 0;
  int offsets_left = CHANNEL_SCAN_OFFSET_LIMIT;
  frequencies_locked = 0;
  faint_count = 0;
  for (int i = 0; i < unknown_count; i++) {
    if (stop_due()) return -1;
    const int recheck = i > 0 && i % RECHECK_EVERY == 0;
    if (recheck && refused_for(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, unknown_count - i)) return -1;
    const enum channel_scan_finding finding = find_near(&unknown[i], &offsets_left);
    if (stop_due()) return -1;
    if (finding == CHANNEL_SCAN_UNCHECKED) {
      if (!refused_for(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, unknown_count - i)) {
        fail("All tuners stayed busy");
      }
      return -1;
    }
    const int locked = finding == CHANNEL_SCAN_SIGNAL;
    frequencies_locked += locked;
    if (locked && !add_mux(network, &unknown[i])) found++;
    printf("FREETVBOXD CHANNEL SCAN FREQUENCY=%u LOCKED=%d\n", unknown[i].frequency_hz, locked);
    pthread_mutex_lock(&view_lock);
    view.frequencies_checked = i + 1;
    view.frequencies_found = found;
    pthread_mutex_unlock(&view_lock);
  }
  return found;
}

static int read_plan(struct channel_scan_tuning *plan) {
  char zone[64];
  read_zone(zone, sizeof zone);
  return channel_scan_plan(zone, plan, CHANNEL_SCAN_PLAN_LIMIT);
}

static int channels_break_up(const struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    const int breaks_up = ui_signal_breaks_up(signal_check_errors_last_hour(muxes[i].frequency_hz),
      signal_check_bursts_last_hour(muxes[i].frequency_hz));
    if (muxes[i].channels && (breaks_up || !muxes[i].scanned_ok)) return 1;
  }
  return 0;
}

static struct channel_scan_reading read_new_frequency(const struct channel_scan_tuning *tuning) {
  const struct channel_scan_reading first = channel_scan_read_signal(tuning);
  if (!looks_twice || !first.tuner_found || first.locked) return first;
  const struct channel_scan_reading second = channel_scan_read_signal(tuning);
  return second.tuner_found ? second : first;
}

static enum channel_scan_finding find_near(struct channel_scan_tuning *tuning, int *offsets_left) {
  const struct channel_scan_reading reading = read_new_frequency(tuning);
  const enum channel_scan_finding finding = note_reading(tuning, &reading);
  if (finding != CHANNEL_SCAN_NO_SIGNAL) return finding;
  if (!channel_scan_worth_offsets(&reading) || !*offsets_left) return finding;
  (*offsets_left)--;
  return find_beside(tuning);
}

static enum channel_scan_finding find_beside(struct channel_scan_tuning *tuning) {
  struct channel_scan_tuning beside[CHANNEL_SCAN_OFFSETS];
  channel_scan_offsets(tuning, beside);
  struct channel_scan_reading reading = channel_scan_read_signal(&beside[0]);
  int chosen = 0;
  if (reading.tuner_found && (!reading.locked || channel_scan_weak(&reading))) {
    const struct channel_scan_reading other = channel_scan_read_signal(&beside[1]);
    chosen = !other.tuner_found || channel_scan_takes_over(&reading, &other);
    if (chosen) reading = other;
  }
  const enum channel_scan_finding finding = note_reading(&beside[chosen], &reading);
  if (finding == CHANNEL_SCAN_SIGNAL) *tuning = beside[chosen];
  return finding;
}

static enum channel_scan_finding note_reading(const struct channel_scan_tuning *tuning,
  const struct channel_scan_reading *reading) {
  const enum channel_scan_finding finding = channel_scan_finding(reading);
  if (finding == CHANNEL_SCAN_UNCHECKED) return finding;
  const uint32_t frequency = tuning->frequency_hz;
  channel_scan_report_reading(frequency, reading);
  channel_scan_readings_note(frequency, reading);
  if (!channel_scan_weak(reading)) weak_groups_remove(frequency);
  else weak_groups_note(frequency, reading, 0, (int64_t)time(NULL));
  if (channel_scan_faint(reading) && faint_count < CHANNEL_SCAN_PLAN_LIMIT) {
    faint_hz[faint_count++] = frequency;
  }
  if (reading->locked) {
    printf("FREETVBOXD CHANNEL SCAN SIGNAL FREQUENCY=%u STRENGTH=%d ERRORS=%d WEAK=%d\n",
      frequency, reading->strength_percent, reading->errors, channel_scan_weak(reading));
  }
  return finding;
}

static int add_mux(const char *network, const struct channel_scan_tuning *tuning) {
  const uint32_t frequency_hz = tuning->frequency_hz;
  channel_scan_fresh_add(RUNNING_FILE, frequency_hz);
  cJSON *conf = cJSON_CreateObject();
  char url[96];
  char name[32];
  channel_scan_mux_url(tuning, url, sizeof url);
  snprintf(name, sizeof name, "%.3f MHz", frequency_hz / 1e6);
  cJSON_AddStringToObject(conf, "iptv_url", url);
  cJSON_AddStringToObject(conf, "iptv_muxname", name);
  cJSON_AddNumberToObject(conf, "enabled", 1);
  cJSON_AddNumberToObject(conf, "scan_state", 1);
  char field[80];
  snprintf(field, sizeof field, "uuid=%s&conf", network);
  const int failed = tvh_post_node("/api/mpegts/network/mux_create", field, conf);
  cJSON_Delete(conf);
  return failed;
}

static int scan_every_frequency(const char *network, struct channel_scan_mux *muxes) {
  char form[64];
  snprintf(form, sizeof form, "uuid=%s", network);
  const int started = !tvh_post_form("/api/mpegts/network/scan", form);
  int count = started && !wait_for_scan(network, 0, SCAN_LIMIT_SECONDS)
    ? read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT)
    : -1;
  if (count >= 0 && rescan_failed_new_muxes(network, muxes, count)) {
    count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  }
  if (count < 0) fail("The scan did not finish");
  return count;
}

static int rescan_failed_new_muxes(const char *network, const struct channel_scan_mux *muxes,
  int count) {
  int retried = 0;
  for (int i = 0; i < count; i++) {
    if (!muxes[i].added_now || muxes[i].scanned_ok) continue;
    rescan_mux(muxes[i].uuid);
    retried++;
  }
  return retried && !wait_for_scan(network, 0, SCAN_LIMIT_SECONDS);
}

static void wait_for_numbers(const char *network, const struct channel_scan_mux *muxes,
  int count) {
  int unsure = count_unsure(muxes, count, 1);
  if (!unsure) return;
  for (int waited = 0; unsure && waited < CHANNEL_SCAN_NUMBER_SECONDS; waited += POLL_SECONDS) {
    if (pause_unless_stopped(POLL_SECONDS)) return;
    unsure = count_unsure(muxes, count, 0);
  }
  printf("FREETVBOXD CHANNEL SCAN NUMBERS FREQUENCIES_WITHOUT=%d\n", unsure);
  wait_for_scan(network, 0, CHANNEL_SCAN_NUMBER_SECONDS);
}

static int count_unsure(const struct channel_scan_mux *muxes, int count, int scan_again) {
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  int unsure = 0;
  for (int i = 0; i < count; i++) {
    if (!muxes[i].scanned_ok || !has_unsure_service(grid, muxes, count, i)) continue;
    if (scan_again) rescan_mux(muxes[i].uuid);
    unsure++;
  }
  cJSON_Delete(grid);
  return unsure;
}

static int has_unsure_service(const cJSON *grid, const struct channel_scan_mux *muxes, int count,
  int at) {
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    if (has_channel(service) || mux_of(service, muxes, count) != at) continue;
    if (is_leftover(grid, service, &muxes[at])) continue;
    if (on_another_copy(grid, service, muxes, count, at) == CHANNEL_SCAN_UNSURE_SERVICE) return 1;
    if (left_out_before(service, &muxes[at])) continue;
    if (waits_for_number(grid, service, &muxes[at])) return 1;
  }
  return 0;
}

static void rescan_mux(const char *uuid) {
  set_mux_field(uuid, "scan_state", 1);
}

static int set_mux_field(const char *uuid, const char *name, int value) {
  char form[160];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22%s%%22%%3A%d%%7D", uuid, name, value);
  return tvh_post_form("/api/idnode/save", form);
}

static int wait_for_scan(const char *network, uint32_t only_hz, int limit_seconds) {
  const time_t started = time(NULL);
  time_t progressed = started;
  int previous = -1;
  for (;;) {
    if (pause_unless_stopped(POLL_SECONDS)) return 1;
    cJSON *grid = tvh_get_json("/api/mpegts/mux/grid?limit=500");
    int total = 0;
    const int pending = count_pending(grid, network, only_hz, &total);
    cJSON_Delete(grid);
    pthread_mutex_lock(&view_lock);
    view.muxes_total = total;
    view.muxes_scanned = total - pending;
    pthread_mutex_unlock(&view_lock);
    if (total && !pending) return 0;
    const time_t now = time(NULL);
    if (pending != previous) progressed = now;
    previous = pending;
    const int stalled = now - progressed >= CHANNEL_SCAN_STALL_SECONDS;
    if (stalled || now - started >= limit_seconds) return total - pending <= 0;
  }
}

static int count_pending(const cJSON *grid, const char *network, uint32_t only_hz, int *total) {
  int pending = 0;
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(tvh_string(mux, "network_uuid"), network)) continue;
    const uint32_t frequency_hz = channel_scan_mux_frequency(tvh_string(mux, "iptv_url"));
    if (only_hz && frequency_hz != only_hz) continue;
    (*total)++;
    if ((int)tvh_number(mux, "scan_state") != SCAN_IDLE && !read_by_another(mux)) pending++;
  }
  return pending;
}

static int read_by_another(const cJSON *mux) {
  const int waits = (int)tvh_number(mux, "scan_state") == SCAN_WAITS;
  return waits && (int)tvh_number(mux, "scan_result") == 1 &&
    freetvboxd_frequency_streams(channel_scan_mux_frequency(tvh_string(mux, "iptv_url")));
}

static void mark_added(struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    muxes[i].added_now = channel_scan_fresh_has(muxes[i].frequency_hz);
  }
}

static void compare_copies(struct channel_scan_mux *muxes, int count) {
  static const struct channel_scan_compare_hooks hooks = {
    bandwidth_of, signal_check_errors_last_hour, signal_check_bursts_last_hour, comparison_ends,
    show_comparison,
  };
  channel_scan_compare(&hooks, muxes, count);
  int not_compared = 0;
  for (int i = 0; i < count; i++) {
    if (muxes[i].quality.rounds) note_judged(&muxes[i]);
    not_compared |= muxes[i].not_compared;
  }
  pthread_mutex_lock(&view_lock);
  view.not_compared = not_compared;
  pthread_mutex_unlock(&view_lock);
}

static int comparison_ends(void) {
  return stop_due() || recording_soon();
}

static int recording_soon(void) {
  return current_refusal(channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_ADDING_CHANNELS, 0)) !=
    UI_CHANNEL_SCAN_ALLOWED;
}

static void show_comparison(int done, int total) {
  pthread_mutex_lock(&view_lock);
  view.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  view.frequencies_checked = done;
  view.frequencies_total = total;
  pthread_mutex_unlock(&view_lock);
}

static void note_judged(const struct channel_scan_mux *mux) {
  const struct channel_scan_reading average = {
    .tuner_found = 1, .locked = 1, .strength_percent = channel_scan_strength(&mux->quality),
    .errors = mux->quality.errors,
  };
  printf("FREETVBOXD CHANNEL SCAN COPY FREQUENCY=%u STRENGTH=%d ERRORS=%d BAD=%d/%d HOUR=%d\n",
    mux->frequency_hz, average.strength_percent, average.errors, mux->quality.bad_rounds,
    mux->quality.rounds, mux->quality.errors_last_hour);
  if (mux->channels) return;
  if (mux->weak) weak_groups_note(mux->frequency_hz, &average, 0, (int64_t)time(NULL));
  else weak_groups_remove(mux->frequency_hz);
}

static int move_to_better_copies(const char *network, struct channel_scan_mux *muxes, int count) {
  int tried = 0;
  int failed = 0;
  int copies[CHANNEL_SCAN_MUX_LIMIT];
  for (int i = 0; i < count; i++) {
    const int found = channel_scan_copies_of(muxes, count, i, copies);
    if (found < 2 || !muxes[i].channels) continue;
    const int best = channel_scan_best_copy(muxes, copies, found);
    if (best == i) continue;
    if (!channel_scan_can_take_over(&muxes[best], &muxes[i])) continue;
    failed |= move_channels(&muxes[i], &muxes[best]);
    tried = 1;
  }
  return failed || (tried && count_channels_again(network, muxes, count));
}

static int move_channels(struct channel_scan_mux *from, const struct channel_scan_mux *to) {
  const int moved = channel_scan_move(from->uuid, to->uuid);
  printf("FREETVBOXD CHANNEL SCAN MOVE FROM=%u TO=%u CHANNELS=%d\n", from->frequency_hz,
    to->frequency_hz, moved);
  if (moved <= 0) return moved < 0;
  from->moved_away = 1;
  from->moved_to_hz = to->frequency_hz;
  pthread_mutex_lock(&view_lock);
  view.channels_moved += moved;
  pthread_mutex_unlock(&view_lock);
  return 0;
}

static int count_channels_again(const char *network, struct channel_scan_mux *muxes, int count) {
  static struct channel_scan_mux now[CHANNEL_SCAN_MUX_LIMIT];
  const int found = read_muxes(network, now, CHANNEL_SCAN_MUX_LIMIT);
  if (found < 0) return 1;
  for (int i = 0; i < count; i++) {
    int at = 0;
    while (at < found && strcmp(now[at].uuid, muxes[i].uuid)) at++;
    if (at == found) return 1;
    muxes[i].channels = now[at].channels;
    if (muxes[i].channels) muxes[i].weak = 0;
  }
  return 0;
}

static int left_in_use(struct channel_scan_mux *mux) {
  for (int waited = 0; freetvboxd_frequency_in_use(mux->frequency_hz); waited++) {
    if (waited == IN_USE_WAIT_SECONDS) {
      mux->left_alone = 1;
      settle_later = 1;
      return 1;
    }
    sleep(1);
  }
  return 0;
}

static void name_channels_that_break_up(const struct channel_scan_mux *muxes, int count) {
  char names[UI_TEXT];
  uint32_t switched_to[CHANNEL_SCAN_MUX_LIMIT];
  int switched = 0;
  for (int i = 0; i < count; i++) {
    if (muxes[i].moved_away) switched_to[switched++] = muxes[i].moved_to_hz;
  }
  signal_check_name_errors(switched_to, switched, names, sizeof names);
  pthread_mutex_lock(&view_lock);
  snprintf(view.still_break_up, sizeof view.still_break_up, "%s", names);
  pthread_mutex_unlock(&view_lock);
}

static void retire_old_copies(const char *network, const struct channel_scan_mux *muxes,
  int count) {
  int moved = 0;
  for (int i = 0; i < count; i++) moved += muxes[i].moved_away;
  if (!moved) return;
  sleep(CHANNEL_SCAN_RETIRE_WAIT_SECONDS);
  sync();
  static struct channel_scan_mux now[CHANNEL_SCAN_MUX_LIMIT];
  const int found = read_muxes(network, now, CHANNEL_SCAN_MUX_LIMIT);
  for (int i = 0; i < count; i++) if (muxes[i].moved_away) retire(now, found, muxes[i].uuid);
}

static void retire(const struct channel_scan_mux *now, int count, const char *uuid) {
  for (int i = 0; i < count; i++) {
    if (strcmp(now[i].uuid, uuid) || now[i].channels) continue;
    const int busy = current_refusal(0) != UI_CHANNEL_SCAN_ALLOWED ||
      freetvboxd_frequency_in_use(now[i].frequency_hz);
    if (busy) settle_later = 1;
    else delete_mux(&now[i]);
  }
}

static void save_report(void) {
  pthread_mutex_lock(&view_lock);
  char problem[sizeof view.problem];
  snprintf(problem, sizeof problem, "%s", view.problem);
  pthread_mutex_unlock(&view_lock);
  channel_scan_report_save(REPORT_FILE, (int64_t)time(NULL), problem);
}

static void remove_duplicates(struct channel_scan_mux *muxes, int count) {
  int doomed[CHANNEL_SCAN_MUX_LIMIT];
  const int found = channel_scan_duplicates(muxes, count, doomed);
  for (int i = 0; i < found; i++) {
    if (left_in_use(&muxes[doomed[i]])) continue;
    const int failed = delete_mux(&muxes[doomed[i]]);
    if (!failed) weak_groups_remove(muxes[doomed[i]].frequency_hz);
  }
}

static int delete_mux(const struct channel_scan_mux *mux) {
  set_mux_field(mux->uuid, "enabled", 0);
  sleep(MUX_STOP_SECONDS);
  char form[64];
  snprintf(form, sizeof form, "uuid=%s", mux->uuid);
  const int failed = tvh_post_form("/api/idnode/delete", form);
  printf("FREETVBOXD CHANNEL SCAN DROP FREQUENCY=%u RC=%d\n", mux->frequency_hz, failed);
  return failed;
}

static void mark_weak(struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    muxes[i].faint = is_faint(muxes[i].frequency_hz);
    muxes[i].weak = !muxes[i].channels && weak_groups_find(muxes[i].frequency_hz, NULL);
    const int stored = muxes[i].channels || (muxes[i].scanned_ok && muxes[i].services);
    if (stored && !muxes[i].weak) weak_groups_remove(muxes[i].frequency_hz);
  }
}

static int is_faint(uint32_t frequency_hz) {
  for (int i = 0; i < faint_count; i++) if (faint_hz[i] == frequency_hz) return 1;
  return 0;
}

static int count_faint_added(const struct channel_scan_mux *muxes, int count) {
  int added = 0;
  for (int i = 0; i < count; i++) {
    const int is_new = muxes[i].added_now && muxes[i].faint && muxes[i].services;
    added += is_new && has_new_channels(muxes, count, muxes[i].frequency_hz);
  }
  return added;
}

static int has_new_channels(const struct channel_scan_mux *muxes, int count,
  uint32_t frequency_hz) {
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  int found = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    const int at = mux_of(service, muxes, count);
    found |= at >= 0 && muxes[at].frequency_hz == frequency_hz && has_channel(service);
  }
  cJSON_Delete(grid);
  return found;
}

static void set_weak_aside(const struct channel_scan_mux *muxes, int count) {
  int aside[CHANNEL_SCAN_MUX_LIMIT];
  const int found = channel_scan_set_aside(muxes, count, aside);
  for (int i = 0; i < found; i++) {
    name_weak_group(&muxes[aside[i]]);
    delete_mux(&muxes[aside[i]]);
  }
}

static void name_weak_group(const struct channel_scan_mux *mux) {
  static struct signal_channel channels[SERVICE_LIMIT];
  struct ui_signal_group group;
  const int count = read_service_names(mux->uuid, mux->frequency_hz, channels, SERVICE_LIMIT);
  if (count <= 0 || !signal_groups_of(channels, count, &group, 1)) return;
  weak_groups_name(mux->frequency_hz, group.name, group.names, group.channels);
}

static int read_service_names(const char *mux_uuid, uint32_t frequency_hz,
  struct signal_channel *out, int limit) {
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  if (!grid) return -1;
  int count = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (strcmp(tvh_string(service, "multiplex_uuid"), mux_uuid)) continue;
    if (cJSON_IsFalse(cJSON_GetObjectItem(service, "enabled"))) continue;
    if (cJSON_IsTrue(cJSON_GetObjectItem(service, "encrypted"))) continue;
    if (!tvh_string(service, "svcname")[0]) continue;
    const int kind = (int)tvh_number(service, "dvb_servicetype");
    struct signal_channel *channel = &out[count++];
    memset(channel, 0, sizeof *channel);
    channel->frequency_hz = frequency_hz;
    const int number = (int)tvh_number(service, "lcn");
    channel->number = number ? number : (int)tvh_number(service, "sid");
    channel->radio = kind == RADIO_SERVICE || kind == RADIO_SERVICE_ADVANCED;
    snprintf(channel->name, sizeof channel->name, "%s", tvh_string(service, "svcname"));
  }
  cJSON_Delete(grid);
  return count;
}

static int add_new_services(const struct channel_scan_mux *muxes, int count) {
  const int replaced = channel_scan_follow_new_ids(muxes, count);
  if (replaced < 0) return 1;
  pthread_mutex_lock(&view_lock);
  view.channels_replaced += replaced;
  pthread_mutex_unlock(&view_lock);
  return map_new_services(muxes, count);
}

static int map_new_services(const struct channel_scan_mux *muxes, int count) {
  offered_at = (int64_t)time(NULL);
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  if (!grid) return 1;
  cJSON *node = cJSON_CreateObject();
  cJSON *services = cJSON_AddArrayToObject(node, "services");
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    if (!unmapped_service(grid, service, muxes, count)) continue;
    cJSON_AddItemToArray(services, cJSON_CreateString(tvh_string(service, "uuid")));
  }
  cJSON_Delete(grid);
  if (channel_scan_add_blocked(muxes, count, services)) {
    cJSON_Delete(node);
    return 1;
  }
  const int pending = cJSON_GetArraySize(services);
  cJSON_AddBoolToObject(node, "encrypted", 0);
  cJSON_AddBoolToObject(node, "merge_same_name", 0);
  cJSON_AddBoolToObject(node, "check_availability", 0);
  cJSON_AddBoolToObject(node, "type_tags", 1);
  cJSON_AddBoolToObject(node, "provider_tags", 0);
  cJSON_AddBoolToObject(node, "network_tags", 0);
  printf("FREETVBOXD CHANNEL SCAN MAP SERVICES=%d\n", pending);
  const int failed = pending ? tvh_post_node("/api/service/mapper/save", "node", node) : 0;
  cJSON_Delete(node);
  if (failed) return 1;
  return pending ? wait_for_mapper() : 0;
}

static int unmapped_service(const cJSON *grid, const cJSON *service,
  const struct channel_scan_mux *muxes, int count) {
  if (cJSON_IsFalse(cJSON_GetObjectItem(service, "enabled")) || has_channel(service)) return 0;
  const int at = mux_of(service, muxes, count);
  if (at < 0 || !channel_scan_mapped(muxes, count, at)) return 0;
  if (left_out_before(service, &muxes[at])) return 0;
  if (is_leftover(grid, service, &muxes[at])) return 0;
  if (channel_scan_new_id_waits(tvh_string(service, "uuid"))) return 0;
  if (cJSON_IsTrue(cJSON_GetObjectItem(service, "encrypted"))) return 0;
  const int64_t last_seen = (int64_t)tvh_number(service, "last_seen");
  if (!channel_scan_on_air(last_seen, (int64_t)time(NULL))) return 0;
  const enum channel_scan_pairing pairing = on_another_copy(grid, service, muxes, count, at);
  if (pairing == CHANNEL_SCAN_UNSURE_SERVICE) settle_later = 1;
  return pairing == CHANNEL_SCAN_DIFFERENT_SERVICE;
}

static int left_out_before(const cJSON *service, const struct channel_scan_mux *mux) {
  return !memory_ignored && channel_scan_offered_has(mux, (int)tvh_number(service, "sid"));
}

static int is_leftover(const cJSON *grid, const cJSON *service, const struct channel_scan_mux *mux) {
  const struct channel_scan_service facts = {(int)tvh_number(service, "sid"),
    (int)tvh_number(service, "lcn"), tvh_string(service, "svcname")};
  int others_have_numbers = 0;
  const cJSON *other;
  cJSON_ArrayForEach(other, cJSON_GetObjectItem(grid, "entries")) {
    const int same_mux = !strcmp(tvh_string(other, "multiplex_uuid"), mux->uuid);
    others_have_numbers |= same_mux && tvh_number(other, "lcn") > 0;
  }
  const int leftover = channel_scan_leftover(&facts, (int64_t)tvh_number(service, "last_seen"),
    others_have_numbers, scan_began, mux);
  if (leftover) {
    printf("FREETVBOXD CHANNEL SCAN LEFTOVER SID=%d FREQUENCY=%u\n", facts.sid, mux->frequency_hz);
  }
  return leftover;
}

static int load_memory(const struct channel_scan_mux *muxes, int count) {
  const int loaded = channel_scan_offered_load(OFFERED_FILE);
  channel_scan_known_load(KNOWN_FILE, (int64_t)time(NULL));
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  if (!grid) return 1;
  int listed = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    const int at = mux_of(service, muxes, count);
    if (at < 0) continue;
    listed |= has_channel(service);
    const int sid = (int)tvh_number(service, "sid");
    if (channel_scan_offered_has(&muxes[at], sid)) channel_scan_offered_note(&muxes[at], sid);
    if (!loaded && channel_scan_known_before(muxes[at].frequency_hz,
      (int64_t)tvh_number(service, "created"))) {
      channel_scan_offered_note(&muxes[at], sid);
    }
  }
  memory_ignored = !listed;
  cJSON_Delete(grid);
  printf("FREETVBOXD CHANNEL SCAN MEMORY LOADED=%d IGNORED=%d\n", loaded, memory_ignored);
  if (!loaded && listed) save_memory(muxes, count);
  if (channel_scan_finish_move(muxes, count, MOVE_FILE)) return 1;
  channel_scan_remember_channels(muxes, count);
  return 0;
}

static void save_memory(const struct channel_scan_mux *muxes, int count) {
  cJSON *grid = tvh_get_json("/api/mpegts/service/grid?limit=2000");
  if (!grid) return;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(grid, "entries")) {
    const int at = mux_of(service, muxes, count);
    if (at < 0 || !has_channel(service)) continue;
    channel_scan_offered_note(&muxes[at], (int)tvh_number(service, "sid"));
  }
  cJSON_Delete(grid);
  if (channel_scan_offered_save(OFFERED_FILE)) printf("FREETVBOXD CHANNEL SCAN MEMORY FAILED\n");
}

static int read_homes(const struct channel_scan_mux *muxes, int count) {
  if (!channel_scan_needs_home_signals(muxes, count)) return stop_due();
  const time_t started = time(NULL);
  for (int i = 0; i < count; i++) {
    show_comparison(i, count);
    if (stop_due()) return 1;
    if (channel_scan_readings_of(muxes[i].frequency_hz).tuner_found) continue;
    if (time(NULL) - started >= CHANNEL_SCAN_HOME_SECONDS || recording_soon()) break;
    const struct channel_scan_reading reading = read_twice(muxes[i].frequency_hz);
    if (stop_due()) return 1;
    channel_scan_readings_note(muxes[i].frequency_hz, &reading);
    channel_scan_report_reading(muxes[i].frequency_hz, &reading);
    printf("FREETVBOXD CHANNEL SCAN SIGNAL FREQUENCY=%u STRENGTH=%d ERRORS=%d LOCKED=%d TUNER=%d\n",
      muxes[i].frequency_hz, reading.strength_percent, reading.errors, reading.locked,
      reading.tuner_found);
  }
  if (moved_house(muxes, count) && confirm_arrival(muxes, count)) return 1;
  return stop_due();
}

static struct channel_scan_reading read_twice(uint32_t frequency_hz) {
  const struct channel_scan_tuning tuning = {frequency_hz, bandwidth_of(frequency_hz)};
  const struct channel_scan_reading first = channel_scan_read_signal(&tuning);
  return first.tuner_found && !first.locked ? channel_scan_read_signal(&tuning) : first;
}

static int moved_house(const struct channel_scan_mux *muxes, int count) {
  static struct channel_scan_reading readings[CHANNEL_SCAN_MUX_LIMIT];
  for (int i = 0; i < count; i++) readings[i] = channel_scan_readings_of(muxes[i].frequency_hz);
  return channel_scan_moved_house(muxes, readings, count);
}

static int confirm_arrival(const struct channel_scan_mux *muxes, int count) {
  const int64_t ends = monotonic_ms() + CHANNEL_SCAN_ARRIVAL_SECONDS * 1000LL;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_reading before = channel_scan_readings_of(muxes[i].frequency_hz);
    if (muxes[i].channels || !channel_scan_strong(&before)) continue;
    const int no_time = monotonic_ms() >= ends || recording_soon();
    const struct channel_scan_reading now = no_time ? (struct channel_scan_reading){0}
      : read_twice(muxes[i].frequency_hz);
    if (stop_due()) return 1;
    channel_scan_readings_note(muxes[i].frequency_hz, &now);
    if (channel_scan_strong(&now)) return 0;
  }
  return 0;
}

static void repair_joined(const struct channel_scan_mux *muxes, int count) {
  if (current_refusal(CHANNEL_SCAN_MAP_SECONDS + CHANNEL_SCAN_TIDY_SECONDS) !=
    UI_CHANNEL_SCAN_ALLOWED) return;
  if (parental_read_again()) {
    printf("FREETVBOXD CHANNEL SCAN SPLIT WAITS=parental\n");
    return;
  }
  struct channel_scan_split_result result;
  if (channel_scan_split_joined(muxes, count, &result)) {
    printf("FREETVBOXD CHANNEL SCAN SPLIT FAILED\n");
  }
  pthread_mutex_lock(&view_lock);
  view.channels_separated = result.separated;
  view.channels_in_use = result.in_use;
  view.channels_replaced += result.replaced;
  pthread_mutex_unlock(&view_lock);
}

static int number_channels(const struct channel_scan_mux *muxes, int count, int house_moved) {
  struct channel_scan_number_result result;
  const int failed = channel_scan_number_channels(muxes, count, house_moved, &result);
  const struct ui_channel_scan_status changes = {.channels_renumbered = result.moved,
    .listed_renumbered = result.moved_from_the_list, .renumbered_beside_new = result.beside_new,
    .first_new_number = result.first_number, .numbers_shared = result.shared};
  pthread_mutex_lock(&view_lock);
  view.numbers_shared = 0;
  add_changes(&view, &changes);
  pthread_mutex_unlock(&view_lock);
  return failed;
}

static void clear_changes(struct ui_channel_scan_status *status) {
  status->channels_replaced = status->channels_renumbered = status->listed_renumbered = 0;
  status->renumbered_beside_new = status->first_new_number = 0;
}

static void add_changes(struct ui_channel_scan_status *status,
  const struct ui_channel_scan_status *more) {
  status->channels_replaced += more->channels_replaced;
  status->channels_renumbered += more->channels_renumbered;
  status->listed_renumbered += more->listed_renumbered;
  status->renumbered_beside_new += more->renumbered_beside_new;
  status->numbers_shared += more->numbers_shared;
  const int first = more->first_new_number;
  if (first && (!status->first_new_number || first < status->first_new_number)) {
    status->first_new_number = first;
  }
}

static int waits_for_number(const cJSON *grid, const cJSON *service,
  const struct channel_scan_mux *mux) {
  if (!channel_scan_unsettled(mux) || mux->weak || tvh_number(service, "lcn") > 0) return 0;
  if (!tvh_string(service, "svcname")[0]) return 0;
  const cJSON *other;
  cJSON_ArrayForEach(other, cJSON_GetObjectItem(grid, "entries")) {
    if (tvh_number(other, "lcn") > 0) return 1;
  }
  return 0;
}

int channel_scan_tidy(const struct channel_scan_strength *strengths, int count) {
  pthread_mutex_lock(&view_lock);
  const int busy = running;
  if (!busy) {
    running = 1;
    stop_asked = 0;
    clear_changes(&view);
    view.stage = UI_CHANNEL_SCAN_ADDING_CHANNELS;
  }
  pthread_mutex_unlock(&view_lock);
  if (busy) return CHANNEL_SCAN_TIDY_BUSY;
  int answer = CHANNEL_SCAN_TIDY_BUSY;
  if (!refused_for(UI_CHANNEL_SCAN_ADDING_CHANNELS, 0)) {
    channel_scan_readings_clear();
    for (int i = 0; i < count; i++) {
      const struct channel_scan_reading reading = {.tuner_found = 1, .locked = 1,
        .strength_percent = strengths[i].percent, .errors = strengths[i].errors,
        .clean_samples = strengths[i].errors ? 0 : CHANNEL_SCAN_CLEAN_SAMPLES};
      channel_scan_readings_note(strengths[i].frequency_hz, &reading);
    }
    answer = tidy_channels() ? CHANNEL_SCAN_TIDY_FAILED : CHANNEL_SCAN_TIDY_DONE;
  }
  set_stage(UI_CHANNEL_SCAN_IDLE);
  finish();
  return answer;
}

static int tidy_channels(void) {
  char network[40];
  static struct channel_scan_mux muxes[CHANNEL_SCAN_MUX_LIMIT];
  if (find_network(network, sizeof network)) return 1;
  int count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  if (count <= 0) return 1;
  settle_later = 0;
  note_running(1);
  if (load_memory(muxes, count)) return 1;
  wait_for_numbers(network, muxes, count);
  count = read_muxes(network, muxes, CHANNEL_SCAN_MUX_LIMIT);
  if (count <= 0 || add_new_services(muxes, count) || number_channels(muxes, count, 0)) return 1;
  save_memory(muxes, count);
  if (settle_later) return 0;
  note_offered(muxes, count);
  note_running(0);
  return 0;
}

static void note_offered(const struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    if (muxes[i].scanned_ok) channel_scan_known_note(muxes[i].frequency_hz, offered_at);
  }
  channel_scan_known_save(KNOWN_FILE);
}

static enum channel_scan_pairing on_another_copy(const cJSON *grid, const cJSON *service,
  const struct channel_scan_mux *muxes, int count, int at) {
  enum channel_scan_pairing closest = CHANNEL_SCAN_DIFFERENT_SERVICE;
  const cJSON *other;
  cJSON_ArrayForEach(other, cJSON_GetObjectItem(grid, "entries")) {
    const enum channel_scan_pairing pairing = channel_scan_pair_listed(other, service);
    if (pairing <= closest || !has_channel(other)) continue;
    const int other_at = mux_of(other, muxes, count);
    if (other_at < 0 || other_at == at) continue;
    if (channel_scan_same_stream(&muxes[other_at], &muxes[at])) closest = pairing;
  }
  return closest;
}

static int mux_of(const cJSON *service, const struct channel_scan_mux *muxes, int count) {
  const char *uuid = tvh_string(service, "multiplex_uuid");
  for (int i = 0; i < count; i++) if (!strcmp(muxes[i].uuid, uuid)) return i;
  return -1;
}

static int has_channel(const cJSON *service) {
  return cJSON_GetArraySize(cJSON_GetObjectItem(service, "channel")) > 0;
}

static int wait_for_mapper(void) {
  const time_t started = time(NULL);
  for (;;) {
    sleep(POLL_SECONDS);
    cJSON *status = tvh_get_json("/api/service/mapper/status");
    const int total = (int)tvh_number(status, "total");
    const int settled = (int)(tvh_number(status, "ok") + tvh_number(status, "fail") +
      tvh_number(status, "ignore"));
    const int active = (int)tvh_number(status, "active");
    cJSON_Delete(status);
    const int waited = (int)(time(NULL) - started);
    const int started_mapping = total > 0 || active;
    if (!started_mapping && waited < MAP_START_GRACE_SECONDS) continue;
    if (status && !active && settled >= total) return 0;
    if (waited >= MAP_LIMIT_SECONDS) return 1;
  }
}

static int count_channels(void) {
  cJSON *grid = tvh_get_json("/api/channel/grid?limit=1");
  const int total = grid ? (int)tvh_number(grid, "total") : -1;
  cJSON_Delete(grid);
  return total;
}

static void set_stage(enum ui_channel_scan_stage stage) {
  pthread_mutex_lock(&view_lock);
  view.stage = stage;
  pthread_mutex_unlock(&view_lock);
}

static void fail(const char *problem) {
  if (stop_due()) return;
  pthread_mutex_lock(&view_lock);
  view.stage = UI_CHANNEL_SCAN_FAILED;
  snprintf(view.problem, sizeof view.problem, "%s", problem);
  pthread_mutex_unlock(&view_lock);
  printf("FREETVBOXD CHANNEL SCAN FAILED PROBLEM=%s\n", problem);
}

static void finish(void) {
  pthread_mutex_lock(&view_lock);
  running = 0;
  pthread_mutex_unlock(&view_lock);
}

static const char *stage_name(enum ui_channel_scan_stage stage) {
  static const char *const names[] = {
    "idle", "checking_frequencies", "scanning", "adding_channels", "done", "failed",
  };
  return names[stage];
}

static const char *refusal_name(enum ui_channel_scan_refusal answer) {
  static const char *const names[] = {
    "none", "recording_now", "recording_soon", "running", "not_weak",
  };
  return names[answer];
}

static const char *outcome_name(enum ui_weak_outcome outcome) {
  static const char *const names[] = {
    "none", "strong", "added_anyway", "still_weak", "recording_now", "recording_soon",
    "tuners_busy", "failed", "clean",
  };
  return names[outcome];
}

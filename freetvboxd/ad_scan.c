#define _GNU_SOURCE
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "ad_scan.h"
#include "ad_scan_child.h"
#include "ad_scan_rules.h"
#include "large_file.h"
#include "library.h"
#include "monotonic.h"
#include "outside_stream.h"
#include "player.h"
#include "recording_pictures.h"
#include "recording_state.h"
#include "schedule.h"
#include "sensors.h"
#include "settings.h"
#include "tvh.h"

#ifndef AD_SCAN_ROOT
#define AD_SCAN_ROOT "/tmp/sda1/freetvbox/alpine"
#endif
#ifndef AD_SCAN_DATA
#define AD_SCAN_DATA "/tmp/sda1/freetvbox"
#endif
#ifndef AD_SCAN_GRACE_SECONDS
#define AD_SCAN_GRACE_SECONDS 60
#endif
#ifndef AD_SCAN_END_GRACE_SECONDS
#define AD_SCAN_END_GRACE_SECONDS 10
#endif
#define STATE_FILE AD_SCAN_DATA "/ad-scan.state"
#define STATE_TEMP_FILE STATE_FILE ".new"
#define SWITCH_FILE AD_SCAN_DATA "/ad-scan.mode"
#define OUTPUT_FILE AD_SCAN_DATA "/ad-scan.out"
#define RUNNER_NAME "freetvbox-web"
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=200"
#define TVH_CHECK_SECONDS 30
#define OUTPUT_LIMIT (1024 * 1024)
#define SWITCH_LIMIT 64
#define EDL_FILE_LIMIT 65536
#define EDL_TEXT_LIMIT (AD_BREAK_LIMIT * 40)
#define PATH_TEXT 640
#define FAILURE_SLOTS 64
#define STATE_SAVE_STEP_SECONDS 15
#define SEARCH_AGAIN_SECONDS 60
#define FOLLOW_FROM_BYTES (2 * 1024 * 1024)
#define FINISHED_SLOT 0
#define FIRST_FOLLOWER 1
#define SLOTS 5
#define LOOK_MS 250
#define LOOKS_PER_CHECK (AD_SCAN_CHECK_SECONDS * 1000 / LOOK_MS)
#define RELEASE_WAIT_MS 2000
#define RELEASE_POLL_MS 10

struct running_scan {
  struct ad_scan_child child;
  uint64_t output_read;
  uint64_t bytes;
  int64_t ended_at;
  char recording[PATH_TEXT];
  char uuid[UI_TEXT];
  char edl[PATH_TEXT];
};

struct shown_marks {
  char recording[PATH_TEXT];
  struct ad_break breaks[AD_BREAK_LIMIT];
  int count;
};

struct watched_recording {
  int playing;
  int64_t stop_time;
  char path[PATH_TEXT];
  char title[UI_LONG_TEXT];
};

struct failure {
  char recording[PATH_TEXT];
  int count;
};

struct search_note {
  unsigned library;
  int64_t at;
  char watched[PATH_TEXT];
};

static struct ad_scan_hooks hooks;
static struct library_snapshot library;
static struct schedule_snapshot schedule;
static struct running_scan scans[SLOTS];
static struct failure failures[AD_SCAN_JOBS][FAILURE_SLOTS];
static struct ad_scan_hold hold;
static struct search_note nothing_found;
static enum ad_scan_mode mode;
static int pace;
static int held;
static long night;
static double night_cpu_seconds;
static double night_cpu_saved;
static int too_hot[AD_SCAN_JOBS];
static int tvh_recording = 1;
static int64_t tvh_checked_at;
static int last_verdict[AD_SCAN_JOBS] = {-1, -1};
static volatile int working;
static volatile unsigned tunes;
static pthread_mutex_t shared_lock = PTHREAD_MUTEX_INITIALIZER;
static struct shown_marks shown[SLOTS];
static struct watched_recording watched;
static char release_wanted[PATH_TEXT];
static volatile unsigned marks_generation;

static void *scan_thread(void *argument);
static void look(void);
static int something_runs(int first);
static struct ad_scan_sight see(void);
static void obey_release(void);
static void check_once(void);
static void read_switch(void);
static void count_and_reap(void);
static struct ad_scan_inputs gather_inputs(int64_t now);
static int any_recording_now(void);
static int64_t next_recording_start(int64_t now);
static int tvh_reports_recording(int64_t now);
static void run_finished_job(struct ad_scan_inputs inputs);
static void run_growing_job(struct ad_scan_inputs inputs);
static int apply_verdict(const struct ad_scan_inputs *inputs, int first, int last);
static void note_verdict(enum ad_scan_verdict verdict, const struct ad_scan_inputs *inputs);
static void stop_scan(struct running_scan *scan);
static void give_way_to_watched(int64_t now);
static void start_next_scan(int64_t now, int kb_per_second);
static const struct ui_recording *next_recording(int64_t now);
static struct ad_scan_candidate candidate_of(const struct ui_recording *recording,
  const struct watched_recording *seen);
static int wants_scan(const struct ui_recording *recording, int64_t now);
static void tend_followers(int64_t now);
static void finish_follower(struct running_scan *scan);
static const struct ui_recording *find_recording(const char *path);
static void follow_new_recordings(int64_t now, int kb_per_second);
static struct running_scan *free_follower(void);
static int followed(const char *recording);
static uint64_t bytes_of(const char *path);
static int launch_scan(struct running_scan *scan, const struct ui_recording *recording,
  int kb_per_second);
static int runner_path(char *out, size_t size);
static void output_path(const struct running_scan *scan, char out[PATH_TEXT]);
static void show_new_marks(struct running_scan *scan);
static void show_marks(const struct running_scan *scan, const struct ad_break *breaks, int count);
static void finish_scan(struct running_scan *scan, int succeeded);
static int read_silences(const struct running_scan *scan, struct ad_break *breaks, int *finished,
  int *silence_count);
static int write_edl(const char *edl, const struct ad_break *breaks, int count);
static char *read_text(const char *path, long limit);
static void add_cpu(double seconds);
static void roll_night(int64_t now);
static long utc_offset(int64_t now);
static void load_state(void);
static void save_state(void);
static enum ad_scan_job job_of(const struct running_scan *scan);
static int failed_too_often(enum ad_scan_job job, const char *recording);
static void note_failure(enum ad_scan_job job, const char *recording);
static int host_paths(const char *recording, char *host, char *edl);
static int edl_current(const char *host, const char *edl);
static void clear_scan(struct running_scan *scan);

int ad_scan_start(const struct ad_scan_hooks *given) {
  hooks = *given;
  load_state();
  for (int i = 0; i < SLOTS; i++) clear_scan(&scans[i]);
  pthread_t thread;
  if (pthread_create(&thread, NULL, scan_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

int ad_scan_working(void) {
  return working;
}

int ad_scan_read_breaks(const char *recording_path, struct ad_break *breaks, int limit) {
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  if (host_paths(recording_path, host, edl)) return 0;
  char *text = edl_current(host, edl) ? read_text(edl, EDL_FILE_LIMIT) : NULL;
  int count = text ? ad_breaks_parse_edl(text, breaks, limit) : 0;
  const int from_file = text != NULL;
  free(text);
  if (from_file) return count;
  pthread_mutex_lock(&shared_lock);
  for (int i = 0; i < SLOTS; i++) {
    if (strcmp(shown[i].recording, recording_path)) continue;
    count = shown[i].count < limit ? shown[i].count : limit;
    memcpy(breaks, shown[i].breaks, (size_t)count * sizeof breaks[0]);
  }
  pthread_mutex_unlock(&shared_lock);
  return count;
}

unsigned ad_scan_marks_generation(void) {
  return marks_generation;
}

void ad_scan_note_tune(void) {
  __sync_fetch_and_add(&tunes, 1);
}

void ad_scan_watch(const struct ui_recording *recording) {
  pthread_mutex_lock(&shared_lock);
  watched.playing = 1;
  watched.stop_time = recording->stop_time;
  snprintf(watched.path, sizeof watched.path, "%s", recording->path);
  snprintf(watched.title, sizeof watched.title, "%s", recording->title);
  pthread_mutex_unlock(&shared_lock);
}

void ad_scan_leave(void) {
  pthread_mutex_lock(&shared_lock);
  watched.playing = 0;
  pthread_mutex_unlock(&shared_lock);
}

void ad_scan_release(const char *recording_path) {
  for (int waited = 0; waited < RELEASE_WAIT_MS; waited += RELEASE_POLL_MS) {
    int busy = 0;
    pthread_mutex_lock(&shared_lock);
    for (int i = 0; i < SLOTS; i++) busy |= !strcmp(shown[i].recording, recording_path);
    if (busy) snprintf(release_wanted, sizeof release_wanted, "%s", recording_path);
    pthread_mutex_unlock(&shared_lock);
    if (!busy || !recording_path[0]) return;
    usleep(RELEASE_POLL_MS * 1000);
  }
}

void ad_scan_forget(const char *recording_path) {
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  if (!host_paths(recording_path, host, edl)) unlink(edl);
}

static void *scan_thread(void *argument) {
  (void)argument;
  for (unsigned looks = 0;; looks++) {
    look();
    if (looks % LOOKS_PER_CHECK == 0) check_once();
    usleep(LOOK_MS * 1000);
  }
  return NULL;
}

static void look(void) {
  obey_release();
  const int first = mode == AD_SCAN_WHILE_ON ? FINISHED_SLOT : FIRST_FOLLOWER;
  if (!something_runs(first)) {
    held = 0;
    return;
  }
  const struct ad_scan_sight sight = see();
  held = ad_scan_holds(&hold, &sight, monotonic_ms());
  if (!held && !hooks.game_running()) return;
  for (int i = first; i < SLOTS; i++) {
    ad_scan_child_pause(&scans[i].child);
  }
}

static int something_runs(int first) {
  for (int i = first; i < SLOTS; i++) {
    if (scans[i].child.pid) return 1;
  }
  return 0;
}

static struct ad_scan_sight see(void) {
  struct player_view view;
  player_read(&view);
  const int plays = mode == AD_SCAN_WHILE_ON && view.state == UI_PLAYER_PLAYING && !view.wanted_paused &&
    view.wanted_speed == 1 && !view.recording_no_signal && !view.timeshift.paused;
  return (struct ad_scan_sight){
    .tunes = tunes,
    .opening = view.state == UI_PLAYER_TUNING || view.state == UI_PLAYER_STARTING ||
      view.picture_waits,
    .should_move = plays,
    .pts = plays ? player_video_pts() : 0,
  };
}

static void obey_release(void) {
  char recording[PATH_TEXT];
  pthread_mutex_lock(&shared_lock);
  snprintf(recording, sizeof recording, "%s", release_wanted);
  release_wanted[0] = 0;
  pthread_mutex_unlock(&shared_lock);
  if (!recording[0]) return;
  for (int i = 0; i < SLOTS; i++) {
    if (!strcmp(scans[i].recording, recording)) stop_scan(&scans[i]);
  }
}

static void check_once(void) {
  const int64_t now = time(NULL);
  roll_night(now);
  read_switch();
  count_and_reap();
  const struct ad_scan_inputs inputs = gather_inputs(now);
  run_finished_job(inputs);
  run_growing_job(inputs);
  working = scans[FINISHED_SLOT].child.pid && !scans[FINISHED_SLOT].child.paused;
}

static void read_switch(void) {
  const enum ad_scan_mode before = mode;
  char *text = read_text(SWITCH_FILE, SWITCH_LIMIT);
  ad_scan_read_switch(text, &mode, &pace);
  free(text);
  if (mode == before) return;
  held = 0;
  printf("FREETVBOXD AD_SCAN MODE=%d KB_PER_S=%d\n", (int)mode, pace);
}

static void count_and_reap(void) {
  for (int i = 0; i < SLOTS; i++) {
    struct running_scan *scan = &scans[i];
    if (!scan->child.pid) continue;
    add_cpu(ad_scan_child_new_cpu_seconds(&scan->child));
    if (mode != AD_SCAN_STANDBY_ONLY) show_new_marks(scan);
    double fresh = 0;
    const enum ad_scan_child_end end = ad_scan_child_reap(&scan->child, &fresh);
    add_cpu(fresh);
    if (end == AD_SCAN_CHILD_RUNS) continue;
    finish_scan(scan, end == AD_SCAN_CHILD_DONE);
    clear_scan(scan);
    save_state();
  }
}

static struct ad_scan_inputs gather_inputs(int64_t now) {
  struct ad_scan_inputs inputs = {0};
  inputs.enabled = settings_ad_break_detection();
  inputs.now = now;
  inputs.mode = mode;
  if (!inputs.enabled) return inputs;
  inputs.standing_by = hooks.standing_by() && !outside_stream_active();
  library_copy(&library);
  schedule_copy(&schedule);
  inputs.recording_now = any_recording_now() ||
    (mode != AD_SCAN_WHILE_ON && tvh_reports_recording(now));
  inputs.next_recording_start = next_recording_start(now);
  inputs.celsius = sensors_box_celsius_now();
  inputs.night_cpu_seconds = night_cpu_seconds;
  inputs.game_running = hooks.game_running();
  inputs.held = held;
  inputs.making_pictures = recording_pictures_making_for_watched();
  return inputs;
}

static int any_recording_now(void) {
  for (int i = 0; i < library.recording_count; i++) {
    if (library.recordings[i].recording_now) return 1;
  }
  for (int i = 0; i < schedule.recording_count; i++) {
    if (schedule.recordings[i].recording_now) return 1;
  }
  return 0;
}

static int64_t next_recording_start(int64_t now) {
  int64_t earliest = 0;
  for (int i = 0; i < schedule.recording_count; i++) {
    const struct ui_scheduled *entry = &schedule.recordings[i];
    if (entry->stop && entry->stop <= now) continue;
    if (mode == AD_SCAN_WHILE_ON && entry->start <= now) continue;
    if (!earliest || entry->start < earliest) earliest = entry->start;
  }
  return earliest;
}

static int tvh_reports_recording(int64_t now) {
  if (tvh_checked_at && now - tvh_checked_at < TVH_CHECK_SECONDS) return tvh_recording;
  tvh_checked_at = now;
  cJSON *json = tvh_get_json(UPCOMING_PATH);
  const cJSON *entries = json ? cJSON_GetObjectItemCaseSensitive(json, "entries") : NULL;
  if (!cJSON_IsArray(entries)) {
    cJSON_Delete(json);
    tvh_recording = 1;
    return tvh_recording;
  }
  tvh_recording = 0;
  const cJSON *entry = NULL;
  cJSON_ArrayForEach(entry, entries) {
    if (!strcmp(tvh_string(entry, "sched_status"), "recording")) tvh_recording = 1;
  }
  cJSON_Delete(json);
  return tvh_recording;
}

static void run_finished_job(struct ad_scan_inputs inputs) {
  inputs.job = AD_SCAN_FINISHED_FILE;
  if (inputs.enabled && inputs.mode == AD_SCAN_WHILE_ON) give_way_to_watched(inputs.now);
  if (!apply_verdict(&inputs, FINISHED_SLOT, FINISHED_SLOT)) return;
  if (!scans[FINISHED_SLOT].child.pid) start_next_scan(inputs.now, ad_scan_pace(&inputs, pace));
}

static void run_growing_job(struct ad_scan_inputs inputs) {
  inputs.job = AD_SCAN_GROWING_FILE;
  if (inputs.enabled) tend_followers(inputs.now);
  if (!apply_verdict(&inputs, FIRST_FOLLOWER, SLOTS - 1)) return;
  follow_new_recordings(inputs.now, ad_scan_pace(&inputs, pace));
}

static int apply_verdict(const struct ad_scan_inputs *inputs, int first, int last) {
  const enum ad_scan_verdict verdict = ad_scan_decide(inputs, &too_hot[inputs->job]);
  note_verdict(verdict, inputs);
  for (int i = first; i <= last; i++) {
    if (!scans[i].child.pid) continue;
    if (verdict == AD_SCAN_OFF) stop_scan(&scans[i]);
    else if (verdict != AD_SCAN_RUN) ad_scan_child_pause(&scans[i].child);
    else {
      ad_scan_child_set_pace(&scans[i].child, ad_scan_pace(inputs, pace));
      ad_scan_child_resume(&scans[i].child);
    }
  }
  return verdict == AD_SCAN_RUN;
}

static void note_verdict(enum ad_scan_verdict verdict, const struct ad_scan_inputs *inputs) {
  if ((int)verdict == last_verdict[inputs->job]) return;
  last_verdict[inputs->job] = (int)verdict;
  printf("FREETVBOXD AD_SCAN %sSTATE=%s CELSIUS=%d NIGHT_CPU_S=%.0f SCANNING=%d\n",
    inputs->job == AD_SCAN_GROWING_FILE ? "FOLLOW " : "", ad_scan_verdict_name(verdict),
    inputs->celsius, night_cpu_seconds, scans[FINISHED_SLOT].child.pid != 0);
}

static void stop_scan(struct running_scan *scan) {
  if (!scan->child.pid) return;
  add_cpu(ad_scan_child_kill(&scan->child));
  printf("FREETVBOXD AD_SCAN STOPPED PATH=%s\n", scan->recording);
  clear_scan(scan);
  save_state();
}

static void give_way_to_watched(int64_t now) {
  struct running_scan *scan = &scans[FINISHED_SLOT];
  if (!scan->child.pid) return;
  pthread_mutex_lock(&shared_lock);
  const struct watched_recording seen = watched;
  pthread_mutex_unlock(&shared_lock);
  if (!seen.playing || !strcmp(seen.path, scan->recording)) return;
  const struct ui_recording *recording = find_recording(seen.path);
  if (recording && wants_scan(recording, now)) stop_scan(scan);
}

static void start_next_scan(int64_t now, int kb_per_second) {
  const struct ui_recording *recording = next_recording(now);
  if (recording) launch_scan(&scans[FINISHED_SLOT], recording, kb_per_second);
}

static const struct ui_recording *next_recording(int64_t now) {
  pthread_mutex_lock(&shared_lock);
  const struct watched_recording seen = watched;
  pthread_mutex_unlock(&shared_lock);
  const int64_t since = now - nothing_found.at;
  if (nothing_found.library == library.generation && since >= 0 && since < SEARCH_AGAIN_SECONDS &&
    !strcmp(nothing_found.watched, seen.path)) return NULL;
  const struct ui_recording *best = NULL;
  struct ad_scan_candidate best_candidate = {0};
  for (int i = 0; i < library.recording_count; i++) {
    const struct ui_recording *recording = &library.recordings[i];
    const struct ad_scan_candidate candidate = candidate_of(recording, &seen);
    if (best && !ad_scan_better(&candidate, &best_candidate)) continue;
    if (!wants_scan(recording, now)) continue;
    best = recording;
    best_candidate = candidate;
  }
  nothing_found.library = library.generation;
  nothing_found.at = best ? 0 : now;
  snprintf(nothing_found.watched, sizeof nothing_found.watched, "%s", seen.path);
  return best;
}

static struct ad_scan_candidate candidate_of(const struct ui_recording *recording,
  const struct watched_recording *seen) {
  if (mode != AD_SCAN_WHILE_ON) return (struct ad_scan_candidate){.stop_time = recording->stop_time};
  return (struct ad_scan_candidate){
    .playing = seen->playing && !strcmp(recording->path, seen->path),
    .next_episode = seen->title[0] && !strcmp(recording->title, seen->title) &&
      recording->stop_time > seen->stop_time && !recording->watched,
    .watched = recording->watched,
    .stop_time = recording->stop_time,
  };
}

static int wants_scan(const struct ui_recording *recording, int64_t now) {
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  if (recording->recording_now || !recording->path[0] || followed(recording->path)) return 0;
  if (recording->stop_time > now - AD_SCAN_GRACE_SECONDS) return 0;
  if (recording_state_gone(recording->uuid)) return 0;
  if (failed_too_often(AD_SCAN_FINISHED_FILE, recording->path)) return 0;
  return !host_paths(recording->path, host, edl) && !edl_current(host, edl) &&
    access(host, R_OK) == 0;
}

static void tend_followers(int64_t now) {
  for (int i = FIRST_FOLLOWER; i < SLOTS; i++) {
    struct running_scan *scan = &scans[i];
    if (!scan->child.pid) continue;
    const struct ui_recording *recording = find_recording(scan->recording);
    if (recording_state_gone(scan->uuid)) {
      stop_scan(scan);
      continue;
    }
    const int records = recording && recording->recording_now;
    if (records) scan->ended_at = 0;
    else if (!scan->ended_at) scan->ended_at = now;
    const int64_t ended_for = scan->ended_at ? now - scan->ended_at : 0;
    if (recording && ended_for >= AD_SCAN_END_GRACE_SECONDS) finish_follower(scan);
    if (!recording && ended_for >= AD_SCAN_GRACE_SECONDS) stop_scan(scan);
  }
}

static void finish_follower(struct running_scan *scan) {
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  if (scan->child.told_to_finish || host_paths(scan->recording, host, edl)) return;
  scan->bytes = bytes_of(host);
  ad_scan_child_finish(&scan->child);
}

static const struct ui_recording *find_recording(const char *path) {
  for (int i = 0; i < library.recording_count; i++) {
    if (!strcmp(library.recordings[i].path, path)) return &library.recordings[i];
  }
  return NULL;
}

static void follow_new_recordings(int64_t now, int kb_per_second) {
  for (int i = 0; i < library.recording_count; i++) {
    const struct ui_recording *recording = &library.recordings[i];
    char host[PATH_TEXT];
    char edl[PATH_TEXT];
    if (!recording->recording_now || !recording->path[0] || followed(recording->path)) continue;
    if (recording_state_gone(recording->uuid) || host_paths(recording->path, host, edl)) continue;
    if (failed_too_often(AD_SCAN_GROWING_FILE, recording->path)) continue;
    const int begun = now - recording->start_time >= AD_SCAN_GRACE_SECONDS &&
      bytes_of(host) >= FOLLOW_FROM_BYTES;
    struct running_scan *scan = begun ? free_follower() : NULL;
    if (scan) launch_scan(scan, recording, kb_per_second);
  }
}

static struct running_scan *free_follower(void) {
  for (int i = FIRST_FOLLOWER; i < SLOTS; i++) {
    if (!scans[i].child.pid) return &scans[i];
  }
  return NULL;
}

static int followed(const char *recording) {
  for (int i = FIRST_FOLLOWER; i < SLOTS; i++) {
    if (scans[i].child.pid && !strcmp(scans[i].recording, recording)) return 1;
  }
  return 0;
}

static uint64_t bytes_of(const char *path) {
  const int file = large_file_open(path);
  if (file < 0) return 0;
  const uint64_t size = large_file_size(file);
  close(file);
  return size;
}

static int launch_scan(struct running_scan *scan, const struct ui_recording *recording,
  int kb_per_second) {
  char program[PATH_MAX];
  char host[PATH_TEXT];
  char output[PATH_TEXT];
  output_path(scan, output);
  if (runner_path(program, sizeof program)) return 1;
  if (host_paths(recording->path, host, scan->edl)) return 1;
  const int follows = job_of(scan) == AD_SCAN_GROWING_FILE;
  const struct ad_scan_child_job job = {program, host, output, follows, kb_per_second};
  if (ad_scan_child_launch(&scan->child, &job)) return 1;
  snprintf(scan->recording, sizeof scan->recording, "%s", recording->path);
  snprintf(scan->uuid, sizeof scan->uuid, "%s", recording->uuid);
  scan->bytes = bytes_of(host);
  show_marks(scan, NULL, 0);
  printf("FREETVBOXD AD_SCAN STARTED PID=%d FOLLOWS=%d KB_PER_S=%d PATH=%s\n",
    (int)scan->child.pid, follows, kb_per_second, scan->recording);
  return 0;
}

#ifdef AD_SCAN_RUNNER
static int runner_path(char *out, size_t size) {
  snprintf(out, size, "%s", AD_SCAN_RUNNER);
  return access(out, X_OK) != 0;
}
#else
static int runner_path(char *out, size_t size) {
  char self[PATH_MAX];
  const ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1);
  if (length <= 0) return 1;
  self[length] = 0;
  char *slash = strrchr(self, '/');
  if (!slash) return 1;
  *slash = 0;
  const int written = snprintf(out, size, "%s/%s", self, RUNNER_NAME);
  return written < 0 || (size_t)written >= size || access(out, X_OK) != 0;
}
#endif

static void output_path(const struct running_scan *scan, char out[PATH_TEXT]) {
  const int slot = (int)(scan - scans);
  snprintf(out, PATH_TEXT, slot == FINISHED_SLOT ? OUTPUT_FILE : OUTPUT_FILE ".%d", slot);
}

static void show_new_marks(struct running_scan *scan) {
  char output[PATH_TEXT];
  output_path(scan, output);
  const uint64_t size = bytes_of(output);
  if (size == scan->output_read) return;
  scan->output_read = size;
  struct ad_break breaks[AD_BREAK_LIMIT];
  int finished = 0;
  int silence_count = 0;
  show_marks(scan, breaks, read_silences(scan, breaks, &finished, &silence_count));
}

static void show_marks(const struct running_scan *scan, const struct ad_break *breaks, int count) {
  struct shown_marks *marks = &shown[scan - scans];
  const size_t bytes = (size_t)count * sizeof breaks[0];
  pthread_mutex_lock(&shared_lock);
  const int same = !strcmp(marks->recording, scan->recording) && marks->count == count &&
    (!count || !memcmp(marks->breaks, breaks, bytes));
  snprintf(marks->recording, sizeof marks->recording, "%s", scan->recording);
  if (count) memcpy(marks->breaks, breaks, bytes);
  marks->count = count;
  if (!same) marks_generation++;
  pthread_mutex_unlock(&shared_lock);
}

static void finish_scan(struct running_scan *scan, int succeeded) {
  struct ad_break breaks[AD_BREAK_LIMIT];
  int finished = 0;
  int silence_count = 0;
  const int found = succeeded ? read_silences(scan, breaks, &finished, &silence_count) : 0;
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  const int still_there = !host_paths(scan->recording, host, edl) && access(host, F_OK) == 0;
  if (finished && still_there && bytes_of(host) != scan->bytes) {
    printf("FREETVBOXD AD_SCAN OUTDATED PATH=%s\n", scan->recording);
    return;
  }
  if (!finished || !still_there || write_edl(scan->edl, breaks, found)) {
    note_failure(job_of(scan), scan->recording);
    printf("FREETVBOXD AD_SCAN FAILED PATH=%s FINISHED=%d PRESENT=%d\n", scan->recording, finished,
      still_there);
    return;
  }
  printf("FREETVBOXD AD_SCAN DONE PATH=%s SILENCES=%d BREAKS=%d NIGHT_CPU_S=%.0f FOLLOWS=%d "
    "CPU_S=%.2f WALL_S=%.1f BYTES=%llu\n", scan->recording, silence_count, found,
    night_cpu_seconds, job_of(scan) == AD_SCAN_GROWING_FILE, scan->child.cpu_counted,
    (double)(monotonic_ms() - scan->child.started_ms) / 1000, (unsigned long long)bytes_of(host));
}

static int read_silences(const struct running_scan *scan, struct ad_break *breaks, int *finished,
  int *silence_count) {
  static struct ad_silence silences[AD_SILENCE_LIMIT];
  char output[PATH_TEXT];
  output_path(scan, output);
  char *text = read_text(output, OUTPUT_LIMIT);
  if (!text) return 0;
  *silence_count = ad_breaks_parse_silences(text, silences, AD_SILENCE_LIMIT, finished);
  free(text);
  return ad_breaks_find(silences, *silence_count, breaks, AD_BREAK_LIMIT);
}

static int write_edl(const char *edl, const struct ad_break *breaks, int count) {
  char text[EDL_TEXT_LIMIT];
  if (ad_breaks_format_edl(breaks, count, text, sizeof text)) return 1;
  char temporary[PATH_TEXT + 8];
  snprintf(temporary, sizeof temporary, "%s.new", edl);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  const int written = fputs(text, file) >= 0 && !fflush(file) && !fsync(fileno(file));
  if (fclose(file) != 0 || !written) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, edl) != 0;
}

static char *read_text(const char *path, long limit) {
  FILE *file = fopen(path, "r");
  if (!file) return NULL;
  char *text = malloc((size_t)limit + 1);
  const size_t size = text ? fread(text, 1, (size_t)limit, file) : 0;
  fclose(file);
  if (text) text[size] = 0;
  return text;
}

static void add_cpu(double seconds) {
  night_cpu_seconds += seconds;
  if (night_cpu_seconds - night_cpu_saved >= STATE_SAVE_STEP_SECONDS) save_state();
}

static void roll_night(int64_t now) {
  const long current = ad_scan_night_of(now, utc_offset(now));
  if (current == night) return;
  night = current;
  night_cpu_seconds = 0;
  save_state();
}

static long utc_offset(int64_t now) {
  const time_t moment = (time_t)now;
  struct tm local;
  return localtime_r(&moment, &local) ? local.tm_gmtoff : 0;
}

static void load_state(void) {
  FILE *file = fopen(STATE_FILE, "r");
  if (!file) return;
  long saved_night = 0;
  double saved_cpu = 0;
  if (fscanf(file, "night=%ld cpu=%lf", &saved_night, &saved_cpu) == 2 && saved_cpu >= 0) {
    night = saved_night;
    night_cpu_seconds = saved_cpu;
  }
  fclose(file);
}

static void save_state(void) {
  FILE *file = fopen(STATE_TEMP_FILE, "w");
  if (!file) return;
  fprintf(file, "night=%ld cpu=%.0f\n", night, night_cpu_seconds);
  if (fclose(file) == 0) rename(STATE_TEMP_FILE, STATE_FILE);
  night_cpu_saved = night_cpu_seconds;
}

static enum ad_scan_job job_of(const struct running_scan *scan) {
  return scan == &scans[FINISHED_SLOT] ? AD_SCAN_FINISHED_FILE : AD_SCAN_GROWING_FILE;
}

static int failed_too_often(enum ad_scan_job job, const char *recording) {
  for (int i = 0; i < FAILURE_SLOTS; i++) {
    const struct failure *failure = &failures[job][i];
    if (!strcmp(failure->recording, recording)) return failure->count >= AD_SCAN_FAILURE_LIMIT;
  }
  return 0;
}

static void note_failure(enum ad_scan_job job, const char *recording) {
  int empty = -1;
  for (int i = 0; i < FAILURE_SLOTS; i++) {
    if (!strcmp(failures[job][i].recording, recording)) {
      failures[job][i].count++;
      return;
    }
    if (empty < 0 && !failures[job][i].recording[0]) empty = i;
  }
  struct failure *failure = &failures[job][empty >= 0 ? empty : 0];
  snprintf(failure->recording, sizeof failure->recording, "%s", recording);
  failure->count = 1;
}

static int host_paths(const char *recording, char *host, char *edl) {
  const int written = snprintf(host, PATH_TEXT, "%s%s", AD_SCAN_ROOT, recording);
  if (written < 0 || written >= PATH_TEXT || recording[0] != '/') return 1;
  return ad_breaks_edl_path(host, edl, PATH_TEXT);
}

static int edl_current(const char *host, const char *edl) {
  const int64_t markers = large_file_modified(edl);
  return markers && markers >= large_file_modified(host);
}

static void clear_scan(struct running_scan *scan) {
  char output[PATH_TEXT];
  output_path(scan, output);
  unlink(output);
  memset(scan, 0, sizeof *scan);
  show_marks(scan, NULL, 0);
}

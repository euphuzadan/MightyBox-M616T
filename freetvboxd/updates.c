#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "boot_cause.h"
#include "mighty_preview.h"
#include "disk_flush.h"
#include "tvh.h"
#include "reset_now.h"
#include "update_standby.h"
#include "updates.h"
#include "game_art_pack.h"
#include "uninstall.h"
#include "chip_watchdog.h"
#include "durable_save.h"
#include "games_runner.h"
#include "media_helper.h"

#ifndef HOME_DIRECTORY
#define HOME_DIRECTORY "/root/freetvbox"
#endif
#define STATE_DIRECTORY HOME_DIRECTORY "/update"
#define PUBLIC_KEY_FILE HOME_DIRECTORY "/update-key.pub"
#define KIT_KEY_FILE HOME_DIRECTORY "/kit-key.pub"
#define UPDATE_SCRIPT HOME_DIRECTORY "/update.sh"
#define UPDATE_LOG HOME_DIRECTORY "/update.log"
#define FAILED_FILE STATE_DIRECTORY "/failed"
#define INSTALLED_FILE STATE_DIRECTORY "/installed"
#define ANNOUNCED_FILE STATE_DIRECTORY "/announced"
#define NOTICE_FILE STATE_DIRECTORY "/notice"
#define TRIAL_FILE STATE_DIRECTORY "/trial"
#define PLANNED_REBOOT_FILE STATE_DIRECTORY "/planned-reboot"
#define TRIAL_MANIFEST_FILE STATE_DIRECTORY "/trial-manifest.json"
#define TRIAL_SIGNATURE_FILE STATE_DIRECTORY "/trial-manifest.sig"
#ifndef DATA_DIRECTORY
#define DATA_DIRECTORY "/tmp/sda1/freetvbox"
#endif
#define WORK_DIRECTORY DATA_DIRECTORY "/update"
#define NEXT_DIRECTORY WORK_DIRECTORY "/next"
#define NEXT_VERSION_FILE NEXT_DIRECTORY "/version"
#define STATE_FILE WORK_DIRECTORY "/state"
#define PREVIOUS_VERSION_FILE WORK_DIRECTORY "/previous/version"
#define SPACE_MARGIN_BYTES (64LL * 1024 * 1024)
#define SOURCE_FILE DATA_DIRECTORY "/update.source"
#define ALPINE_ROOT DATA_DIRECTORY "/alpine"
#define CHROOT_INCOMING "/var/cache/freetvbox-update"
#define INCOMING_DIRECTORY ALPINE_ROOT CHROOT_INCOMING
#define MANIFEST_NAME "manifest.json"
#define SIGNATURE_NAME "manifest.sig"
#ifndef CLOCK_SYNCED_FILE
#define CLOCK_SYNCED_FILE "/tmp/freetvbox-clock-synced"
#endif
#define DEFAULT_SOURCE "https://github.com/furey/freetvbox/releases"
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"
#define CHROOT_PROGRAM "/sbin/chroot"
#define SHELL_PROGRAM "/bin/sh"
#define RM_PROGRAM "/bin/rm"
#define CP_PROGRAM "/bin/cp"
#define HOST_RESOLV_CONF "/etc/resolv.conf"
#define ALPINE_RESOLV_CONF ALPINE_ROOT "/etc/resolv.conf"
#define FIRST_CHECK_SECONDS (15 * 60)
#define CHECK_INTERVAL_SECONDS (12 * 60 * 60)
#define RETRY_SECONDS (60 * 60)
#define TICK_SECONDS 60
#define URL_TEXT 512
#define PATH_TEXT 256
#define SIGNATURE_TEXT 256
#define SMALL_FILE_LIMIT 64

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake;
static struct update_status status;
static int check_requested;
static int local_preview;
static int wake_requested;
static updates_standby_fn standby_source;
static updates_automatic_fn automatic_source;
static int64_t standby_since;
static volatile int reboot_started;
static int restart_claimed;
static enum update_notice notice_pending;

static void *update_thread(void *argument);
static void wait_for_tick(void);
static int take_check_request(void);
static int64_t run_check(int requested);
static enum update_result check(void);
static enum update_result fetch_manifest(const uint8_t key[ED25519_PUBLIC_KEY_BYTES],
  struct update_manifest *manifest);
static enum update_result download_files(const struct update_manifest *manifest);
static int reuse_installed(const struct update_file *file);
static enum update_result verify_directory(const char *directory,
  const uint8_t key[ED25519_PUBLIC_KEY_BYTES], struct update_manifest *manifest);
static int verify_file(const char *directory, const struct update_file *file);
static enum update_result stage(const struct update_manifest *manifest);
static void restore_staged(void);
static int newer_and_wanted(const char *version);
static void try_install(void);
static int install_wanted(void);
static enum update_wait decide(int forced);
static int standby_seconds(void);
static void install(const char *version);
static int begin_installing(const char *version);
static void wait_for_reboot(void);
static void end_failed_install(void);
static int download(const char *url, const char *name, long limit);
static int download_into(const char *chroot_directory, const char *url, const char *name,
  long limit);
static int build_source(char *out, size_t size);
static void name_other_source(char *out, size_t size);
static int safe_url_text(const char *text);
static int encode_plus(const char *name, char *out, size_t size);
static int run_program(char *const argv[], int detach);
static int remove_tree(const char *path);
static void share_name_servers(void);
static void share_name_servers(void) {
  char program[] = CP_PROGRAM;
  char source[] = HOST_RESOLV_CONF;
  char target[] = ALPINE_RESOLV_CONF;
  char *const argv[] = {program, source, target, NULL};
  run_program(argv, 0);
}

static int read_public_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]);
static int read_key_file(const char *path, uint8_t key[ED25519_PUBLIC_KEY_BYTES]);
static int clock_synced(void);
static char *read_file(const char *path, size_t limit, size_t *size);
static void read_line(const char *path, char *out, size_t size);
static int write_text(const char *path, const char *text);
static void load_state(void);
static void save_state(void);
static int restart_expected(void);
static int script_started_reboot(int failed);
static void set_phase(enum update_phase phase, const char *available);
static void finish_check(enum update_result result, int counted);
static void publish(void);
static void note_ready(int ready);
static void load_announcement(void);
static const char *self_check_name(enum update_self_check check);
static void run_self_check(void);
static int program_installed(const struct update_manifest *manifest, const char *name,
  const char *own_sha256);
static int enough_space(const struct update_manifest *manifest);
static void revert(void);
static void end_revert(void);
static int try_revert(void);
static int64_t monotonic_seconds(void);
static const char *phase_name(enum update_phase phase);
static const char *result_name(enum update_result result);
static const char *wait_name(enum update_wait wait);

void updates_start(const char *current_version, updates_standby_fn standing_by,
  updates_automatic_fn automatic) {
  pthread_condattr_t attributes;
  pthread_condattr_init(&attributes);
  pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
  pthread_cond_init(&wake, &attributes);
  pthread_condattr_destroy(&attributes);
  standby_source = standing_by;
  automatic_source = automatic;
  update_standby_start(standing_by, restart_expected);
  pthread_mutex_lock(&lock);
  snprintf(status.current, sizeof status.current, "%s", current_version);
  local_preview = mighty_preview(current_version);
  status.automatic = !local_preview;
  name_other_source(status.source, sizeof status.source);
  load_state();
  read_line(FAILED_FILE, status.failed, sizeof status.failed);
  load_announcement();
  read_line(PREVIOUS_VERSION_FILE, status.previous, sizeof status.previous);
  run_self_check();
  publish();
  pthread_mutex_unlock(&lock);
  pthread_t thread;
  if (pthread_create(&thread, NULL, update_thread, NULL) == 0) pthread_detach(thread);
}

void updates_copy(struct update_status *out) {
  pthread_mutex_lock(&lock);
  *out = status;
  pthread_mutex_unlock(&lock);
}

void updates_check_now(void) {
  pthread_mutex_lock(&lock);
  check_requested = 1;
  wake_requested = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&lock);
}

void updates_install_now(void) {
  pthread_mutex_lock(&lock);
  if (!local_preview && status.phase == UPDATE_PHASE_READY) {
    status.install_requested = 1;
    publish();
  }
  wake_requested = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&lock);
}

enum update_revert updates_revert_now(void) {
  pthread_mutex_lock(&lock);
  const enum update_revert answer = update_window_revert(status.previous[0] != 0,
    status.phase == UPDATE_PHASE_INSTALLING);
  if (answer == UPDATE_REVERT_STARTED) {
    status.revert_requested = 1;
    publish();
  }
  wake_requested = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&lock);
  return answer;
}

void updates_wake(void) {
  pthread_mutex_lock(&lock);
  wake_requested = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&lock);
}

void updates_describe_json(char *out, size_t size) {
  struct update_status copy;
  updates_copy(&copy);
  snprintf(out, size,
    "{\"automatic\":%s,\"state\":\"%s\",\"result\":\"%s\",\"waiting\":\"%s\","
    "\"install_requested\":%s,\"current\":\"%s\",\"available\":\"%s\",\"failed\":\"%s\","
    "\"previous\":\"%s\",\"self_check\":\"%s\",\"last_check\":%lld}",
    copy.automatic ? "true" : "false", phase_name(copy.phase), result_name(copy.result),
    wait_name(copy.waiting), copy.install_requested ? "true" : "false", copy.current,
    copy.available, copy.failed, copy.previous, self_check_name(copy.self_check),
    (long long)copy.last_check);
}

int updates_installing(void) {
  pthread_mutex_lock(&lock);
  const int installing = status.phase == UPDATE_PHASE_INSTALLING;
  pthread_mutex_unlock(&lock);
  return installing;
}

int updates_take_notice(enum update_notice *notice, char *version, size_t size) {
  pthread_mutex_lock(&lock);
  *notice = notice_pending;
  notice_pending = UPDATE_NOTICE_NONE;
  snprintf(version, size, "%s", status.current);
  pthread_mutex_unlock(&lock);
  if (*notice == UPDATE_NOTICE_INSTALLED) write_text(ANNOUNCED_FILE, version);
  if (*notice == UPDATE_NOTICE_ROLLED_BACK || *notice == UPDATE_NOTICE_REVERTED) {
    unlink(NOTICE_FILE);
  }
  return *notice != UPDATE_NOTICE_NONE;
}

int updates_prompt_due(void) {
  pthread_mutex_lock(&lock);
  const int due = status.phase == UPDATE_PHASE_READY && status.automatic &&
    !status.install_requested && update_version_valid(status.current) &&
    update_window_prompt_due(status.ready_since, status.snooze_until, time(NULL));
  pthread_mutex_unlock(&lock);
  return due && clock_synced();
}

void updates_snooze_prompt(void) {
  pthread_mutex_lock(&lock);
  status.snooze_until = time(NULL) + UPDATE_PROMPT_SNOOZE_SECONDS;
  save_state();
  publish();
  pthread_mutex_unlock(&lock);
}

static void *update_thread(void *argument) {
  (void)argument;
  if (!local_preview) restore_staged();
  pthread_mutex_lock(&lock);
  note_ready(status.phase == UPDATE_PHASE_READY);
  pthread_mutex_unlock(&lock);
  int64_t next_check = monotonic_seconds() + FIRST_CHECK_SECONDS;
  for (;;) {
    wait_for_tick();
    const int requested = take_check_request();
    const int automatic = !local_preview && (!automatic_source || automatic_source());
    pthread_mutex_lock(&lock);
    status.automatic = automatic;
    pthread_mutex_unlock(&lock);
    const int due = automatic && monotonic_seconds() >= next_check;
    if (requested || due) next_check = monotonic_seconds() + run_check(requested);
    try_install();
    update_standby_sync();
  }
  return NULL;
}

static void wait_for_tick(void) {
  struct timespec until;
  clock_gettime(CLOCK_MONOTONIC, &until);
  until.tv_sec += TICK_SECONDS;
  pthread_mutex_lock(&lock);
  while (!wake_requested) {
    if (pthread_cond_timedwait(&wake, &lock, &until) == ETIMEDOUT) break;
  }
  wake_requested = 0;
  pthread_mutex_unlock(&lock);
}

static int take_check_request(void) {
  pthread_mutex_lock(&lock);
  const int requested = check_requested;
  check_requested = 0;
  pthread_mutex_unlock(&lock);
  return requested;
}

static int64_t run_check(int requested) {
  pthread_mutex_lock(&lock);
  const enum update_phase phase = status.phase;
  pthread_mutex_unlock(&lock);
  if (phase == UPDATE_PHASE_INSTALLING) return CHECK_INTERVAL_SECONDS;
  set_phase(UPDATE_PHASE_CHECKING, NULL);
  const enum update_result result = check();
  printf("FREETVBOXD UPDATE CHECK REQUESTED=%d RESULT=%s\n", requested, result_name(result));
  if (result == UPDATE_RESULT_CURRENT || result == UPDATE_RESULT_NONE) return CHECK_INTERVAL_SECONDS;
  return result == UPDATE_RESULT_NO_CLOCK ? TICK_SECONDS * 5 : RETRY_SECONDS;
}

static enum update_result check(void) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  if (local_preview || read_public_key(key)) {
    finish_check(UPDATE_RESULT_NO_KEY, 0);
    return UPDATE_RESULT_NO_KEY;
  }
  if (!clock_synced()) {
    finish_check(UPDATE_RESULT_NO_CLOCK, 0);
    return UPDATE_RESULT_NO_CLOCK;
  }
  struct update_manifest manifest;
  enum update_result result = fetch_manifest(key, &manifest);
  if (result == UPDATE_RESULT_NONE && !newer_and_wanted(manifest.version)) {
    result = UPDATE_RESULT_CURRENT;
  }
  if (result != UPDATE_RESULT_NONE) {
    finish_check(result, result != UPDATE_RESULT_DISK);
    return result;
  }
  char staged[UPDATE_VERSION_TEXT] = "";
  read_line(NEXT_VERSION_FILE, staged, sizeof staged);
  if (strcmp(staged, manifest.version) && !enough_space(&manifest)) {
    finish_check(UPDATE_RESULT_DISK, 1);
    return UPDATE_RESULT_DISK;
  }
  if (strcmp(staged, manifest.version)) {
    set_phase(UPDATE_PHASE_DOWNLOADING, manifest.version);
    result = download_files(&manifest);
    struct update_manifest verified;
    if (result == UPDATE_RESULT_NONE) result = verify_directory(INCOMING_DIRECTORY, key, &verified);
    if (result == UPDATE_RESULT_NONE && strcmp(verified.version, manifest.version)) {
      result = UPDATE_RESULT_REJECTED;
    }
    if (result == UPDATE_RESULT_NONE) result = stage(&manifest);
  }
  if (result != UPDATE_RESULT_NONE) {
    finish_check(result, 1);
    return result;
  }
  if (game_art_pack_prefetch(manifest.game_art)) {
    printf("FREETVBOXD UPDATE GAME ART NOT READY=%s\n", manifest.game_art);
  }
  finish_check(UPDATE_RESULT_NONE, 1);
  return UPDATE_RESULT_NONE;
}

static enum update_result fetch_manifest(const uint8_t key[ED25519_PUBLIC_KEY_BYTES],
  struct update_manifest *manifest) {
  char source[URL_TEXT];
  if (build_source(source, sizeof source)) return UPDATE_RESULT_REJECTED;
  if (remove_tree(INCOMING_DIRECTORY) || mkdir(INCOMING_DIRECTORY, 0755)) {
    return UPDATE_RESULT_DISK;
  }
  share_name_servers();
  char url[URL_TEXT];
  snprintf(url, sizeof url, "%s/latest/download/%s", source, MANIFEST_NAME);
  if (download(url, MANIFEST_NAME, UPDATE_MANIFEST_BYTES_LIMIT)) return UPDATE_RESULT_UNREACHABLE;
  snprintf(url, sizeof url, "%s/latest/download/%s", source, SIGNATURE_NAME);
  if (download(url, SIGNATURE_NAME, SIGNATURE_TEXT)) return UPDATE_RESULT_UNREACHABLE;
  size_t size;
  char *text = read_file(INCOMING_DIRECTORY "/" MANIFEST_NAME, UPDATE_MANIFEST_BYTES_LIMIT, &size);
  char *signature = read_file(INCOMING_DIRECTORY "/" SIGNATURE_NAME, SIGNATURE_TEXT, NULL);
  const enum update_manifest_result read = text && signature
    ? update_manifest_read(text, size, signature, key, manifest)
    : UPDATE_MANIFEST_BAD_FORMAT;
  free(text);
  free(signature);
  if (read != UPDATE_MANIFEST_OK) printf("FREETVBOXD UPDATE MANIFEST REJECTED=%d\n", read);
  return read == UPDATE_MANIFEST_OK ? UPDATE_RESULT_NONE : UPDATE_RESULT_REJECTED;
}

static enum update_result download_files(const struct update_manifest *manifest) {
  char source[URL_TEXT];
  if (build_source(source, sizeof source)) return UPDATE_RESULT_REJECTED;
  for (int i = 0; i < manifest->file_count; i++) {
    const struct update_file *file = &manifest->files[i];
    if (!reuse_installed(file)) continue;
    char url[URL_TEXT];
    snprintf(url, sizeof url, "%s/download/%s/%s", source, manifest->tag, file->name);
    if (download(url, file->name, file->bytes)) return UPDATE_RESULT_UNREACHABLE;
  }
  return UPDATE_RESULT_NONE;
}

static int reuse_installed(const struct update_file *file) {
  char installed[PATH_TEXT];
  char incoming[PATH_TEXT];
  snprintf(installed, sizeof installed, "%s/%s", DATA_DIRECTORY, file->name);
  snprintf(incoming, sizeof incoming, "%s/%s", INCOMING_DIRECTORY, file->name);
  if (!games_runner_matches(installed, file->sha256)) return -1;
  if (games_runner_copy(installed, incoming)) return -1;
  printf("FREETVBOXD UPDATE FILE UNCHANGED=%s\n", file->name);
  return 0;
}

static enum update_result verify_directory(const char *directory,
  const uint8_t key[ED25519_PUBLIC_KEY_BYTES], struct update_manifest *manifest) {
  char path[PATH_TEXT];
  size_t size;
  snprintf(path, sizeof path, "%s/%s", directory, MANIFEST_NAME);
  char *text = read_file(path, UPDATE_MANIFEST_BYTES_LIMIT, &size);
  snprintf(path, sizeof path, "%s/%s", directory, SIGNATURE_NAME);
  char *signature = read_file(path, SIGNATURE_TEXT, NULL);
  const enum update_manifest_result read = text && signature
    ? update_manifest_read(text, size, signature, key, manifest)
    : UPDATE_MANIFEST_BAD_FORMAT;
  free(text);
  free(signature);
  if (read != UPDATE_MANIFEST_OK) return UPDATE_RESULT_REJECTED;
  for (int i = 0; i < manifest->file_count; i++) {
    if (verify_file(directory, &manifest->files[i])) {
      printf("FREETVBOXD UPDATE FILE REJECTED=%s\n", manifest->files[i].name);
      return UPDATE_RESULT_REJECTED;
    }
  }
  return UPDATE_RESULT_NONE;
}

static int verify_file(const char *directory, const struct update_file *file) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", directory, file->name);
  char digest[2 * SHA256_BYTES + 1];
  long bytes = 0;
  if (sha256_file_hex(path, digest, &bytes)) return -1;
  if (bytes != file->bytes || strcmp(digest, file->sha256)) return -1;
  return chmod(path, 0755);
}

static enum update_result stage(const struct update_manifest *manifest) {
  mkdir(WORK_DIRECTORY, 0755);
  if (remove_tree(NEXT_DIRECTORY)) return UPDATE_RESULT_DISK;
  if (rename(INCOMING_DIRECTORY, NEXT_DIRECTORY)) return UPDATE_RESULT_DISK;
  if (write_text(NEXT_VERSION_FILE, manifest->version)) return UPDATE_RESULT_DISK;
  disk_flush(NEXT_VERSION_FILE);
  return UPDATE_RESULT_NONE;
}

static void restore_staged(void) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  char staged[UPDATE_VERSION_TEXT] = "";
  read_line(NEXT_VERSION_FILE, staged, sizeof staged);
  if (!staged[0]) {
    game_art_pack_keep_waiting("");
    return;
  }
  struct update_manifest manifest;
  const int usable = !read_public_key(key) && newer_and_wanted(staged) &&
    verify_directory(NEXT_DIRECTORY, key, &manifest) == UPDATE_RESULT_NONE &&
    !strcmp(manifest.version, staged);
  game_art_pack_keep_waiting(usable ? manifest.game_art : "");
  if (!usable) {
    remove_tree(NEXT_DIRECTORY);
    return;
  }
  pthread_mutex_lock(&lock);
  status.phase = UPDATE_PHASE_READY;
  snprintf(status.available, sizeof status.available, "%s", staged);
  note_ready(1);
  publish();
  pthread_mutex_unlock(&lock);
}

static int newer_and_wanted(const char *version) {
  pthread_mutex_lock(&lock);
  const int newer = !local_preview && update_version_newer(version, status.current);
  const int failed_before = !strcmp(version, status.failed);
  pthread_mutex_unlock(&lock);
  return newer && !failed_before;
}

static void try_install(void) {
  if (standby_source && !standby_source()) standby_since = 0;
  else if (!standby_since) standby_since = monotonic_seconds();
  if (try_revert()) return;
  pthread_mutex_lock(&lock);
  const int ready = status.phase == UPDATE_PHASE_READY;
  const int forced = status.install_requested;
  char version[UPDATE_VERSION_TEXT];
  snprintf(version, sizeof version, "%s", status.available);
  pthread_mutex_unlock(&lock);
  if (!ready || !install_wanted()) return;
  const enum update_wait wait = decide(forced);
  pthread_mutex_lock(&lock);
  if (status.waiting != wait) {
    status.waiting = wait;
    publish();
  }
  pthread_mutex_unlock(&lock);
  if (wait == UPDATE_GO) install(version);
}

static int try_revert(void) {
  pthread_mutex_lock(&lock);
  const int wanted = status.revert_requested;
  pthread_mutex_unlock(&lock);
  if (!wanted) return 0;
  const enum update_wait wait = decide(1);
  pthread_mutex_lock(&lock);
  if (status.waiting != wait) {
    status.waiting = wait;
    publish();
  }
  pthread_mutex_unlock(&lock);
  if (wait == UPDATE_GO) revert();
  return 1;
}

static void revert(void) {
  if (uninstall_requested()) {
    printf("FREETVBOXD UPDATE GO BACK SKIPPED UNINSTALL_WAITING\n");
    return;
  }
  pthread_mutex_lock(&lock);
  if (restart_claimed) {
    pthread_mutex_unlock(&lock);
    printf("FREETVBOXD UPDATE GO BACK SKIPPED RESTARTING\n");
    return;
  }
  char current[UPDATE_VERSION_TEXT];
  snprintf(current, sizeof current, "%s", status.current);
  status.phase = UPDATE_PHASE_INSTALLING;
  status.reverting = 1;
  snprintf(status.available, sizeof status.available, "%s", status.previous);
  publish();
  pthread_mutex_unlock(&lock);
  if (reset_now_waiting()) {
    printf("FREETVBOXD UPDATE GO BACK SKIPPED RESET_WAITING\n");
    end_revert();
    return;
  }
  update_standby_sync();
  printf("FREETVBOXD UPDATE GOING BACK FROM=%s\n", current);
  char script[] = UPDATE_SCRIPT;
  char shell[] = SHELL_PROGRAM;
  char command[] = "revert";
  durable_save_flush();
  boot_cause_before_clean_reboot();
  chip_watchdog_stop("go-back");
  char *const argv[] = {shell, script, command, current, NULL};
  const int failed = access(UPDATE_SCRIPT, R_OK) || run_program(argv, 1);
  printf("FREETVBOXD UPDATE GO BACK RETURNED=%d\n", failed);
  if (failed) chip_watchdog_resume();
  reboot_started = script_started_reboot(failed);
  if (reboot_started) wait_for_reboot();
  else end_revert();
}

static void end_revert(void) {
  pthread_mutex_lock(&lock);
  status.phase = UPDATE_PHASE_IDLE;
  status.reverting = 0;
  status.revert_requested = 0;
  status.available[0] = 0;
  read_line(PREVIOUS_VERSION_FILE, status.previous, sizeof status.previous);
  publish();
  pthread_mutex_unlock(&lock);
  update_standby_sync();
}

static int install_wanted(void) {
  pthread_mutex_lock(&lock);
  const int wanted = status.install_requested ||
    (status.automatic && update_version_valid(status.current));
  pthread_mutex_unlock(&lock);
  return wanted;
}

static enum update_wait decide(int forced) {
  struct update_window_input input = {0};
  input.clock_synced = clock_synced();
  input.now = time(NULL);
  input.forced = forced;
  input.reset_waiting = reset_now_waiting();
  input.standby_seconds = standby_seconds();
  const time_t now = (time_t)input.now;
  struct tm local;
  localtime_r(&now, &local);
  input.local_hour = local.tm_hour;
  if (input.reset_waiting || !input.clock_synced) return update_window_decide(&input);
  cJSON *upcoming = tvh_get_json(UPCOMING_PATH);
  input.tvheadend_answered = upcoming != NULL;
  struct update_recordings recordings;
  update_window_read_upcoming(upcoming, input.now, &recordings);
  cJSON_Delete(upcoming);
  input.recording_now = recordings.recording_now;
  input.next_start = recordings.next_start;
  return update_window_decide(&input);
}

static int standby_seconds(void) {
  if (!standby_since) return -1;
  return (int)(monotonic_seconds() - standby_since);
}

static void install(const char *version) {
  if (uninstall_requested()) {
    printf("FREETVBOXD UPDATE NOT INSTALLED=%s UNINSTALL_WAITING\n", version);
    return;
  }
  if (!begin_installing(version)) {
    printf("FREETVBOXD UPDATE NOT INSTALLED=%s RESTARTING\n", version);
    return;
  }
  if (reset_now_waiting()) {
    printf("FREETVBOXD UPDATE NOT INSTALLED=%s RESET_WAITING\n", version);
    set_phase(UPDATE_PHASE_READY, version);
    return;
  }
  update_standby_sync();
  printf("FREETVBOXD UPDATE INSTALLING=%s\n", version);
  char script[] = UPDATE_SCRIPT;
  char shell[] = SHELL_PROGRAM;
  char apply[] = "apply";
  char target[UPDATE_VERSION_TEXT];
  snprintf(target, sizeof target, "%s", version);
  char current[UPDATE_VERSION_TEXT];
  pthread_mutex_lock(&lock);
  snprintf(current, sizeof current, "%s", status.current);
  pthread_mutex_unlock(&lock);
  durable_save_flush();
  boot_cause_before_clean_reboot();
  chip_watchdog_stop("update");
  char *const argv[] = {shell, script, apply, target, current, NULL};
  const int placed = !games_runner_place(DATA_DIRECTORY, NEXT_DIRECTORY, games_runner_sha256) &&
    !paired_program_place(MEDIA_HELPER_NAME, DATA_DIRECTORY, NEXT_DIRECTORY, media_helper_sha256);
  if (!placed) printf("FREETVBOXD UPDATE PROGRAMS NOT PLACED\n");
  const int failed = !placed || access(UPDATE_SCRIPT, R_OK) || run_program(argv, 1);
  printf("FREETVBOXD UPDATE INSTALL RETURNED=%d\n", failed);
  if (failed) chip_watchdog_resume();
  reboot_started = script_started_reboot(failed);
  if (reboot_started) wait_for_reboot();
  else end_failed_install();
  remove_tree(NEXT_DIRECTORY);
}

static int begin_installing(const char *version) {
  pthread_mutex_lock(&lock);
  const int free_to_install = !restart_claimed;
  if (free_to_install) {
    status.phase = UPDATE_PHASE_INSTALLING;
    snprintf(status.available, sizeof status.available, "%s", version);
    publish();
  }
  pthread_mutex_unlock(&lock);
  return free_to_install;
}

static void wait_for_reboot(void) {
  pthread_mutex_lock(&lock);
  status.install_requested = 0;
  status.revert_requested = 0;
  publish();
  pthread_mutex_unlock(&lock);
  update_standby_sync();
}

static void end_failed_install(void) {
  pthread_mutex_lock(&lock);
  read_line(FAILED_FILE, status.failed, sizeof status.failed);
  status.phase = UPDATE_PHASE_IDLE;
  status.install_requested = 0;
  status.result = UPDATE_RESULT_INSTALL_FAILED;
  status.available[0] = 0;
  note_ready(0);
  publish();
  pthread_mutex_unlock(&lock);
  update_standby_sync();
}

void updates_share_name_servers(void) {
  share_name_servers();
}

int updates_fetch_release_file(const char *chroot_directory, const char *tag, const char *name,
  long limit) {
  char source[URL_TEXT];
  char encoded[PATH_TEXT];
  if (build_source(source, sizeof source) || !safe_url_text(tag) ||
    encode_plus(name, encoded, sizeof encoded) || !safe_url_text(encoded)) return -1;
  share_name_servers();
  char url[URL_TEXT];
  snprintf(url, sizeof url, "%s/download/%s/%s", source, tag, encoded);
  return download_into(chroot_directory, url, name, limit);
}

int updates_read_kit_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]) {
  return read_public_key(key) ? read_key_file(KIT_KEY_FILE, key) : 0;
}

int updates_clock_synced(void) {
  return clock_synced();
}

static int download(const char *url, const char *name, long limit) {
  return download_into(CHROOT_INCOMING, url, name, limit);
}

static int download_into(const char *chroot_directory, const char *url, const char *name,
  long limit) {
  char output[PATH_TEXT];
  snprintf(output, sizeof output, "%s/%s", chroot_directory, name);
  char size[24];
  snprintf(size, sizeof size, "%ld", limit);
  char url_copy[URL_TEXT];
  snprintf(url_copy, sizeof url_copy, "%s", url);
  char chroot_program[] = CHROOT_PROGRAM;
  char root[] = ALPINE_ROOT;
  char curl[] = "/usr/bin/curl";
  char quiet[] = "-fsSL";
  char protocols_flag[] = "--proto";
  char protocols[] = "=https,http";
  char connect_flag[] = "--connect-timeout";
  char connect_seconds[] = "20";
  char time_flag[] = "--max-time";
  char time_seconds[] = "900";
  char retry_flag[] = "--retry";
  char retries[] = "2";
  char size_flag[] = "--max-filesize";
  char output_flag[] = "-o";
  char *const argv[] = {
    chroot_program, root, curl, quiet, protocols_flag, protocols, connect_flag, connect_seconds,
    time_flag, time_seconds, retry_flag, retries, size_flag, size, output_flag, output, url_copy,
    NULL,
  };
  return run_program(argv, 0);
}

static int build_source(char *out, size_t size) {
  char configured[URL_TEXT] = "";
  read_line(SOURCE_FILE, configured, sizeof configured);
  snprintf(out, size, "%s", configured[0] ? configured : DEFAULT_SOURCE);
  size_t length = strlen(out);
  while (length && out[length - 1] == '/') out[--length] = 0;
  const int known_scheme = !strncmp(out, "https://", 8) || !strncmp(out, "http://", 7);
  return known_scheme && safe_url_text(out) ? 0 : -1;
}

static void name_other_source(char *out, size_t size) {
  static const char ending[] = "/releases";
  const size_t ending_length = sizeof ending - 1;
  char source[URL_TEXT];
  out[0] = 0;
  if (build_source(source, sizeof source) || !strcmp(source, DEFAULT_SOURCE)) return;
  const size_t length = strlen(source);
  if (length > ending_length && !strcmp(source + length - ending_length, ending)) {
    source[length - ending_length] = 0;
  }
  snprintf(out, size, "%s", strstr(source, "://") + 3);
}

static int encode_plus(const char *name, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = name; *at; at++) {
    const char *piece = *at == '+' ? "%2B" : NULL;
    const size_t length = piece ? 3 : 1;
    if (used + length >= size) return -1;
    if (piece) memcpy(out + used, piece, length);
    else out[used] = *at;
    used += length;
  }
  out[used] = 0;
  return 0;
}

static int safe_url_text(const char *text) {
  for (const char *at = text; *at; at++) {
    const int plain = (*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') ||
      (*at >= '0' && *at <= '9');
    if (!plain && !strchr(":/._~-%", *at)) return 0;
  }
  return 1;
}

static int run_program(char *const argv[], int detach) {
  const pid_t child = fork();
  if (child < 0) return -1;
  if (child == 0) {
    if (detach) setsid();
    const int input = open("/dev/null", O_RDONLY);
    const int log = detach
      ? open("/dev/null", O_WRONLY)
      : open(UPDATE_LOG, O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (input >= 0) dup2(input, 0);
    if (log >= 0) {
      dup2(log, 1);
      dup2(log, 2);
    }
    char *const environment[] = {"PATH=/sbin:/usr/sbin:/bin:/usr/bin", "HOME=/root", NULL};
    execve(argv[0], argv, environment);
    _exit(127);
  }
  int child_status;
  while (waitpid(child, &child_status, 0) < 0) {
    if (errno != EINTR) return -1;
  }
  return WIFEXITED(child_status) ? WEXITSTATUS(child_status) : -1;
}

static int remove_tree(const char *path) {
  char program[] = RM_PROGRAM;
  char flags[] = "-rf";
  char target[PATH_TEXT];
  snprintf(target, sizeof target, "%s", path);
  char *const argv[] = {program, flags, target, NULL};
  return run_program(argv, 0);
}

static int read_public_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]) {
  return read_key_file(PUBLIC_KEY_FILE, key);
}

static int read_key_file(const char *path, uint8_t key[ED25519_PUBLIC_KEY_BYTES]) {
  char *text = read_file(path, SMALL_FILE_LIMIT * 2, NULL);
  const int failed = !text || update_parse_hex(text, key, ED25519_PUBLIC_KEY_BYTES);
  free(text);
  return failed ? -1 : 0;
}

static int clock_synced(void) {
  return access(CLOCK_SYNCED_FILE, F_OK) == 0;
}

static char *read_file(const char *path, size_t limit, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char *text = malloc(limit + 2);
  if (!text) {
    fclose(file);
    return NULL;
  }
  const size_t used = fread(text, 1, limit + 1, file);
  fclose(file);
  if (used > limit) {
    free(text);
    return NULL;
  }
  text[used] = 0;
  if (size) *size = used;
  return text;
}

static void read_line(const char *path, char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  out[strcspn(out, "\r\n")] = 0;
}

static int write_text(const char *path, const char *text) {
  char temporary[PATH_TEXT];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "w");
  if (!file) return -1;
  fprintf(file, "%s\n", text);
  const int failed = fflush(file) || fsync(fileno(file));
  if (fclose(file) || failed) return -1;
  return rename(temporary, path);
}

static void load_state(void) {
  FILE *file = fopen(STATE_FILE, "r");
  if (!file) return;
  char key[24];
  long long value;
  while (fscanf(file, "%23[^=]=%lld\n", key, &value) == 2) {
    if (!strcmp(key, "last_check")) status.last_check = value;
    if (!strcmp(key, "ready_since")) status.ready_since = value;
    if (!strcmp(key, "snooze_until")) status.snooze_until = value;
    const int known = value >= UPDATE_RESULT_NONE && value <= UPDATE_RESULT_INSTALL_FAILED;
    if (!strcmp(key, "result")) status.result = known ? (enum update_result)value : UPDATE_RESULT_NONE;
  }
  fclose(file);
}

static void save_state(void) {
  mkdir(WORK_DIRECTORY, 0755);
  char text[160];
  snprintf(text, sizeof text, "last_check=%lld\nresult=%d\nready_since=%lld\nsnooze_until=%lld",
    (long long)status.last_check, (int)status.result, (long long)status.ready_since,
    (long long)status.snooze_until);
  write_text(STATE_FILE, text);
}

static void note_ready(int ready) {
  if (!ready) {
    status.ready_since = 0;
    status.snooze_until = 0;
    return;
  }
  if (!status.ready_since && clock_synced()) status.ready_since = time(NULL);
}

static void load_announcement(void) {
  char notice[24] = "";
  read_line(NOTICE_FILE, notice, sizeof notice);
  if (!strcmp(notice, "rolled-back")) {
    notice_pending = UPDATE_NOTICE_ROLLED_BACK;
    status.rolled_back = 1;
    return;
  }
  if (!strcmp(notice, "reverted")) {
    notice_pending = UPDATE_NOTICE_REVERTED;
    return;
  }
  char installed[UPDATE_VERSION_TEXT] = "";
  char announced[UPDATE_VERSION_TEXT] = "";
  read_line(INSTALLED_FILE, installed, sizeof installed);
  read_line(ANNOUNCED_FILE, announced, sizeof announced);
  const int fresh = installed[0] && !strcmp(installed, status.current) &&
    strcmp(installed, announced);
  if (fresh) notice_pending = UPDATE_NOTICE_INSTALLED;
}

static void run_self_check(void) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  size_t size = 0;
  char *text = read_file(TRIAL_MANIFEST_FILE, UPDATE_MANIFEST_BYTES_LIMIT, &size);
  char *signature = read_file(TRIAL_SIGNATURE_FILE, SIGNATURE_TEXT, NULL);
  struct update_manifest manifest;
  if (!text) status.self_check = UPDATE_SELF_CHECK_NONE;
  else if (signature && !read_public_key(key) &&
    update_manifest_read(text, size, signature, key, &manifest) == UPDATE_MANIFEST_OK &&
    !strcmp(manifest.version, status.current) &&
    program_installed(&manifest, GAMES_RUNNER_NAME, games_runner_sha256)) {
    status.self_check = UPDATE_SELF_CHECK_OK;
  }
  else status.self_check = UPDATE_SELF_CHECK_FAILED;
  free(text);
  free(signature);
  printf("FREETVBOXD UPDATE SELF_CHECK=%s\n", self_check_name(status.self_check));
}

static int program_installed(const struct update_manifest *manifest, const char *name,
  const char *own_sha256) {
  char chosen[PATH_TEXT];
  if (own_sha256[0] && paired_program_choose(name, DATA_DIRECTORY, own_sha256, chosen,
    sizeof chosen) != GAMES_RUNNER_CHOSEN) return 0;
  for (int i = 0; i < manifest->file_count; i++) {
    const struct update_file *file = &manifest->files[i];
    if (strcmp(file->name, name)) continue;
    char installed[PATH_TEXT];
    snprintf(installed, sizeof installed, "%s/%s", DATA_DIRECTORY, name);
    const int own = !own_sha256[0] || !strcmp(own_sha256, file->sha256);
    return own && games_runner_matches(installed, file->sha256);
  }
  return 1;
}

static int enough_space(const struct update_manifest *manifest) {
  struct statvfs disk;
  if (statvfs(DATA_DIRECTORY, &disk)) return 0;
  long long needed = SPACE_MARGIN_BYTES;
  for (int i = 0; i < manifest->file_count; i++) needed += 3LL * manifest->files[i].bytes;
  return (long long)disk.f_bavail * (long long)disk.f_frsize >= needed;
}

int updates_quiet_for_restart(void) {
  return !updates_installing() && !updates_restart_expected() && decide(1) == UPDATE_GO;
}

int updates_claim_restart(void) {
  pthread_mutex_lock(&lock);
  const int claimed = status.phase != UPDATE_PHASE_INSTALLING && !reboot_started;
  if (claimed) restart_claimed = 1;
  pthread_mutex_unlock(&lock);
  return claimed;
}

int updates_restart_expected(void) {
  return restart_expected();
}

static int restart_expected(void) {
  return updates_installing() || reboot_started || access(TRIAL_FILE, F_OK) == 0;
}

static int script_started_reboot(int failed) {
  return !failed || access(PLANNED_REBOOT_FILE, F_OK) == 0;
}

static void set_phase(enum update_phase phase, const char *available) {
  pthread_mutex_lock(&lock);
  status.phase = phase;
  if (available) snprintf(status.available, sizeof status.available, "%s", available);
  publish();
  pthread_mutex_unlock(&lock);
}

static void finish_check(enum update_result result, int counted) {
  char staged[UPDATE_VERSION_TEXT] = "";
  read_line(NEXT_VERSION_FILE, staged, sizeof staged);
  const int ready = staged[0] && newer_and_wanted(staged);
  pthread_mutex_lock(&lock);
  status.phase = ready ? UPDATE_PHASE_READY : UPDATE_PHASE_IDLE;
  snprintf(status.available, sizeof status.available, "%s", ready ? staged : "");
  note_ready(ready);
  status.result = result;
  if (counted) status.last_check = time(NULL);
  save_state();
  publish();
  pthread_mutex_unlock(&lock);
}

static void publish(void) {
  status.generation++;
}

static int64_t monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec;
}

static const char *phase_name(enum update_phase phase) {
  static const char *const names[] = {"idle", "checking", "downloading", "ready", "installing"};
  return names[phase];
}

static const char *result_name(enum update_result result) {
  static const char *const names[] = {
    "none", "current", "unreachable", "rejected", "no-key", "no-clock", "disk", "install-failed",
  };
  return names[result];
}

static const char *self_check_name(enum update_self_check check) {
  static const char *const names[] = {"none", "ok", "failed"};
  return names[check];
}

static const char *wait_name(enum update_wait wait) {
  static const char *const names[] = {"none", "clock", "tvheadend", "recording", "due", "in-use"};
  return names[wait];
}

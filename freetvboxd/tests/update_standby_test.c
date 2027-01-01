#ifdef __APPLE__
#define pthread_condattr_setclock(attributes, clock) 0
#endif
#define UPDATE_RESUME_STANDBY_FILE "data/standby.resume"
#define HOME_DIRECTORY "home"
#define DATA_DIRECTORY "data"
#define CLOCK_SYNCED_FILE "data/clock-synced"
#include "updates.c"
#include "update_standby.c"

#pragma GCC diagnostic ignored "-Wunused-variable"
#include "update_fixtures.h"

const char games_runner_sha256[] = "";
const char media_helper_sha256[] = "";

static int failures;
static int standing;
static int standing_after_start;
static int runner_failed;
static char waiting_art[UPDATE_TAG_TEXT] = "not told";

static void test_update_in_standby_keeps_the_marker(void);
static void test_go_back_in_standby_keeps_the_marker(void);
static void test_marker_is_there_while_the_script_runs(void);
static void test_failed_script_removes_the_marker(void);
static void test_failed_games_runner_removes_the_marker(void);
static void test_script_stopped_by_the_reboot_keeps_the_marker(void);
static void test_awake_box_gets_no_marker(void);
static void test_wake_during_the_update_removes_the_marker(void);
static void test_standby_during_the_update_adds_the_marker(void);
static void test_marker_waits_for_the_first_standby_of_the_boot(void);
static void test_trial_keeps_the_marker_until_it_ends(void);
static void test_wake_during_the_trial_removes_the_marker(void);
static void test_installing_state_stays_until_the_reboot(void);
static void test_go_back_runs_once_and_stays_installing(void);
static void test_stopped_script_keeps_the_installing_state(void);
static void test_failed_install_is_reported(void);
static void test_other_restart_in_standby_keeps_the_marker(void);
static void test_own_version_name_gets_the_next_release(void);
static void test_local_preview(void);
static void test_own_version_name_waits_for_a_yes(void);
static void test_other_source_is_named(void);
static void test_kit_key_never_opens_updates(void);
static void test_waiting_update_keeps_its_art(void);
static void run_alone(void (*test)(void));
static void begin(int standing_by, const char *script);
static void set_standing(int standing_by);
static int is_standing(void);
static int marker(void);
static void put(const char *path, const char *text);
static void expect_state(const char *part, const char *what);
static void expect(int condition, const char *what);

int main(void) {
  run_alone(test_update_in_standby_keeps_the_marker);
  run_alone(test_go_back_in_standby_keeps_the_marker);
  run_alone(test_marker_is_there_while_the_script_runs);
  run_alone(test_failed_script_removes_the_marker);
  run_alone(test_failed_games_runner_removes_the_marker);
  run_alone(test_script_stopped_by_the_reboot_keeps_the_marker);
  run_alone(test_awake_box_gets_no_marker);
  run_alone(test_wake_during_the_update_removes_the_marker);
  run_alone(test_standby_during_the_update_adds_the_marker);
  run_alone(test_marker_waits_for_the_first_standby_of_the_boot);
  run_alone(test_trial_keeps_the_marker_until_it_ends);
  run_alone(test_wake_during_the_trial_removes_the_marker);
  run_alone(test_installing_state_stays_until_the_reboot);
  run_alone(test_go_back_runs_once_and_stays_installing);
  run_alone(test_stopped_script_keeps_the_installing_state);
  run_alone(test_failed_install_is_reported);
  run_alone(test_other_restart_in_standby_keeps_the_marker);
  run_alone(test_own_version_name_gets_the_next_release);
  run_alone(test_local_preview);
  run_alone(test_own_version_name_waits_for_a_yes);
  run_alone(test_other_source_is_named);
  run_alone(test_kit_key_never_opens_updates);
  run_alone(test_waiting_update_keeps_its_art);
  if (failures) return 1;
  printf("update_standby_test: all passed\n");
  return 0;
}

static void test_local_preview(void) {
  begin(0, "exit 0\n");
  snprintf(status.current, sizeof status.current, "1.0.16-mighty");
  local_preview = mighty_preview(status.current);
  put(PUBLIC_KEY_FILE, "ff112233445566778899aabbccddeeff00112233445566778899aabbccddeeff\n");
  mkdir(NEXT_DIRECTORY, 0755);
  put(NEXT_VERSION_FILE, "1.0.16\n");
  expect(!access(NEXT_VERSION_FILE, F_OK), "stock version staged before preview startup");
  expect(local_preview && !mighty_preview("1.0.15"), "preview policy is fork specific");
  expect(!newer_and_wanted("1.0.16"), "preview refuses stock releases");
  expect(check() == UPDATE_RESULT_NO_KEY, "preview has no software update channel");
  expect(status.phase == UPDATE_PHASE_IDLE && !status.available[0],
    "a staged stock release is not offered after a check");
  put(CLOCK_SYNCED_FILE, "1\n");
  status.automatic = 1;
  status.phase = UPDATE_PHASE_READY;
  status.ready_since = 1;
  expect(!updates_prompt_due(), "a stale automatic setting cannot show an install prompt");
  updates_install_now();
  expect(!status.install_requested && !install_wanted(),
    "preview blocks manual and automatic install of staged stock updates");
  expect(updates_revert_now() == UPDATE_REVERT_NO_PREVIOUS && !status.revert_requested,
    "a staged release is not a rollback target");
  snprintf(status.previous, sizeof status.previous, "1.0.14-mighty");
  expect(updates_revert_now() == UPDATE_REVERT_STARTED && status.revert_requested,
    "preview keeps local rollback available");
}

static void test_own_version_name_gets_the_next_release(void) {
  begin(0, "exit 0\n");
  snprintf(status.current, sizeof status.current, "1.0.13-custom");
  expect(newer_and_wanted("1.0.14"), "own version name: a release is offered");
  expect(!newer_and_wanted("1.0.14-rc1"), "own version name: an invalid release is refused");
  snprintf(status.failed, sizeof status.failed, "1.0.14");
  expect(!newer_and_wanted("1.0.14"), "own version name: a failed release is not offered again");
  snprintf(status.current, sizeof status.current, "1.0.15");
  expect(!newer_and_wanted("1.0.13"), "a downgrade is refused");
}

static void test_own_version_name_waits_for_a_yes(void) {
  begin(1, "exit 0\n");
  put(CLOCK_SYNCED_FILE, "1\n");
  status.automatic = 1;
  status.phase = UPDATE_PHASE_READY;
  status.ready_since = 1;
  snprintf(status.current, sizeof status.current, "1.0.14");
  expect(install_wanted(), "release: installs by itself");
  expect(updates_prompt_due(), "release: the reminder shows");
  snprintf(status.current, sizeof status.current, "1.0.14-custom");
  expect(!install_wanted(), "own version name: nothing installs by itself");
  expect(!updates_prompt_due(), "own version name: no reminder");
  updates_install_now();
  expect(install_wanted(), "own version name: Install now installs");
}

static void test_kit_key_never_opens_updates(void) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  begin(0, "exit 0\n");
  put(CLOCK_SYNCED_FILE, "1\n");
  expect(updates_read_kit_key(key), "no key at all: kits stay off");
  put(KIT_KEY_FILE, "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff\n");
  expect(!updates_read_kit_key(key) && key[1] == 0x11, "kit key: opens the kits");
  expect(check() == UPDATE_RESULT_NO_KEY, "kit key: no updates");
  put(PUBLIC_KEY_FILE, "ff112233445566778899aabbccddeeff00112233445566778899aabbccddeeff\n");
  expect(!updates_read_kit_key(key) && key[0] == 0xff, "update key: opens the kits first");
}

static void test_waiting_update_keeps_its_art(void) {
  begin(0, "exit 0\n");
  snprintf(status.current, sizeof status.current, "1.0.0");
  restore_staged();
  expect(!waiting_art[0], "no waiting update: no pack to keep");
  mkdir(WORK_DIRECTORY, 0755);
  mkdir(NEXT_DIRECTORY, 0755);
  put(PUBLIC_KEY_FILE, fixture_public_key);
  put(NEXT_VERSION_FILE, "9.9.9\n");
  put(NEXT_DIRECTORY "/" MANIFEST_NAME, fixture_with_game_art);
  put(NEXT_DIRECTORY "/" SIGNATURE_NAME, fixture_with_game_art_signature);
  put(NEXT_DIRECTORY "/freetvboxd", fixture_freetvboxd);
  put(NEXT_DIRECTORY "/watchdog.sh", "#!/bin/sh\n");
  restore_staged();
  expect(!strcmp(waiting_art, "game-art-0a1b2c3d"), "waiting update: its pack is kept");
  put(NEXT_DIRECTORY "/freetvboxd", "damaged");
  restore_staged();
  expect(!waiting_art[0], "damaged waiting update: no pack to keep");
}

static void test_other_source_is_named(void) {
  char name[UPDATE_SOURCE_TEXT];
  begin(0, "exit 0\n");
  name_other_source(name, sizeof name);
  expect(!name[0], "no source file: no name");
  put(SOURCE_FILE, DEFAULT_SOURCE "/\n");
  name_other_source(name, sizeof name);
  expect(!name[0], "our own source: no name");
  put(SOURCE_FILE, "https://github.com/example/freetvbox/releases\n");
  name_other_source(name, sizeof name);
  expect(!strcmp(name, "github.com/example/freetvbox"), "another source: its address");
  put(SOURCE_FILE, "not an address\n");
  name_other_source(name, sizeof name);
  expect(!name[0], "a damaged source: no name");
}

static void test_update_in_standby_keeps_the_marker(void) {
  begin(1, "exit 0\n");
  install("2.0.0");
  expect(marker(), "update: marker kept for the next boot");
  update_standby_sync();
  expect(marker(), "update: marker kept until the box goes down");
}

static void test_go_back_in_standby_keeps_the_marker(void) {
  begin(1, "exit 0\n");
  revert();
  expect(marker(), "go back: marker kept for the next boot");
  update_standby_sync();
  expect(marker(), "go back: marker kept until the box goes down");
}

static void test_marker_is_there_while_the_script_runs(void) {
  begin(1, "[ -f data/standby.resume ] && : > home/seen\nexit 0\n");
  install("2.0.0");
  expect(!access("home/seen", F_OK), "update: marker on disk before the script starts");
}

static void test_failed_script_removes_the_marker(void) {
  begin(1, "exit 1\n");
  install("2.0.0");
  expect(!marker(), "failed update: marker removed");
  revert();
  expect(!marker(), "failed go back: marker removed");
}

static void test_failed_games_runner_removes_the_marker(void) {
  begin(1, "exit 0\n");
  runner_failed = 1;
  install("2.0.0");
  expect(!marker(), "games runner not placed: marker removed");
}

static void test_script_stopped_by_the_reboot_keeps_the_marker(void) {
  begin(1, ": > home/update/planned-reboot\nkill -TERM $$\n");
  install("2.0.0");
  expect(marker(), "script stopped by the reboot: marker kept");
}

static void test_awake_box_gets_no_marker(void) {
  begin(0, "exit 0\n");
  install("2.0.0");
  revert();
  expect(!marker(), "awake: no marker");
}

static void test_wake_during_the_update_removes_the_marker(void) {
  begin(1, "exit 0\n");
  standing_after_start = 0;
  install("2.0.0");
  expect(!marker(), "wake during the update: marker removed");
}

static void test_standby_during_the_update_adds_the_marker(void) {
  begin(0, "exit 0\n");
  standing_after_start = 1;
  install("2.0.0");
  expect(marker(), "standby during the update: marker added");
}

static void test_marker_waits_for_the_first_standby_of_the_boot(void) {
  begin(0, "exit 0\n");
  boot_done = 0;
  put(UPDATE_RESUME_STANDBY_FILE, "1\n");
  update_standby_sync();
  expect(update_standby_resume_wanted(), "boot: marker kept until the display reads it");
  set_standing(1);
  update_standby_boot_done();
  expect(!marker(), "boot after a go back: marker removed once in standby");
}

static void test_trial_keeps_the_marker_until_it_ends(void) {
  begin(0, "exit 0\n");
  boot_done = 0;
  put(TRIAL_FILE, "2.0.0\n");
  put(UPDATE_RESUME_STANDBY_FILE, "1\n");
  set_standing(1);
  update_standby_boot_done();
  expect(marker(), "trial: marker kept in case the trial rolls back");
  unlink(TRIAL_FILE);
  update_standby_sync();
  expect(!marker(), "trial confirmed: marker removed");
}

static void test_wake_during_the_trial_removes_the_marker(void) {
  begin(1, "exit 0\n");
  put(TRIAL_FILE, "2.0.0\n");
  update_standby_sync();
  expect(marker(), "standby during a trial: marker added");
  set_standing(0);
  expect(!marker(), "wake during a trial: marker removed");
}

static void test_installing_state_stays_until_the_reboot(void) {
  begin(0, ": > home/update/planned-reboot\nexit 0\n");
  install("2.0.0");
  expect_state("\"state\":\"installing\",\"result\":\"none\"", "good install: still installing");
  expect_state("\"available\":\"2.0.0\"", "good install: new version still named");
  try_install();
  expect_state("\"state\":\"installing\"", "good install: next pass changes nothing");
}

static void test_go_back_runs_once_and_stays_installing(void) {
  begin(0, ": > home/update/planned-reboot\nexit 0\n");
  status.revert_requested = 1;
  revert();
  expect_state("\"state\":\"installing\"", "go back: still installing");
  expect(!try_revert(), "go back: not started a second time");
}

static void test_stopped_script_keeps_the_installing_state(void) {
  begin(0, ": > home/update/planned-reboot\nkill -TERM $$\n");
  install("2.0.0");
  expect_state("\"state\":\"installing\",\"result\":\"none\"",
    "script stopped by the reboot: still installing");
}

static void test_failed_install_is_reported(void) {
  begin(0, "exit 1\n");
  install("2.0.0");
  expect_state("\"state\":\"idle\",\"result\":\"install-failed\"", "failed install: reported");
}

static void test_other_restart_in_standby_keeps_the_marker(void) {
  begin(1, "exit 0\n");
  update_standby_sync();
  expect(!marker(), "standby with no restart: no marker");
  update_standby_keep_for_restart();
  expect(marker(), "restart in standby: marker kept for the next boot");
  update_standby_sync();
  expect(marker(), "restart in standby: marker kept until the box goes down");
  set_standing(0);
  expect(!marker(), "wake during the restart: marker removed");
}

static void run_alone(void (*test)(void)) {
  fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    char folder[] = "/tmp/update-standby-test-XXXXXX";
    if (!mkdtemp(folder) || chdir(folder)) _exit(1);
    mkdir("home", 0755);
    mkdir("home/update", 0755);
    mkdir("data", 0755);
    mkdir("data/update", 0755);
    test();
    fflush(stdout);
    remove_tree(folder);
    _exit(failures != 0);
  }
  int outcome = 1;
  if (child < 0 || waitpid(child, &outcome, 0) != child || outcome) failures++;
}

static void begin(int standing_by, const char *script) {
  standing = standing_by;
  standing_after_start = standing_by;
  standby_source = is_standing;
  update_standby_start(is_standing, restart_expected);
  update_standby_boot_done();
  put(UPDATE_SCRIPT, script);
}

static void set_standing(int standing_by) {
  standing = standing_by;
  update_standby_sync();
}

static int is_standing(void) {
  return standing;
}

static int marker(void) {
  return access(UPDATE_RESUME_STANDBY_FILE, F_OK) == 0;
}

static void put(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect_state(const char *part, const char *what) {
  char text[1024];
  updates_describe_json(text, sizeof text);
  expect(strstr(text, part) != NULL, what);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL update_standby_test: %s\n", what);
  failures++;
}

void chip_watchdog_stop(const char *reason) {
  (void)reason;
  if (standing != standing_after_start) set_standing(standing_after_start);
}

void chip_watchdog_resume(void) {}
void durable_save_flush(void) {}
void boot_cause_before_clean_reboot(void) {}
int uninstall_requested(void) { return 0; }
int reset_now_waiting(void) { return 0; }
void game_art_pack_keep_waiting(const char *tag) {
  snprintf(waiting_art, sizeof waiting_art, "%s", tag);
}

int game_art_pack_prefetch(const char *tag) { return tag == NULL; }
cJSON *tvh_get_json(const char *path) { return path ? NULL : NULL; }

int games_runner_place(const char *data_directory, const char *next_directory,
  const char *own_sha256) {
  return data_directory && next_directory && own_sha256 ? runner_failed : -1;
}

int games_runner_choose(const char *data_directory, const char *own_sha256, char *out,
  size_t size) {
  return data_directory && own_sha256 && out && size ? GAMES_RUNNER_CHOSEN : GAMES_RUNNER_MISSING;
}

int paired_program_choose(const char *name, const char *data_directory, const char *own_sha256,
  char *out, size_t size) {
  (void)size;
  return name && data_directory && own_sha256 && out ? GAMES_RUNNER_CHOSEN : GAMES_RUNNER_MISSING;
}
int paired_program_place(const char *name, const char *data_directory, const char *next_directory,
  const char *own_sha256) {
  return name && data_directory && next_directory && own_sha256 ? 0 : -1;
}
int games_runner_matches(const char *path, const char *sha256) { return path && sha256; }
int games_runner_copy(const char *from, const char *to) { return from && to ? 0 : -1; }

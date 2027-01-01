#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "boot_cause.h"
#include "box_restart.h"
#include "pip_way.h"

#define NOTE TEST_FOLDER "/pip-way-note"
#define UPDATE_LOG TEST_FOLDER "/pip-way-update-log"
#define SHORT_BOOTS TEST_FOLDER "/pip-way-short-boots"
#define VERDICT TEST_FOLDER "/pip-way-verdict"

static int failures;
static const char *wrong_file = "";
static int sums_read;

static void test_the_reasons(void);
static void test_the_codecs(void);
static void test_the_libraries(void);
static void test_a_quiet_life(void);
static void test_restarts_in_the_middle(void);
static void test_a_planned_restart(void);
static void test_a_program_that_starts_again(void);
static void test_a_restart_after_a_stall(void);
static void test_a_restart_with_both_pictures_well(void);
static void test_a_note_that_cannot_be_written(void);
static void test_who_restarted_the_box(void);
static void green_then(const char *version, int start, const char *log);
static void put(const char *path, const char *text);
static int note_begins(const char *text);
static int note_says(const char *text);
static void expect(int condition, const char *what);

int main(void) {
  test_the_reasons();
  test_the_codecs();
  test_the_libraries();
  test_a_quiet_life();
  test_restarts_in_the_middle();
  test_a_planned_restart();
  test_a_program_that_starts_again();
  test_a_restart_after_a_stall();
  test_a_restart_with_both_pictures_well();
  test_who_restarted_the_box();
  test_a_note_that_cannot_be_written();
  if (!failures) puts("pip_way_test OK");
  return failures != 0;
}

int pretend_file_sum(const char *path, char out[65], long *bytes) {
  *bytes = 5;
  __atomic_add_fetch(&sums_read, 1, __ATOMIC_ACQ_REL);
  const int is_wrong = wrong_file[0] && strstr(path, wrong_file);
  snprintf(out, 65, "%s", is_wrong ? "1234" : strstr(path, "nexus")
    ? "aca70da84486d671e38196590ec86ee9f2732688b6eade223337743fc08cd17c"
    : "00c1f3fa0373d656d44dc1cd1c467067002f2d2dc892a34d8be1532cc046bcd3");
  return 0;
}

static void test_the_reasons(void) {
  const struct pip_way_facts good = {0, 1, 1, 1, 1, 1, NULL};
  expect(!pip_way_reason_against(&good), "all facts together open the new way");
  struct pip_way_facts facts[7];
  for (int i = 0; i < 7; i++) facts[i] = good;
  facts[0].refused_before = 1;
  facts[1].is_live_picture = 0;
  facts[2].known_format = 0;
  facts[3].known_codecs = 0;
  facts[4].known_library = 0;
  facts[5].known_places = 0;
  facts[6].note = "restart";
  static const char *const reasons[] = {"refused_before", "not_live", "format", "codec",
    "library", "places", "restart"};
  for (int i = 0; i < 7; i++) {
    const char *reason = pip_way_reason_against(&facts[i]);
    expect(reason && !strcmp(reason, reasons[i]), reasons[i]);
  }
}

static void test_the_codecs(void) {
  expect(pip_way_codec_is_known("H264") && pip_way_codec_is_known("MPEG2VIDEO"), "both kinds");
  expect(!pip_way_codec_is_known("HEVC") && !pip_way_codec_is_known(""), "no other kind");
}

static void test_the_libraries(void) {
  put(PIP_WAY_MAPS, "00-01 rw-p 00:00 0\n01-02 r-xp 0 08:01 7 /lib/libnexus.so.old\n"
    "02-03 r-xp 0 08:01 8 /lib/libnexus.so\n03-04 r-xp 0 08:01 9 /lib/libzebra.so\n");
  const pid_t child = fork();
  if (!child) alarm(10);
  if (!child) {
    pip_way_read_library_early();
    while (__atomic_load_n(&sums_read, __ATOMIC_ACQUIRE) < 2) usleep(1000);
    _exit(!pip_way_library_is_known() || sums_read != 2);
  }
  int status = 1;
  waitpid(child, &status, 0);
  expect(!status, "the two known libraries are known");
  wrong_file = "zebra";
  expect(!pip_way_library_is_known(), "one other library is enough");
  wrong_file = "";
  expect(!pip_way_library_is_known(), "the libraries are read once");
}

static void test_a_quiet_life(void) {
  unlink(NOTE);
  put(PIP_WAY_BOOT_ID, "boot-1\n");
  pip_way_load(NOTE, "1.0.16", 0);
  expect(!pip_way_note_against(), "a new box may try");
  expect(!pip_way_begin() && note_says("1.0.16 0 1 boot-1\n"), "the note says that it runs");
  pip_way_end();
  expect(note_says("1.0.16 0 0 boot-1\n"), "and that it ended");
  put(PIP_WAY_BOOT_ID, "boot-2\n");
  pip_way_load(NOTE, "1.0.16", 0);
  expect(!pip_way_note_against(), "a restart afterwards changes nothing");
}

static void test_restarts_in_the_middle(void) {
  pip_way_begin();
  put(PIP_WAY_BOOT_ID, "boot-3\n");
  pip_way_load(NOTE, "1.0.16", 0);
  expect(pip_way_note_against() != NULL, "it rests after a restart in the middle");
  put(PIP_WAY_BOOT_ID, "boot-4\n");
  pip_way_load(NOTE, "1.0.16", 0);
  expect(!pip_way_note_against(), "it may try again after the next start");
  pip_way_begin();
  put(PIP_WAY_BOOT_ID, "boot-5\n");
  for (int i = 0; i < 3; i++) {
    pip_way_load(NOTE, "1.0.16", 0);
    expect(!strcmp(pip_way_note_against(), "two_restarts"), "two restarts are the end");
  }
  pip_way_load(NOTE, "1.0.17", 0);
  expect(!pip_way_note_against(), "until the next version");
}

static void test_a_planned_restart(void) {
  pip_way_begin();
  put(PIP_WAY_BOOT_ID, "boot-6\n");
  pip_way_load(NOTE, "1.0.17", 1);
  expect(!pip_way_note_against(), "a planned restart does not count");
}

static void test_a_program_that_starts_again(void) {
  pip_way_begin();
  pip_way_load(NOTE, "1.0.17", 1);
  expect(pip_way_note_against() != NULL, "a new start in the same run of the box counts");
}

static void test_a_restart_after_a_stall(void) {
  unlink(NOTE);
  put(PIP_WAY_BOOT_ID, "boot-7\n");
  pip_way_load(NOTE, "1.0.18", 0);
  for (int restart = 1; restart <= 2; restart++) {
    pip_way_begin();
    usleep(2 * PIP_WAY_STALL_MS * 1000);
    box_restart();
    expect(note_says(restart == 1 ? "1.0.18 0 1 stalled\n" : "1.0.18 1 1 stalled\n"),
      "the note tells the stall");
    put(PIP_WAY_BOOT_ID, restart == 1 ? "boot-8\n" : "boot-9\n");
    pip_way_load(NOTE, "1.0.18", 1);
    expect(!strcmp(pip_way_note_against(), restart == 1 ? "restart" : "two_restarts"),
      "a restart after a stall counts, also when it is planned");
    if (restart == 1) pip_way_load(NOTE, "1.0.18", 1);
  }
}

static void test_a_restart_with_both_pictures_well(void) {
  pip_way_load(NOTE, "1.0.19", 0);
  pip_way_begin();
  usleep(2 * PIP_WAY_STALL_MS * 1000);
  pip_way_goes_on();
  box_restart();
  expect(note_says("1.0.19 0 1 boot-9\n"), "the note stays as it was");
  pip_way_end();
  usleep(2 * PIP_WAY_STALL_MS * 1000);
  box_restart();
  expect(note_says("1.0.19 0 0 boot-9\n"), "also with one picture");
}

static void test_who_restarted_the_box(void) {
  static const char *const crashes[] = {
    "UPDATE clean reboot: watchdog\n",
    "UPDATE clean reboot: watchdog-hang\n",
    "UPDATE clean reboot: watchdog\nUPDATE clean reboot: no disk; disk reboot 1 of 2\n",
    "UPDATE clean reboot: no disk; disk reboot 1 of 2\n",
    "UPDATE clean reboot: box-restart\nUPDATE clean reboot: watchdog\n",
    "",
  };
  static const char *const plans[] = {
    "UPDATE clean reboot: box-restart\n",
    "UPDATE clean reboot: update to 1.0.20\n",
    "UPDATE clean reboot: installer\n",
    "UPDATE clean reboot: box-restart\nUPDATE clean reboot: no disk; disk reboot 1 of 2\n",
  };
  char version[16];
  for (int i = 0; i < 6; i++) {
    snprintf(version, sizeof version, "2.0.%d", i);
    green_then(version, 1, crashes[i]);
    expect(pip_way_note_against() && !strcmp(pip_way_note_against(), "restart"), crashes[i]);
    snprintf(version, sizeof version, "2.0.%d 1 0 ", i);
    expect(note_begins(version), "the note counts one");
    snprintf(version, sizeof version, "2.0.%d", i);
    green_then(version, 2, crashes[i]);
    expect(!strcmp(pip_way_note_against(), "two_restarts"), "after two, tiles for that version");
  }
  for (int i = 0; i < 4; i++) {
    snprintf(version, sizeof version, "3.0.%d", i);
    for (int start = 1; start <= 3; start++) green_then(version, start, plans[i]);
    expect(!pip_way_note_against(), plans[i]);
    snprintf(version, sizeof version, "3.0.%d 0 0 ", i);
    expect(note_begins(version), "a plan counts nothing");
  }
}

static void green_then(const char *version, int start, const char *log) {
  static const struct boot_cause_paths paths = {UPDATE_LOG, SHORT_BOOTS, VERDICT};
  if (start == 1) {
    unlink(NOTE);
    put(UPDATE_LOG, "UPDATE boot: not after a clean reboot\n");
    pip_way_load(NOTE, version, 0);
  } else {
    put(PIP_WAY_BOOT_ID, "an-ordinary-boot\n");
    pip_way_load(NOTE, version, 1);
  }
  pip_way_begin();
  FILE *file = fopen(UPDATE_LOG, "a");
  if (!file) abort();
  fputs(log, file);
  fclose(file);
  unlink(VERDICT);
  char boot[32];
  snprintf(boot, sizeof boot, "%s-boot-%d\n", version, start);
  put(PIP_WAY_BOOT_ID, boot);
  boot_cause_note(&paths);
  pip_way_load(NOTE, version, boot_cause_stop_was_planned());
}

int pretend_system(const char *command) {
  return command == NULL;
}

void durable_save_flush(void) { }
void chip_watchdog_stop(const char *reason) { (void)reason; }
void chip_watchdog_resume(void) { }

static void test_a_note_that_cannot_be_written(void) {
  pip_way_load("/nowhere/at/all", "1.0.17", 0);
  expect(!pip_way_note_against() && pip_way_begin(), "no note, no new way");
}

static void put(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) abort();
  fputs(text, file);
  fclose(file);
}

static int note_begins(const char *text) {
  char found[128] = "";
  FILE *file = fopen(NOTE, "r");
  if (!file) return 0;
  if (!fgets(found, sizeof found, file)) found[0] = 0;
  fclose(file);
  return !strncmp(found, text, strlen(text));
}

static int note_says(const char *text) {
  char found[128] = "";
  FILE *file = fopen(NOTE, "r");
  if (!file) return 0;
  const size_t size = fread(found, 1, sizeof found - 1, file);
  fclose(file);
  found[size] = 0;
  return !strcmp(found, text);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL %s\n", what);
  failures++;
}

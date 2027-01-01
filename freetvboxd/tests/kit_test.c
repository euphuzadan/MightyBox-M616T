#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "kit.h"
#include "updates.h"

#define SETTLE_POLLS 200
#define SETTLE_POLL_MICROSECONDS 50000
#define LOG_TEXT 1024

static const char *const art_files[] = {"art.jpg", "more.jpg"};
static const struct kit_spec art_spec = {
  "freetvbox-test-art", "test-art-1", "test-art.json", "test-art.sig", art_files, 2, 1024, 1,
};
static const struct kit_spec program_spec = {
  "freetvbox-test-art", "test-art-1", "test-art.json", "test-art.sig", art_files, 2, 1024, 0,
};
static int failures;
static int clock_checks_until_synced;
static int key_readable;
static FILE *log_file;
static int saved_stdout;

static void test_unsynced_clock_leaves_kit_missing(void);
static void test_clock_that_syncs_late_lets_download_go_on(void);
static void test_unreadable_key_fails_with_reason(void);
static void test_data_kit_is_ready_without_a_program(void);
static void test_rejected_kit_stays_and_waits(void);
static void test_kit_of_an_older_tag(void);
static void make_art_folder(char *folder);
static void write_text(const char *folder, const char *name, const char *text);
static struct kit_download *fresh_download(void);
static enum kit_state settled_state(struct kit_download *download);
static void start_log(void);
static void stop_log(char *out, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_unsynced_clock_leaves_kit_missing();
  test_clock_that_syncs_late_lets_download_go_on();
  test_unreadable_key_fails_with_reason();
  test_data_kit_is_ready_without_a_program();
  test_rejected_kit_stays_and_waits();
  test_kit_of_an_older_tag();
  if (failures) {
    printf("KIT TEST FAILED (%d)\n", failures);
    return 1;
  }
  printf("KIT TEST PASSED\n");
  return 0;
}

static void test_unsynced_clock_leaves_kit_missing(void) {
  const char *test = "unsynced clock leaves kit missing";
  clock_checks_until_synced = -1;
  key_readable = 1;
  struct kit_download *download = fresh_download();
  start_log();
  kit_request(download);
  const enum kit_state state = settled_state(download);
  char log[LOG_TEXT];
  stop_log(log, sizeof log);
  expect(state == KIT_MISSING, test, "missing, not failed");
  expect(strstr(log, "TEST KIT WAITING clock") != NULL, test, "logs waiting");
  expect(strstr(log, "TEST KIT MISSING clock") != NULL, test, "logs giving up");
  expect(strstr(log, "DOWNLOAD") == NULL, test, "no download started");
  clock_checks_until_synced = 0;
  key_readable = 0;
  start_log();
  kit_request(download);
  const enum kit_state retried = settled_state(download);
  stop_log(log, sizeof log);
  expect(retried == KIT_FAILED, test, "next request tries again at once");
}

static void test_clock_that_syncs_late_lets_download_go_on(void) {
  const char *test = "clock that syncs late lets download go on";
  clock_checks_until_synced = 2;
  key_readable = 0;
  struct kit_download *download = fresh_download();
  start_log();
  kit_request(download);
  const enum kit_state state = settled_state(download);
  char log[LOG_TEXT];
  stop_log(log, sizeof log);
  expect(strstr(log, "TEST KIT WAITING clock") != NULL, test, "logs waiting");
  expect(strstr(log, "TEST KIT DOWNLOAD") != NULL, test, "download starts");
  expect(state == KIT_FAILED, test, "reaches the key check");
}

static void test_unreadable_key_fails_with_reason(void) {
  const char *test = "unreadable key fails with reason";
  clock_checks_until_synced = 0;
  key_readable = 0;
  struct kit_download *download = fresh_download();
  start_log();
  kit_request(download);
  const enum kit_state state = settled_state(download);
  char log[LOG_TEXT];
  stop_log(log, sizeof log);
  expect(state == KIT_FAILED, test, "failed");
  expect(strstr(log, "TEST KIT FAILED key") != NULL, test, "logs the reason");
  expect(strstr(log, "WAITING") == NULL, test, "no wait when synced");
}

static void test_data_kit_is_ready_without_a_program(void) {
  const char *test = "data kit is ready without a program";
  char folder[] = "/tmp/kit-art-XXXXXX";
  make_art_folder(folder);
  struct kit_download art = KIT_DOWNLOAD(&art_spec, folder, "/nonexistent/incoming", "TEST ART");
  struct kit_download program = KIT_DOWNLOAD(&program_spec, folder, "/nonexistent/incoming",
    "TEST ART");
  start_log();
  kit_start(&art);
  kit_start(&program);
  char log[LOG_TEXT];
  stop_log(log, sizeof log);
  expect(kit_state(&art) == KIT_READY, test, "readable files are enough for a data kit");
  expect(kit_state(&program) == KIT_MISSING, test, "a program kit still needs an executable");
  kit_remove_tree(folder);
}

static void test_rejected_kit_stays_and_waits(void) {
  const char *test = "rejected kit stays and waits";
  char folder[] = "/tmp/kit-art-XXXXXX";
  make_art_folder(folder);
  struct kit_download art = KIT_DOWNLOAD(&art_spec, folder, "/nonexistent/incoming", "TEST ART");
  start_log();
  kit_reject_installed(&art);
  expect(kit_state(&art) == KIT_MISSING, test, "only a ready kit is rejected");
  kit_start(&art);
  kit_reject_installed(&art);
  kit_reject_installed(&art);
  kit_request(&art);
  char log[LOG_TEXT];
  stop_log(log, sizeof log);
  expect(kit_state(&art) == KIT_FAILED, test, "no fetch before the wait is over");
  expect(art.rejections == 1, test, "counted once");
  expect(kit_usable(&art), test, "the kit stays on the disk");
  expect(strstr(log, "TEST ART DAMAGED") != NULL, test, "logs the damage");
  kit_remove_tree(folder);
}

static void test_kit_of_an_older_tag(void) {
  const char *test = "kit of an older tag";
  char folder[] = "/tmp/kit-test-XXXXXX";
  make_art_folder(folder);
  struct kit_download *download = fresh_download();
  download->spec = &art_spec;
  download->directory = folder;
  kit_start(download);
  expect(kit_state(download) == KIT_READY && kit_usable(download), test, "the right tag");
  write_text(folder, "kit.tag", "test-art-0\n");
  kit_start(download);
  expect(kit_state(download) == KIT_MISSING, test, "a new kit is due");
  expect(kit_usable(download), test, "the old one works until then");
  char path[128];
  snprintf(path, sizeof path, "%s/more.jpg", folder);
  unlink(path);
  expect(!kit_usable(download), test, "not with a missing file");
  kit_remove_tree(folder);
  expect(!kit_usable(download), test, "nor with no kit");
}

static void make_art_folder(char *folder) {
  if (!mkdtemp(folder)) return;
  write_text(folder, "kit.tag", "test-art-1\n");
  write_text(folder, "art.jpg", "art");
  write_text(folder, "more.jpg", "more");
}

static void write_text(const char *folder, const char *name, const char *text) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
  chmod(path, 0644);
}

static struct kit_download *fresh_download(void) {
  static struct kit_download downloads[4];
  static int used;
  const struct kit_download blank = KIT_DOWNLOAD(&voice_kit_spec, "/nonexistent/kit",
    "/nonexistent/incoming", "TEST KIT");
  downloads[used] = blank;
  return &downloads[used++];
}

static enum kit_state settled_state(struct kit_download *download) {
  for (int i = 0; i < SETTLE_POLLS && kit_state(download) == KIT_DOWNLOADING; i++) {
    usleep(SETTLE_POLL_MICROSECONDS);
  }
  return kit_state(download);
}

static void start_log(void) {
  fflush(stdout);
  log_file = tmpfile();
  saved_stdout = dup(STDOUT_FILENO);
  dup2(fileno(log_file), STDOUT_FILENO);
}

static void stop_log(char *out, size_t size) {
  fflush(stdout);
  dup2(saved_stdout, STDOUT_FILENO);
  close(saved_stdout);
  rewind(log_file);
  const size_t used = fread(out, 1, size - 1, log_file);
  out[used] = 0;
  fclose(log_file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

int updates_clock_synced(void) {
  if (clock_checks_until_synced < 0) return 0;
  if (clock_checks_until_synced == 0) return 1;
  clock_checks_until_synced--;
  return 0;
}

int updates_read_kit_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]) {
  memset(key, 0, ED25519_PUBLIC_KEY_BYTES);
  return key_readable ? 0 : -1;
}

int updates_fetch_release_file(const char *chroot_directory, const char *tag, const char *name,
  long limit) {
  (void)chroot_directory;
  (void)tag;
  (void)name;
  (void)limit;
  return -1;
}

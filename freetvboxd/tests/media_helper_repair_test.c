#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#define CLOCK_POLL_SECONDS 0
#define RETRY_SECONDS 0
#include "../media_helper_repair.c"

#define GOOD "helper of this release\n"
#define WAIT_STEPS 1000
#define WAIT_STEP_US 10000

const char media_helper_sha256[] =
  "512e1d02742ee1792291a5e25f4f9a0a9b2a7e1c0f218c9a929524cbd814a134";

static char data[64];
static atomic_int clock_polls;
static atomic_int fetches;
static int failures;

static void test_missing(void);
static void test_wrong(void);
static void test_good_stays(void);
static int repaired(void);
static void write_helper(const char *folder, const char *text);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(data, sizeof data, "/tmp/media-helper-repair-%d", (int)getpid());
  char command[256];
  snprintf(command, sizeof command, "mkdir -p %s/alpine/var/cache", data);
  if (system(command)) return 1;
  media_helper_prepare(data, "/nowhere");
  test_missing();
  test_wrong();
  test_good_stays();
  snprintf(command, sizeof command, "rm -rf %s", data);
  if (system(command)) return 1;
  if (failures) return 1;
  printf("media_helper_repair_test: all passed\n");
  return 0;
}

static void test_missing(void) {
  expect(!media_helper_ready(), "no helper at first");
  media_helper_repair_start(data, "1.0.16-mighty");
  expect(!tag[0] && !clock_polls && !fetches, "preview skips remote repair");
  media_helper_repair_start(data, "1.2.3");
  expect(repaired(), "a missing helper comes back");
  expect(clock_polls >= 3 && fetches == 3, "after the clock, a failed fetch and a wrong file");
  char left[PATH_MAX + 32];
  snprintf(left, sizeof left, "%s/%s", incoming, MEDIA_HELPER_NAME);
  int polls = 0;
  while (!access(left, F_OK) && polls++ < WAIT_STEPS) usleep(WAIT_STEP_US);
  expect(access(left, F_OK), "the download is removed");
}

static void test_wrong(void) {
  write_helper(data, "half a hel");
  expect(!media_helper_ready(), "a cut file is not used");
  media_helper_repair_start(data, "1.2.3");
  expect(repaired(), "a wrong helper is replaced");
}

static void test_good_stays(void) {
  const int before = fetches;
  media_helper_repair_start(data, "1.2.3");
  usleep(50000);
  expect(fetches == before, "a good helper is not fetched again");
}

static int repaired(void) {
  for (int i = 0; i < WAIT_STEPS; i++) {
    if (media_helper_ready()) return 1;
    usleep(WAIT_STEP_US);
  }
  return 0;
}

static void write_helper(const char *folder, const char *text) {
  char path[PATH_MAX + 32];
  snprintf(path, sizeof path, "%s/%s", folder, MEDIA_HELPER_NAME);
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

int updates_clock_synced(void) {
  return ++clock_polls >= 3;
}

int updates_fetch_release_file(const char *chroot_directory, const char *wanted_tag,
  const char *name, long limit) {
  expect(!strcmp(chroot_directory, "/var/cache/freetvbox-media") && !strcmp(wanted_tag, "v1.2.3") &&
    !strcmp(name, "freetvbox-media") && limit > 8 * 1024 * 1024, "the file of this release");
  const int count = ++fetches;
  if (count == 1) return -1;
  write_helper(incoming, count == 2 ? "<html>" : GOOD);
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL media_helper_repair_test: %s\n", what);
  failures++;
}

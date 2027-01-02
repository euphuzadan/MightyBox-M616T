#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "durable_save.h"
#include "voice_use.h"

static int failures;
static const char path[] = VOICE_USE_TEST;

static void test_counts(void);
static void test_limit_and_size(void);
static void test_restart(void);
static void test_bad_files(void);
static void write_file(const char *text);
static long saved_size(void);
static int points_of(uint32_t key);
static void expect(int passed, const char *what);

int main(void) {
  unlink(path);
  voice_use_load(path);
  test_counts();
  test_limit_and_size();
  test_restart();
  test_bad_files();
  unlink(path);
  printf("voice_use_test: %s\n", failures ? "failed" : "all passed");
  return failures != 0;
}

static void test_counts(void) {
  expect(!points_of(7), "nothing counted at first");
  for (int i = 1; i <= 7; i++) {
    voice_use_note(7);
    expect(points_of(7) == (i < 5 ? i : 5), "one more each time, five at most");
  }
  voice_use_note(0);
  struct voice_use use[4];
  expect(voice_use_copy(use, 4) == 1, "a row with no key counts nothing");
}

static void test_limit_and_size(void) {
  for (uint32_t key = 1000; key < 1000 + 2 * VOICE_USE_KEPT; key++) {
    voice_use_note(0xf0000000 + key);
  }
  struct voice_use use[VOICE_USE_LIMIT];
  expect(voice_use_copy(use, VOICE_USE_LIMIT) == VOICE_USE_KEPT, "keeps a fixed number");
  expect(!points_of(7), "the oldest goes first");
  expect(points_of(0xf0000000 + 1000 + 2 * VOICE_USE_KEPT - 1) == 1, "the newest stays");
  expect(voice_use_copy(use, 3) == 3 && use[2].key == 0xf0000000 + 1000 + 2 * VOICE_USE_KEPT - 1,
    "a small room gets the newest");
  durable_save_flush();
  expect(saved_size() > 0 && saved_size() <= 2048, "the full file is 2 kB at most");
}

static void test_restart(void) {
  voice_use_note(42);
  voice_use_note(42);
  durable_save_flush();
  voice_use_load(path);
  expect(points_of(42) == 2, "a restart keeps the counts");
}

static void test_bad_files(void) {
  write_file("");
  struct voice_use use[VOICE_USE_LIMIT];
  expect(!voice_use_copy(use, VOICE_USE_LIMIT), "an empty file");
  write_file("0000002a 3\nnonsense\n0000002b 9\n0000002c -1\n00000000 2\n0000002d 2");
  expect(voice_use_copy(use, VOICE_USE_LIMIT) == 2 && points_of(0x2a) == 3 && points_of(0x2d) == 2,
    "only the good lines of a damaged file count");
  write_file("a line that is much longer than any line that the box writes, 0000002a 3\n");
  expect(!voice_use_copy(use, VOICE_USE_LIMIT), "a long line counts nothing");
  unlink(path);
  voice_use_load(path);
  expect(!voice_use_copy(use, VOICE_USE_LIMIT), "no file");
}

static void write_file(const char *text) {
  FILE *file = fopen(path, "w");
  if (file) fputs(text, file);
  if (file) fclose(file);
  voice_use_load(path);
}

static long saved_size(void) {
  struct stat status;
  return stat(path, &status) ? -1 : (long)status.st_size;
}

static int points_of(uint32_t key) {
  struct voice_use use[VOICE_USE_LIMIT];
  const int count = voice_use_copy(use, VOICE_USE_LIMIT);
  for (int i = 0; i < count; i++) {
    if (use[i].key == key) return use[i].points;
  }
  return 0;
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL voice use: %s\n", what);
  failures++;
}

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "durable_save.h"
#include "volume.h"

#define volume_load released_load
#define volume_apply released_apply
#define volume_silence released_silence
#define volume_read released_read
#define volume_handles released_handles
#define volume_press released_press
void volume_apply(void);
#include "fixtures/volume-1.0.16.c"
#undef volume_load
#undef volume_press

#define RUN_LENGTH 3
#define MANY_DOWNS 20
#define ANY_LEVEL 0
#define SHOWN_FAILURES 10

enum press { OWN_UP, OWN_DOWN, OWN_MUTE, BOX_UP, BOX_DOWN, BOX_MUTE, BOX_UNMUTE, PRESS_COUNT };

static void test_muted_box(void);
static void test_level_zero(void);
static void test_every_run_of_presses(void);
static void test_file_of_1_0_16(void);
static void start_from(const char *saved);
static void press(enum press wanted);
static void go_back(const char *what, int wanted_level);
static void write_file(const char *saved);
static void expect(int condition, const char *what);

static char path[] = "/tmp/volume_way_back_test.XXXXXX";
static int hardware_level;
static int hardware_muted;
static int failures;

int main(void) {
  close(mkstemp(path));
  test_muted_box();
  test_level_zero();
  test_every_run_of_presses();
  test_file_of_1_0_16();
  unlink(path);
  if (failures) fprintf(stderr, "volume_way_back_test: %d failed\n", failures);
  else fprintf(stderr, "volume_way_back_test: all passed\n");
  return failures != 0;
}

static void test_muted_box(void) {
  start_from("70 0\n");
  press(BOX_MUTE);
  expect(hardware_muted, "1.0.17 mutes the box");
  go_back("muted for a TV that refuses the key", 70);
  start_from("25 0 25 25\n");
  press(OWN_MUTE);
  go_back("muted by the box's own remote at a quiet level", 25);
}

static void test_level_zero(void) {
  start_from("70 0\n");
  for (int i = 0; i < MANY_DOWNS; i++) press(BOX_DOWN);
  expect(!hardware_level, "1.0.17 goes to level 0");
  go_back("level 0 for a TV that refuses the key", 70);
  start_from("70 0\n");
  for (int i = 0; i < MANY_DOWNS; i++) press(OWN_DOWN);
  go_back("level 0 by the box's own remote", 70);
}

static void test_every_run_of_presses(void) {
  static const char *const files[] = {"70 0\n", "5 0 5 5\n", "35 0 40 35\n", "100 0 100 100\n"};
  int runs = 1;
  for (int i = 0; i < RUN_LENGTH; i++) runs *= PRESS_COUNT;
  for (size_t file = 0; file < sizeof files / sizeof *files; file++) {
    for (int run = 0; run < runs; run++) {
      start_from(files[file]);
      for (int i = 0, left = run; i < RUN_LENGTH; i++, left /= PRESS_COUNT) {
        press((enum press)(left % PRESS_COUNT));
      }
      go_back("a run of presses", ANY_LEVEL);
      const int level_after_way_back = hardware_level;
      volume_load(path);
      expect(hardware_level == level_after_way_back, "both versions start at the same level");
    }
  }
}

static void test_file_of_1_0_16(void) {
  static const struct {
    const char *saved;
    int level;
  } files[] = {{"40 0\n", 40}, {"40 1\n", 40}, {"0 0\n", 70}, {"0 1\n", 70},
    {"70 1 70 70\n", 70}, {"0 0 55 55\n", 55}};
  for (size_t i = 0; i < sizeof files / sizeof *files; i++) {
    start_from(files[i].saved);
    expect(!hardware_muted && hardware_level == files[i].level, "the update gives sound");
    go_back("a start of 1.0.17 with no press", files[i].level);
  }
  write_file("40 0\n");
  released_load(path);
  int level, muted;
  released_press(UI_KEY_MUTE, &level, &muted);
  durable_save_flush();
  volume_load(path);
  expect(!hardware_muted && hardware_level == 40, "a mute written by 1.0.16 ends at the update");
  go_back("a mute written by 1.0.16", 40);
}

static void start_from(const char *saved) {
  write_file(saved);
  volume_load(path);
}

static void press(enum press wanted) {
  static const enum ui_key keys[] = {UI_KEY_VOLUME_UP, UI_KEY_VOLUME_DOWN, UI_KEY_MUTE};
  static const enum volume_order orders[] = {VOLUME_ORDER_UP, VOLUME_ORDER_DOWN,
    VOLUME_ORDER_MUTE, VOLUME_ORDER_UNMUTE};
  int level, muted;
  if (wanted < BOX_UP) volume_press(keys[wanted], &level, &muted);
  else volume_stand_in(orders[wanted - BOX_UP], &level, &muted);
}

static void go_back(const char *what, int wanted_level) {
  durable_save_flush();
  released_load(path);
  const int right_level = wanted_level == ANY_LEVEL || hardware_level == wanted_level;
  if (!hardware_muted && hardware_level > 0 && right_level) return;
  if (failures++ < SHOWN_FAILURES) {
    fprintf(stderr, "FAIL 1.0.16 after %s: level %d, muted %d, wanted level %d with sound\n", what,
      hardware_level, hardware_muted, wanted_level);
  }
}

static void write_file(const char *saved) {
  durable_save_flush();
  FILE *file = fopen(path, "w");
  fputs(saved, file);
  fclose(file);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  if (failures++ < SHOWN_FAILURES) fprintf(stderr, "FAIL %s\n", what);
}

int yhw_aout_setVolume(int level) {
  hardware_level = level;
  return 0;
}

int yhw_aout_setMute(int muted) {
  hardware_muted = muted;
  return 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "durable_save.h"
#include "settings.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void write_settings(const char *path, const char *text) {
  durable_save_flush();
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static int file_holds(const char *path, const char *text) {
  char content[8192] = "";
  durable_save_flush();
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  content[fread(content, 1, sizeof content - 1, file)] = '\0';
  fclose(file);
  return strstr(content, text) != NULL;
}

int main(void) {
  char path[] = "/tmp/settings-picture-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  write_settings(path, "clock=12\n");
  settings_load(path);
  expect(settings_picture_rate() == UI_PICTURE_RATE_COUNT, "a new box has no saved rate");
  expect(settings_four_three() == UI_FOUR_THREE_BARS, "a new box uses black bars");
  settings_set_four_three(UI_FOUR_THREE_STRETCH);
  expect(file_holds(path, "four_three=2\n"), "Stretch is saved");
  expect(!file_holds(path, "picture_rate"), "another change saves no rate");
  settings_set_picture_rate(UI_PICTURE_RATE_60);
  expect(file_holds(path, "picture_rate=60\n"), "60 Hz is saved");
  write_settings(path, "picture_rate=50\nfour_three=1\n");
  settings_load(path);
  expect(settings_picture_rate() == UI_PICTURE_RATE_50, "a saved 50 Hz loads");
  expect(settings_four_three() == UI_FOUR_THREE_FILL, "a saved Fill loads");
  write_settings(path, "picture_rate=75\nfour_three=9\n");
  settings_load(path);
  expect(settings_picture_rate() == UI_PICTURE_RATE_COUNT, "an unknown rate counts as none");
  expect(settings_four_three() == UI_FOUR_THREE_BARS, "an unknown shape is black bars");
  write_settings(path, "clock=12\n");
  settings_load(path);
  expect(!settings_resolution_offered(), "a new box had no offer of a sharper picture");
  settings_set_resolution_offered();
  expect(file_holds(path, "resolution_offered=1\n"), "the offer is saved");
  expect(!file_holds(path, "resolution="), "the offer saves no resolution");
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings picture tests passed\n");
  return 0;
}

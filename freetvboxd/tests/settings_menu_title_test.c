#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "box_name.h"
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

static void check_defaults(const char *path) {
  write_settings(path, "clock=12\nscreensaver=1\n");
  settings_load(path);
  expect(settings_menu_title() == UI_MENU_TITLE_FREETVBOX,
    "a box with no saved choice shows the wordmark");
  expect(settings_menu_title_fade(), "a box with no saved choice fades the title");
  expect(!strcmp(settings_menu_title_name(), ""), "a box with no saved title has no title");
}

static void check_saved_choices(const char *path) {
  settings_set_menu_title(UI_MENU_TITLE_CUSTOM, "James's box");
  settings_set_menu_title_fade(0);
  settings_load(path);
  expect(settings_menu_title() == UI_MENU_TITLE_CUSTOM, "Custom title is kept");
  expect(!strcmp(settings_menu_title_name(), "James's box"), "the typed title is kept");
  expect(!settings_menu_title_fade(), "the fade toggle Off is kept");
  expect(settings_clock_24_hour() == 0, "the other settings are kept");
  settings_set_menu_title(UI_MENU_TITLE_GREETING, NULL);
  settings_load(path);
  expect(settings_menu_title() == UI_MENU_TITLE_GREETING, "Greeting is kept");
  expect(!strcmp(settings_menu_title_name(), "James's box"),
    "choosing Greeting keeps the typed title");
}

static void check_odd_files(const char *path) {
  write_settings(path, "menu_title_name=A = B\nclock=24\nmenu_title=2\n");
  settings_load(path);
  expect(!strcmp(settings_menu_title_name(), "A = B"), "a title with an equals sign is kept");
  expect(settings_clock_24_hour(), "a line after the title line is read");
  write_settings(path, "menu_title_name=Grandma and Grandpa's big telly\n");
  settings_load(path);
  expect(strlen(settings_menu_title_name()) == UI_MENU_TITLE_NAME_LIMIT,
    "a long saved title is cut to the limit");
  write_settings(path, "menu_title=7\nmenu_title_fade=1\n");
  settings_load(path);
  expect(settings_menu_title() == UI_MENU_TITLE_FREETVBOX,
    "an unknown saved choice falls back to the wordmark");
  settings_set_menu_title(-1, NULL);
  expect(settings_menu_title() == UI_MENU_TITLE_FREETVBOX,
    "an unknown chosen value falls back to the wordmark");
}

static void read_first_line(const char *path, char *out, size_t size) {
  out[0] = '\0';
  FILE *file = fopen(path, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = '\0';
  fclose(file);
  out[strcspn(out, "\n")] = '\0';
}

static void check_box_name(const char *path) {
  char name_path[] = "/tmp/dlna-name-XXXXXX";
  close(mkstemp(name_path));
  unlink(name_path);
  box_name_use_file(name_path);
  char text[64];
  write_settings(path, "menu_title=1\nmenu_title_name=Family telly\n");
  settings_load(path);
  box_name_title(text, sizeof text);
  expect(!strcmp(text, "MightyBox"), "Greeting gives the box name MightyBox");
  settings_set_menu_title(UI_MENU_TITLE_CUSTOM, "The \"big\" TV");
  box_name_title(text, sizeof text);
  expect(!strcmp(text, "The \"big\" TV"), "the web app title keeps quotes");
  expect(box_name_publish() == 0, "the network name is written");
  read_first_line(name_path, text, sizeof text);
  expect(!strcmp(text, "The big TV"), "the network name drops quotes");
  settings_set_menu_title(UI_MENU_TITLE_CUSTOM, "\"<>\"");
  box_name_publish();
  read_first_line(name_path, text, sizeof text);
  expect(!strcmp(text, "MightyBox"), "an all-punctuation title gives MightyBox on the network");
  durable_save_flush();
  unlink(name_path);
}

int main(void) {
  char path[] = "/tmp/settings-menu-title-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  check_defaults(path);
  check_saved_choices(path);
  check_odd_files(path);
  check_box_name(path);
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings menu title tests passed\n");
  return 0;
}

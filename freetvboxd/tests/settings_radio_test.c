#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "durable_save.h"
#include "settings.h"
#include "ui_pip_rules.h"
#include "ui_radio_rules.h"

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

static void test_defaults(const char *path) {
  write_settings(path, "clock=24\n");
  settings_load(path);
  expect(settings_radio_move() == UI_RADIO_MOVE_EVERY_MINUTE, "defaults: move every minute");
  expect(settings_radio_dim() == UI_RADIO_DIM_2_MINUTES, "defaults: dim after 2 minutes");
  expect(settings_radio_black() == UI_RADIO_BLACK_15_MINUTES, "defaults: black after 15 minutes");
  expect(settings_radio_menu(), "defaults: the menu shows radio");
  expect(!settings_radio_favourites_only(), "defaults: Radio shows every station");
  expect(settings_games_menu(), "defaults: the menu shows games");
  expect(settings_network_symbol_always(), "defaults: the network symbol always shows");
  expect(settings_kids_intro() && settings_kids_intro_music(), "defaults: Kids has intro and music");
  expect(settings_pip_corner() == UI_PIP_DEFAULT_CORNER, "defaults: window top right");
}

static void test_round_trip(const char *path) {
  settings_set_radio_move(UI_RADIO_MOVE_EVERY_15_MINUTES);
  settings_set_radio_dim(UI_RADIO_DIM_NEVER);
  settings_set_radio_black(UI_RADIO_BLACK_60_MINUTES);
  settings_set_radio_menu(0);
  settings_set_games_menu(0);
  settings_set_network_symbol_always(0);
  settings_set_kids_intro(0, 0);
  settings_set_radio_favourites_only(1);
  settings_set_pip_corner(3);
  settings_load(path);
  expect(settings_pip_corner() == 3, "saved: window bottom left");
  expect(settings_radio_move() == UI_RADIO_MOVE_EVERY_15_MINUTES, "saved: every 15 minutes");
  expect(settings_radio_dim() == UI_RADIO_DIM_NEVER, "saved: never dim");
  expect(settings_radio_black() == UI_RADIO_BLACK_60_MINUTES, "saved: black after an hour");
  expect(!settings_radio_menu(), "saved: radio out of the menu");
  expect(settings_radio_favourites_only(), "saved: Radio shows favourite stations");
  expect(!settings_favourites_only(), "saved: the TV switch stays apart");
  expect(!settings_games_menu(), "saved: games out of the menu");
  expect(!settings_network_symbol_always(), "saved: the network symbol only at a change");
  expect(!settings_kids_intro() && !settings_kids_intro_music(), "saved: no Kids intro, no music");
  settings_set_kids_intro(1, 0);
  settings_load(path);
  expect(settings_kids_intro() && !settings_kids_intro_music(), "saved: the intro with no music");
  expect(settings_clock_24_hour(), "saved: the clock is kept");
}

static void test_switch_of_an_older_version(const char *path) {
  write_settings(path, "clock=24\npip_focus_border=0\npip_corner=3\nradio_menu=0\n");
  settings_load(path);
  expect(settings_clock_24_hour() && settings_pip_corner() == 3 && !settings_radio_menu(),
    "older file: the settings around the removed border switch load");
  settings_set_radio_menu(1);
  settings_load(path);
  expect(settings_clock_24_hour() && settings_pip_corner() == 3 && settings_radio_menu(),
    "older file: they stay after the next change");
}

static void test_bad_values(const char *path) {
  write_settings(path, "radio_move=9\nradio_dim=-4\nradio_black=12\nradio_menu=2\ngames_menu=0\n"
    "pip_corner=9\npip_focus_outline=7\n");
  settings_load(path);
  expect(settings_radio_move() == UI_RADIO_MOVE_EVERY_MINUTE, "bad: move falls back");
  expect(settings_radio_dim() == UI_RADIO_DIM_2_MINUTES, "bad: dim falls back");
  expect(settings_radio_black() == UI_RADIO_BLACK_15_MINUTES, "bad: black falls back");
  expect(settings_radio_menu() == 1, "bad: any non-zero shows radio in the menu");
  expect(!settings_games_menu(), "bad: a saved zero keeps games out of the menu");
  expect(settings_pip_corner() == UI_PIP_DEFAULT_CORNER, "bad: corner falls back");
}

int main(void) {
  char path[] = "/tmp/settings-radio-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  test_defaults(path);
  test_round_trip(path);
  test_switch_of_an_older_version(path);
  test_bad_values(path);
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings radio tests passed\n");
  return 0;
}

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "kids_menu.h"
#include "kids_menu_api.h"
#include "kids_pictures.h"

#define KIDS_CHANNEL "0a0b0c0d"
#define NEWS_CHANNEL "0e0f1011"

static int failures;
static char folder[128];
static char rules_file[160];
static char open_file[160];
static char pin_file[160];
static struct kids_request request;
static struct ui_kids_rules rules;

static void expect(int condition, const char *test, const char *what);
static void test_never_chosen(void);
static void test_states_of_four_boxes(void);
static void test_found_lists(void);
static void test_own_lists(void);
static void test_lock_keeps_lists(void);
static void test_lock_before_lists(void);
static void test_lock_while_showing(void);
static void test_power_on_choice_turned_off(void);
static void test_file_with_no_lock_line(void);
static void test_pin_comes_back(void);
static void test_round_trip(void);
static void test_damaged_files_stay_closed(void);
static void test_unreadable_files_stay_closed(void);
static void test_power_cut_while_open(void);
static void test_power_cut_after_leaving(void);
static void test_standby_is_saved(void);
static void test_pin_turned_off(void);
static void test_turned_off(void);
static void test_bedtime_change_ends_extra_time(void);
static void test_blocked_channel_leaves(void);
static void test_phone_rule(void);
static void test_request_reads(void);
static void test_request_refusals(void);
static void test_patch(void);
static void test_lock_patch(void);
static void test_json(void);
static void test_pictures(void);
static void set_pin(int on);
static void start(enum ui_kids_opens opens);
static void restart(void);
static enum ui_kids_phase phase_at(int hour, int clock_known, int enabled);
static struct ui_kids_moment moment_at(int hour, int clock_known);
static void write_file(const char *path, const char *text);
static int refused(const char *body);

int main(void) {
  setenv("TZ", "Australia/Sydney", 1);
  tzset();
  snprintf(folder, sizeof folder, "/tmp/kids_menu_test.%d", (int)getpid());
  mkdir(folder, 0755);
  snprintf(rules_file, sizeof rules_file, "%s/kids-menu", folder);
  snprintf(open_file, sizeof open_file, "%s/kids-menu-open", folder);
  snprintf(pin_file, sizeof pin_file, "%s/settings-lock", folder);
  settings_lock_load(pin_file, settings_lock_clock());
  test_never_chosen();
  test_states_of_four_boxes();
  test_found_lists();
  test_own_lists();
  test_lock_keeps_lists();
  test_lock_before_lists();
  test_lock_while_showing();
  test_power_on_choice_turned_off();
  test_file_with_no_lock_line();
  test_pin_comes_back();
  set_pin(1);
  test_round_trip();
  test_damaged_files_stay_closed();
  test_unreadable_files_stay_closed();
  test_power_cut_while_open();
  test_power_cut_after_leaving();
  test_standby_is_saved();
  test_pin_turned_off();
  test_turned_off();
  test_bedtime_change_ends_extra_time();
  test_blocked_channel_leaves();
  test_phone_rule();
  test_request_reads();
  test_request_refusals();
  test_patch();
  test_lock_patch();
  test_json();
  test_pictures();
  unlink(rules_file);
  unlink(open_file);
  set_pin(0);
  rmdir(folder);
  if (failures) return 1;
  printf("kids menu: all tests passed\n");
  return 0;
}

static void test_never_chosen(void) {
  restart();
  expect(!kids_menu_chosen() && phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "never chosen",
    "a box that never used the kids menu shows the full menu");
  expect(!kids_menu_open() && phase_at(12, 1, 1) == UI_KIDS_OPEN, "never chosen",
    "Kids opens from the menu");
  expect(access(open_file, F_OK) && access(rules_file, F_OK), "never chosen",
    "and that writes no file");
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "never chosen",
    "a restart opens the full menu");
}

static void test_states_of_four_boxes(void) {
  static const struct {
    const char *name;
    int lock;
    int pin;
  } boxes[] = {{"no file", 0, 0}, {"PIN only", 0, 1}, {"lock and PIN", 1, 1},
    {"lock with no PIN", 1, 0}};
  for (int i = 0; i < 4; i++) {
    const int locked = boxes[i].lock && boxes[i].pin;
    unlink(rules_file);
    unlink(open_file);
    set_pin(1);
    restart();
    if (boxes[i].lock) {
      kids_menu_saved_copy(&rules);
      rules.locked = 1;
      rules.bedtime.on = 1;
      kids_menu_replace(&rules);
    }
    set_pin(boxes[i].pin);
    kids_menu_copy(&rules);
    expect(kids_menu_locked() == locked && rules.locked == locked && rules.bedtime.on == locked,
      boxes[i].name, "the lock needs its own setting and a PIN");
    expect((rules.sharing == UI_KIDS_SHARING_PAUSED) == locked, boxes[i].name,
      "sharing pauses only while it is locked");
    phase_at(12, 1, 1);
    expect(!kids_menu_open() && phase_at(12, 1, 1) == UI_KIDS_OPEN, boxes[i].name, "it opens");
    expect((phase_at(21, 1, 1) == UI_KIDS_BEDTIME) == locked, boxes[i].name, "bedtime");
    expect((phase_at(12, 0, 1) == UI_KIDS_NO_CLOCK) == locked, boxes[i].name, "no clock");
    restart();
    expect((phase_at(12, 1, 1) == UI_KIDS_OPEN) == locked, boxes[i].name, "after a power cut");
    kids_menu_open();
    phase_at(12, 1, 1);
    kids_menu_note_standby();
    expect((phase_at(12, 1, 1) == UI_KIDS_OPEN) == locked, boxes[i].name, "after standby");
    kids_menu_saved_copy(&rules);
    expect(rules.locked == boxes[i].lock, boxes[i].name, "the saved lock stays");
  }
}

static const struct ui_channel found_channels[] = {
  {.number = 2, .name = "ABC TV", .uuid = NEWS_CHANNEL},
  {.number = 22, .name = "ABC Kids", .uuid = KIDS_CHANNEL},
};
static const struct ui_recording found_recordings[] = {
  {.title = "Bluey", .channel_uuid = KIDS_CHANNEL, .rating = UI_RATING_G},
  {.title = "Octonauts", .channel_uuid = KIDS_CHANNEL, .rating = UI_RATING_G},
};

static void test_found_lists(void) {
  unlink(rules_file);
  restart();
  expect(kids_menu_find(found_channels, 2, found_recordings, 1) &&
    !kids_menu_find(found_channels, 2, found_recordings, 1), "found", "a change is reported once");
  static struct ui_kids_rules saved_rules;
  kids_menu_copy(&rules);
  kids_menu_saved_copy(&saved_rules);
  expect(ui_kids_channel_chosen(&rules, KIDS_CHANNEL) && ui_kids_series_chosen(&rules, "Bluey") &&
    rules.game_count == UI_KIDS_BUILT_IN_GAMES &&
    ui_kids_channel_chosen(&saved_rules, KIDS_CHANNEL), "found",
    "the shelves, the player and Settings all use the lists that were found");
  kids_menu_find(found_channels, 2, found_recordings, 2);
  kids_menu_copy(&rules);
  expect(ui_kids_series_chosen(&rules, "Octonauts"), "found", "a new children's series is added");
  kids_menu_forget_channel(KIDS_CHANNEL);
  kids_menu_copy(&rules);
  expect(!rules.channel_count && access(rules_file, F_OK), "found",
    "a blocked channel leaves with no file written");
}

static void test_own_lists(void) {
  unlink(rules_file);
  restart();
  kids_menu_find(found_channels, 2, found_recordings, 1);
  kids_menu_saved_copy(&rules);
  rules.limit = UI_LIMIT_PG;
  kids_menu_replace(&rules);
  restart();
  kids_menu_find(found_channels, 2, found_recordings, 2);
  kids_menu_copy(&rules);
  expect(rules.limit == UI_LIMIT_PG && rules.series_count == 2 && !rules.own_channels, "own lists",
    "another setting keeps no list");
  kids_menu_saved_copy(&rules);
  ui_kids_choose_series(&rules, "Octonauts", 0);
  kids_menu_replace(&rules);
  restart();
  kids_menu_find(found_channels, 2, found_recordings, 2);
  kids_menu_copy(&rules);
  expect(rules.own_series && rules.series_count == 1 && !rules.own_channels && !rules.own_games &&
    rules.channel_count == 1, "own lists", "a changed list stays, and the two others are found");
}

static void test_lock_keeps_lists(void) {
  unlink(rules_file);
  set_pin(1);
  restart();
  kids_menu_find(found_channels, 2, found_recordings, 1);
  kids_menu_saved_copy(&rules);
  rules.locked = 1;
  kids_menu_replace(&rules);
  for (int again = 0; again < 2; again++) {
    kids_menu_find(found_channels, 2, found_recordings, 2);
    kids_menu_copy(&rules);
    expect(rules.locked && rules.series_count == 1 && rules.channel_count == 1 &&
      rules.game_count == UI_KIDS_BUILT_IN_GAMES, "lock", "the lock adds no new series");
    restart();
  }
}

static void test_lock_before_lists(void) {
  unlink(rules_file);
  set_pin(1);
  restart();
  kids_menu_saved_copy(&rules);
  rules.limit = UI_LIMIT_PG;
  expect(!kids_menu_locks_too_soon(&rules, 0), "early lock", "other changes do not wait");
  rules.locked = 1;
  expect(kids_menu_locks_too_soon(&rules, 0), "early lock", "no lock before the lists are read");
  expect(!kids_menu_locks_too_soon(&rules, 1), "early lock",
    "a home with no children's channel can lock when they are read");
  rules.own_channels = 1;
  expect(kids_menu_locks_too_soon(&rules, 0), "early lock", "the recordings count too");
  rules.own_series = 1;
  expect(!kids_menu_locks_too_soon(&rules, 0), "early lock", "own lists need no reading");
  rules.own_channels = rules.own_series = 0;
  kids_menu_find(found_channels, 2, found_recordings, 1);
  kids_menu_saved_copy(&rules);
  rules.locked = 1;
  kids_menu_replace(&rules);
  expect(!kids_menu_locks_too_soon(&rules, 0), "early lock",
    "a locked menu can change right after a start");
  expect(!strcmp(kids_answer_text(KIDS_LISTS_LOADING),
    "The channels are still loading. Try again in 1 minute"), "early lock", "the words");
}

static void test_lock_while_showing(void) {
  unlink(rules_file);
  unlink(open_file);
  set_pin(1);
  restart();
  phase_at(12, 1, 1);
  kids_menu_open();
  phase_at(12, 1, 1);
  kids_menu_saved_copy(&rules);
  rules.locked = 1;
  kids_menu_replace(&rules);
  struct ui_kids_state state;
  phase_at(12, 1, 1);
  kids_menu_state(&state);
  expect(state.locked && state.phase == UI_KIDS_OPEN, "lock while open", "it is locked at once");
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "lock while open", "also after a power cut");
}

static void test_power_on_choice_turned_off(void) {
  set_pin(1);
  for (int left = 0; left < 2; left++) {
    start(UI_KIDS_AT_POWER_ON);
    restart();
    expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "power on turned off", "the box starts in Kids");
    if (left) kids_menu_leave();
    kids_menu_saved_copy(&rules);
    rules.opens = UI_KIDS_FROM_MENU;
    expect(!kids_menu_replace(&rules), "power on turned off", "saved");
    expect(phase_at(12, 1, 1) == (left ? UI_KIDS_FULL_MENU : UI_KIDS_OPEN), "power on turned off",
      "the change itself opens and closes nothing");
    restart();
    expect(phase_at(12, 1, 1) == (left ? UI_KIDS_FULL_MENU : UI_KIDS_OPEN), "power on turned off",
      left ? "a menu that a parent left stays closed after a power cut"
        : "a locked menu that shows is still there after a power cut");
  }
}

static void test_file_with_no_lock_line(void) {
  set_pin(1);
  static const struct {
    const char *text;
    int locked;
    int shows;
  } files[] = {{"opens=1\nchannel=" NEWS_CHANNEL "\n", 1, 1}, {"opens=2\n", 1, 1}, {"", 1, 1},
    {"stop=0\n", 1, 1}, {"opens=0\nchannel=" NEWS_CHANNEL "\n", 0, 0},
    {"opens=1\nlocked=0\nbedtime=1 1170 1230 360\n", 0, 1}, {"opens=1\nlocked=x\n", 1, 1}};
  for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
    write_file(rules_file, files[i].text);
    restart();
    kids_menu_find(found_channels, 2, found_recordings, 1);
    kids_menu_saved_copy(&rules);
    expect(kids_menu_locked() == files[i].locked && (rules.opens != UI_KIDS_OFF) == files[i].shows,
      "no lock line", files[i].text);
    expect(rules.own_channels && !ui_kids_channel_chosen(&rules, KIDS_CHANNEL), "no lock line",
      "the lists in the file stay as they are");
    expect(files[i].locked || !rules.bedtime.on, "no lock line", "no bedtime with no lock");
  }
}

static void test_pin_comes_back(void) {
  start(UI_KIDS_FROM_MENU);
  kids_menu_open();
  phase_at(12, 1, 1);
  set_pin(0);
  expect(phase_at(21, 1, 1) == UI_KIDS_OPEN && !kids_menu_locked(), "PIN",
    "with no PIN the menu is open and bedtime ends");
  set_pin(1);
  expect(phase_at(21, 1, 1) == UI_KIDS_BEDTIME, "PIN", "a new PIN locks it again");
  set_pin(0);
  phase_at(12, 1, 1);
  kids_menu_leave();
  set_pin(1);
  phase_at(12, 1, 1);
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "PIN", "a menu that was left stays closed");
}

static void test_round_trip(void) {
  start(UI_KIDS_AT_POWER_ON);
  rules.stop = UI_KIDS_FINISH_PROGRAMME;
  rules.leave = UI_KIDS_LEAVE_IN_SET_HOURS;
  rules.limit_from = UI_KIDS_LIMIT_SHARED;
  rules.phone = UI_KIDS_PHONE_CHOSEN;
  rules.sharing = UI_KIDS_SHARING_LEFT;
  rules.limit = UI_LIMIT_PG;
  rules.buttons = UI_KIDS_ARROWS;
  rules.bedtime = (struct ui_kids_bedtime){0, 1200, 1260, 420};
  ui_kids_choose_series(&rules, "Ben And Holly's Little Kingdom = fun", 1);
  ui_kids_choose_game(&rules, "/media/usb/Games/My game.gba", 1);
  expect(!kids_menu_replace(&rules), "round trip", "saved");
  restart();
  static struct ui_kids_rules read;
  kids_menu_copy(&read);
  expect(read.stop == rules.stop && read.leave == rules.leave && read.phone == rules.phone &&
    read.limit_from == rules.limit_from && read.sharing == rules.sharing &&
    read.limit == rules.limit && read.buttons == UI_KIDS_ARROWS &&
    !memcmp(&read.bedtime, &rules.bedtime, sizeof read.bedtime),
    "round trip", "every setting comes back");
  expect(ui_kids_channel_chosen(&read, KIDS_CHANNEL) &&
    ui_kids_series_chosen(&read, "Ben And Holly's Little Kingdom = fun") &&
    ui_kids_game_chosen(&read, "/media/usb/Games/My game.gba"), "round trip",
    "every choice comes back");
}

static void test_damaged_files_stay_closed(void) {
  write_file(rules_file, "opens=7\nexit=9\nleave=x\nlimit=99\nbedtime=1 5 5 5\n");
  write_file(open_file, "?");
  restart();
  kids_menu_copy(&rules);
  expect(rules.opens == UI_KIDS_AT_POWER_ON && rules.leave == UI_KIDS_LEAVE_WITH_PIN &&
    rules.buttons == UI_KIDS_MENU_TEXT &&
    rules.limit == UI_LIMIT_G && rules.bedtime.on && rules.bedtime.weekdays == 1170, "damaged",
    "damaged settings take the closed value");
  expect(phase_at(21, 1, 1) == UI_KIDS_BEDTIME, "damaged", "and the box does not open");
  write_file(rules_file, "opens=1\n");
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "damaged", "a damaged open file means the kids menu");
}

static void hide_file(const char *path) {
  char kept[300];
  snprintf(kept, sizeof kept, "%s.kept", path);
  expect(!rename(path, kept) && !symlink(path, path), "unreadable", "the file does not open");
}

static void show_file(const char *path) {
  char kept[300];
  snprintf(kept, sizeof kept, "%s.kept", path);
  rename(kept, path);
}

static void test_unreadable_files_stay_closed(void) {
  start(UI_KIDS_FROM_MENU);
  hide_file(rules_file);
  restart();
  expect(kids_menu_chosen() && phase_at(12, 1, 1) != UI_KIDS_FULL_MENU, "unreadable",
    "the full menu does not open");
  kids_menu_forget_channel(KIDS_CHANNEL);
  show_file(rules_file);
  kids_menu_saved_copy(&rules);
  expect(kids_menu_replace(&rules) != 0, "unreadable",
    "choices made without the file are not saved over it");
  kids_menu_saved_copy(&rules);
  expect(rules.opens == UI_KIDS_FROM_MENU && ui_kids_channel_chosen(&rules, KIDS_CHANNEL),
    "unreadable", "the choices of the family are back");
  expect(!kids_menu_replace(&rules), "unreadable", "the next save works");
  hide_file(rules_file);
  restart();
  phase_at(12, 1, 1);
  show_file(rules_file);
  kids_menu_leave();
  kids_menu_saved_copy(&rules);
  expect(rules.opens == UI_KIDS_FROM_MENU && phase_at(12, 1, 1) == UI_KIDS_FULL_MENU,
    "unreadable", "leaving with the PIN reads the file again");
  hide_file(rules_file);
  restart();
  kids_menu_saved_copy(&rules);
  rules.opens = UI_KIDS_OFF;
  expect(!kids_menu_replace(&rules), "unreadable", "a file that never reads can be replaced");
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "unreadable", "the new choice stays");
  char kept[300];
  snprintf(kept, sizeof kept, "%s.kept", rules_file);
  unlink(kept);
  start(UI_KIDS_FROM_MENU);
  kids_menu_open();
  hide_file(open_file);
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "unreadable", "an open kids menu stays open");
  show_file(open_file);
}

static void test_power_cut_while_open(void) {
  for (int opens = UI_KIDS_FROM_MENU; opens <= UI_KIDS_AT_POWER_ON; opens++) {
    start((enum ui_kids_opens)opens);
    kids_menu_open();
    expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "power cut", "open before the cut");
    restart();
    struct ui_kids_state state;
    kids_menu_state(&state);
    expect(state.phase == UI_KIDS_NO_CLOCK && kids_menu_controls(), "power cut",
      "closed from the first moment, before the first step");
    expect(phase_at(12, 0, 1) == UI_KIDS_NO_CLOCK, "power cut", "closed until the time arrives");
    expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "power cut", "the kids menu when it does");
    expect(phase_at(21, 1, 1) == UI_KIDS_BEDTIME, "power cut", "bedtime at night");
    const struct ui_kids_moment moment = moment_at(21, 1);
    kids_menu_add_time(&moment, 60);
    expect(phase_at(21, 1, 1) == UI_KIDS_OPEN, "power cut", "extra time opens it");
    restart();
    expect(phase_at(21, 0, 1) == UI_KIDS_NO_CLOCK && phase_at(21, 1, 1) == UI_KIDS_BEDTIME,
      "power cut", "and a power cut ends extra time");
  }
}

static void test_power_cut_after_leaving(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_open();
  kids_menu_leave();
  expect(phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "leave", "a parent has the full menu");
  restart();
  expect(phase_at(12, 0, 1) == UI_KIDS_NO_CLOCK, "leave",
    "a power cut brings the kids menu back when it opens at power on");
  start(UI_KIDS_FROM_MENU);
  kids_menu_open();
  kids_menu_leave();
  restart();
  expect(phase_at(12, 0, 1) == UI_KIDS_FULL_MENU, "leave",
    "from the menu, a parent who left keeps the full menu");
}

static void test_standby_is_saved(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_leave();
  kids_menu_note_standby();
  expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "standby", "standby opens the kids menu");
  rules.opens = UI_KIDS_FROM_MENU;
  kids_menu_replace(&rules);
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "standby", "and it was saved");
}

static void test_pin_turned_off(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_open();
  expect(phase_at(12, 1, 0) == UI_KIDS_FULL_MENU, "pin", "a version with no kids menu shows none");
  expect(phase_at(12, 1, 1) == UI_KIDS_OPEN, "pin", "and the next version brings it back");
}

static void test_turned_off(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_open();
  rules.opens = UI_KIDS_OFF;
  kids_menu_replace(&rules);
  expect(phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "off", "off leaves the kids menu");
  restart();
  expect(phase_at(12, 1, 1) == UI_KIDS_FULL_MENU, "off", "and stays off after a restart");
}

static void test_bedtime_change_ends_extra_time(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_open();
  phase_at(21, 1, 1);
  const struct ui_kids_moment moment = moment_at(21, 1);
  kids_menu_add_time(&moment, 60);
  rules.bedtime.weekdays = 1200;
  kids_menu_replace(&rules);
  expect(phase_at(21, 1, 1) == UI_KIDS_BEDTIME, "bedtime", "a new bedtime replaces extra time");
}

static void test_blocked_channel_leaves(void) {
  start(UI_KIDS_AT_POWER_ON);
  expect(!kids_menu_forget_channel(KIDS_CHANNEL), "blocked", "saved");
  restart();
  kids_menu_copy(&rules);
  expect(!ui_kids_channel_chosen(&rules, KIDS_CHANNEL), "blocked",
    "a channel that a parent blocks leaves the kids menu");
}

static void test_phone_rule(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_open();
  phase_at(12, 1, 1);
  expect(!kids_menu_phone_refused(NEWS_CHANNEL, NULL), "phone", "phones are left alone at first");
  rules.phone = UI_KIDS_PHONE_CHOSEN;
  ui_kids_choose_series(&rules, "Bluey", 1);
  kids_menu_replace(&rules);
  expect(kids_menu_phone_refused(NEWS_CHANNEL, NULL) &&
    !kids_menu_phone_refused(KIDS_CHANNEL, NULL) && !kids_menu_phone_refused("", "bluey") &&
    kids_menu_phone_refused("", ""), "phone", "only chosen things play on a phone");
  phase_at(21, 1, 1);
  expect(kids_menu_phone_refused(KIDS_CHANNEL, NULL), "phone", "nothing plays at bedtime");
  kids_menu_leave();
  phase_at(21, 1, 1);
  expect(!kids_menu_phone_refused(NEWS_CHANNEL, NULL), "phone", "the full menu ends the rule");
}

static void test_request_reads(void) {
  char problem[200];
  expect(!kids_request_read("{\"pin\":\"4821\",\"opens\":\"power_on\",\"bedtime_weekdays\":\"19:45\","
    "\"rating_limit\":\"pg\",\"at_bedtime\":\"finish\",\"series\":{\"title\":\"Bluey\","
    "\"chosen\":true}}", KIDS_CHANGE, &request, problem, sizeof problem), "read", "a full change");
  expect(request.has_pin && !strcmp(request.pin, "4821") &&
    request.patch.values.opens == UI_KIDS_AT_POWER_ON &&
    request.patch.values.bedtime.weekdays == 1185 && request.patch.values.limit == UI_LIMIT_PG &&
    request.patch.values.stop == UI_KIDS_FINISH_PROGRAMME && request.patch.has_series, "read",
    "every field is read");
  expect(!kids_request_read("{\"minutes\":30,\"pin\":\"4821\"}", KIDS_ADD_TIME, &request, problem,
    sizeof problem) && request.minutes == 30, "read", "extra time");
  expect(!kids_request_read("", KIDS_OPEN, &request, problem, sizeof problem) && !request.has_pin,
    "read", "open needs no body");
}

static void test_request_refusals(void) {
  char problem[200];
  expect(refused("{}") && refused("[]") && refused("{\"opens\":\"always\"}") &&
    refused("{\"bedtime_weekdays\":\"12:00\"}") && refused("{\"bedtime_weekends\":\"20:10\"}") &&
    refused("{\"morning\":\"+6:00\"}") && refused("{\"nonsense\":1}") &&
    refused("{\"channel\":{\"uuid\":\"zz\",\"chosen\":true}}") &&
    refused("{\"series\":{\"title\":\"a\\nopens=0\",\"chosen\":true}}") &&
    refused("{\"game\":{\"id\":\"snake\"}}") && refused("{\"opens\":\"off\",\"pin\":\"12\"}") &&
    refused("{\"game\":{\"id\":\"snake\",\"chosen\":true},"
      "\"series\":{\"title\":\"Bluey\",\"chosen\":true}}"), "refusals", "bad changes are refused");
  expect(kids_request_read("{\"minutes\":45}", KIDS_ADD_TIME, &request, problem, sizeof problem) &&
    kids_request_read("{}", KIDS_ADD_TIME, &request, problem, sizeof problem), "refusals",
    "only 15, 30 or 60 more minutes");
}

static void test_patch(void) {
  char problem[200];
  start(UI_KIDS_OFF);
  kids_request_read("{\"channel\":{\"uuid\":\"" NEWS_CHANNEL "\",\"chosen\":true}}", KIDS_CHANGE,
    &request, problem, sizeof problem);
  expect(kids_patch_apply(&request.patch, 1, 1, &rules) == KIDS_CHANNEL_BLOCKED &&
    !ui_kids_channel_chosen(&rules, NEWS_CHANNEL), "patch", "a blocked channel can't be chosen");
  expect(kids_patch_apply(&request.patch, 0, 1, &rules) == KIDS_DONE &&
    ui_kids_channel_chosen(&rules, NEWS_CHANNEL), "patch", "a free one can");
}

static void test_lock_patch(void) {
  static const struct {
    const char *body;
    int locked;
    int pin;
    enum kids_answer answer;
  } cases[] = {
    {"{\"locked\":true}", 0, 1, KIDS_DONE}, {"{\"locked\":true}", 0, 0, KIDS_NO_PIN},
    {"{\"locked\":false}", 1, 0, KIDS_DONE}, {"{\"opens\":\"off\"}", 0, 0, KIDS_DONE},
    {"{\"bedtime\":true}", 0, 1, KIDS_LOCK_FIRST}, {"{\"bedtime\":true}", 1, 1, KIDS_DONE},
    {"{\"bedtime\":true}", 1, 0, KIDS_NO_PIN}, {"{\"bedtime\":false}", 0, 0, KIDS_DONE},
    {"{\"opens\":\"power_on\"}", 0, 1, KIDS_LOCK_FIRST},
    {"{\"opens\":\"power_on\",\"locked\":true}", 0, 1, KIDS_DONE},
    {"{\"bedtime\":true,\"locked\":true}", 0, 1, KIDS_DONE},
    {"{\"bedtime\":true,\"locked\":false}", 1, 1, KIDS_LOCK_FIRST},
  };
  char problem[200];
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    ui_kids_start_choices(&rules, NULL, 0, NULL);
    rules.locked = cases[i].locked;
    expect(!kids_request_read(cases[i].body, KIDS_CHANGE, &request, problem, sizeof problem) &&
      kids_patch_apply(&request.patch, 0, cases[i].pin, &rules) == cases[i].answer, "lock patch",
      cases[i].body);
  }
  expect(refused("{\"exit_buttons\":\"menu\"}") &&
    !kids_request_read("{\"exit_buttons\":\"arrows\"}", KIDS_CHANGE, &request, problem,
      sizeof problem) && request.patch.values.buttons == UI_KIDS_ARROWS, "lock patch",
    "the buttons to leave Kids");
  expect(refused("{\"locked\":\"yes\"}") && !strcmp(kids_answer_text(KIDS_NO_PIN),
    "Set a Settings PIN first"), "lock patch", "the words that the web app waits for");
}

static void test_json(void) {
  start(UI_KIDS_AT_POWER_ON);
  kids_menu_open();
  memset(&request, 0, sizeof request);
  const struct ui_kids_moment moment = moment_at(19, 1);
  kids_menu_step(1, &moment, &request.state);
  kids_menu_copy(&request.rules);
  request.pin_needed = 1;
  request.locked_now = 1;
  char *text = kids_menu_json(&request, 1, 0);
  cJSON *json = cJSON_Parse(text);
  const cJSON *now = cJSON_GetObjectItem(json, "now");
  expect(!strcmp(cJSON_GetObjectItem(json, "opens")->valuestring, "power_on") &&
    !strcmp(cJSON_GetObjectItem(json, "bedtime_weekdays")->valuestring, "19:30") &&
    cJSON_GetArraySize(cJSON_GetObjectItem(json, "channels")) == 1 &&
    !strcmp(cJSON_GetObjectItem(now, "phase")->valuestring, "open") &&
    cJSON_GetObjectItem(now, "seconds_left")->valueint == 1800, "json", "settings and state");
  expect(cJSON_IsTrue(cJSON_GetObjectItem(json, "locked")) &&
    cJSON_IsTrue(cJSON_GetObjectItem(json, "locked_now")) &&
    cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(json, "own_lists"), "series")), "json",
    "the lock and the lists that the box no longer changes");
  expect(!cJSON_GetObjectItem(json, "pin"), "json", "no PIN in the answer");
  cJSON_Delete(json);
  cJSON_free(text);
}

static void test_pictures(void) {
  static uint32_t pixels[KIDS_PICTURE_PIXELS];
  static uint32_t read[KIDS_PICTURE_PIXELS];
  static struct kids_picture_turns turns;
  char pictures[160];
  snprintf(pictures, sizeof pictures, "%s/pictures", folder);
  kids_pictures_use(pictures);
  start(UI_KIDS_AT_POWER_ON);
  ui_kids_choose_series(&rules, "Bluey", 1);
  ui_kids_choose_series(&rules, "Play School", 1);
  pixels[0] = 0xff112233;
  pixels[KIDS_PICTURE_PIXELS - 1] = 0xff445566;
  expect(!kids_picture_saved("Bluey") && !kids_picture_save("Bluey", pixels) &&
    kids_picture_saved("BLUEY"), "pictures", "one picture for one series");
  expect(!kids_picture_load("Bluey", read) && !memcmp(pixels, read, sizeof pixels), "pictures",
    "the picture comes back");
  expect(kids_picture_wanted(&turns, &rules, 100000) == 1 &&
    kids_picture_wanted(&turns, &rules, 100030) == -1 &&
    kids_picture_wanted(&turns, &rules, 100000 + KIDS_PICTURE_RETRY_SECONDS) == 1, "pictures",
    "only a missing picture is fetched, and tried again later");
  expect(!kids_pictures_trim(&rules, 0), "pictures", "chosen series keep their picture");
  ui_kids_choose_series(&rules, "Bluey", 0);
  expect(kids_pictures_trim(&rules, 0) == 1 && !kids_picture_saved("Bluey"), "pictures",
    "a series that is no longer chosen loses it");
  kids_picture_save("Arthur", pixels);
  kids_picture_save("Bluey", pixels);
  kids_picture_save("Play School", pixels);
  expect(!kids_pictures_trim(&rules, 3) && kids_pictures_trim(&rules, 2) == 1 &&
    kids_picture_saved("Play School"), "pictures",
    "programmes on a chosen channel keep a set number of pictures");
  expect(kids_picture_saved("Arthur") + kids_picture_saved("Bluey") == 1, "pictures",
    "one of the two goes");
  expect(KIDS_PICTURES_LIMIT * KIDS_PICTURE_PIXELS * 4 <= 100000000 && KIDS_PICTURES_LIMIT > 100,
    "pictures", "the kept pictures stay below 100 MB");
  expect(kids_picture_due(&turns, 5, "Hey Duggee", 100) &&
    !kids_picture_due(&turns, 5, "Hey Duggee", 200) &&
    kids_picture_due(&turns, 5, "Octonauts", 200), "pictures",
    "each new programme is asked for once");
  ui_kids_choose_series(&rules, "Play School", 0);
  kids_pictures_trim(&rules, 0);
  rmdir(pictures);
}

static void start(enum ui_kids_opens opens) {
  unlink(rules_file);
  unlink(open_file);
  restart();
  ui_kids_start_choices(&rules, NULL, 0, NULL);
  rules.opens = opens;
  rules.locked = 1;
  rules.bedtime.on = 1;
  ui_kids_choose_channel(&rules, KIDS_CHANNEL, 1);
  if (kids_menu_replace(&rules)) expect(0, "start", "the settings could not be saved");
}

static void set_pin(int on) {
  if (on ? settings_lock_set("2468") : settings_lock_clear()) expect(0, "PIN", "not saved");
}

static void restart(void) {
  kids_menu_load(rules_file, open_file);
}

static enum ui_kids_phase phase_at(int hour, int clock_known, int enabled) {
  const struct ui_kids_moment moment = moment_at(hour, clock_known);
  struct ui_kids_state state;
  kids_menu_step(enabled, &moment, &state);
  return state.phase;
}

static struct ui_kids_moment moment_at(int hour, int clock_known) {
  struct tm local = {.tm_year = 126, .tm_mon = 11, .tm_mday = 22, .tm_hour = hour, .tm_isdst = -1};
  const int64_t clock = (int64_t)mktime(&local);
  return (struct ui_kids_moment){clock, clock_known, 1000 + hour * 3600, 0};
}

static void write_file(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static int refused(const char *body) {
  char problem[200] = "";
  return kids_request_read(body, KIDS_CHANGE, &request, problem, sizeof problem) && problem[0];
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

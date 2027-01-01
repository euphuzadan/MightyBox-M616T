#include "key_presses.h"
#include "remote_buttons.h"

#define LIVE_BUTTON_LEAD "live button: "
#define HALF_AN_HOUR 1800
#define FOUR_HOURS 14400
#define LIVE_BUTTON_KEYS 2
#define NETFLIX_REMOTE_CODE 0xa0
#define NETFLIX_REMOTE_RAW 0x10384664
#define LIVE_BUTTON_FRAME_MS 100

static const enum ui_key live_button_keys[LIVE_BUTTON_KEYS] = {UI_KEY_NETFLIX, UI_KEY_APPS};
static struct player_view live_button_view;
static int live_button_skips;
static struct key_presses live_button_presses;

int64_t monotonic_ms(void) {
  return lv_tick_get();
}

static void pretend_live_pause(int paused) {
  struct ui_timeshift *shift = &live_button_view.timeshift;
  if (paused) shift->shifted = 1;
  shift->paused = paused;
  shift->speed = 1;
  live_button_view.wanted_paused = paused;
  live_button_view.wanted_speed = 1;
}

static void pretend_live_speed(int speed) {
  struct ui_timeshift *shift = &live_button_view.timeshift;
  if (speed < 0) shift->shifted = 1;
  if (!shift->shifted) return;
  shift->paused = 0;
  shift->speed = speed;
  live_button_view.wanted_paused = 0;
  live_button_view.wanted_speed = speed;
}

static void pretend_live_skip(int seconds) {
  struct ui_timeshift *shift = &live_button_view.timeshift;
  live_button_skips++;
  live_button_view.wanted_paused = 0;
  if (!shift->shifted && seconds > 0) return;
  shift->behind_seconds -= seconds;
  shift->shifted = shift->behind_seconds > 0;
  shift->paused = 0;
  if (shift->shifted) return;
  shift->behind_seconds = 0;
  shift->speed = 1;
  live_button_view.wanted_speed = 1;
}

static void tell_live_button_view(void) {
  player_on_screen_tell_live_pause(&live_button_view);
  run_for(100);
}

static void fall_behind_live(int seconds) {
  live_button_view.timeshift.shifted = 1;
  live_button_view.timeshift.behind_seconds = seconds;
  tell_live_button_view();
}

static void expect_live_button(int holds, const char *when, const char *what) {
  char check[200];
  snprintf(check, sizeof check, LIVE_BUTTON_LEAD "%s: %s", when, what);
  expect(holds, check);
}

static int seconds_behind_live(void) {
  struct ui_now_playing now;
  ui_now_playing(&now);
  return now.behind_live_seconds;
}

static void expect_at_live(const char *when) {
  struct ui_now_playing now;
  ui_now_playing(&now);
  expect_live_button(ui_watching() && now.state == UI_PLAYING_PLAYS, when, "live TV plays");
  expect_live_button(!now.behind_live_seconds && !now.paused, when, "it is at live");
  expect_live_button(!live_button_view.timeshift.shifted, when, "the player is at live");
}

static void press_live_button(enum ui_key key, int skips, const char *when) {
  live_button_skips = 0;
  ui_handle_key(key);
  expect_live_button(live_button_skips == skips, when, skips ? "one press jumps" : "no jump");
}

static void jump_to_live(enum ui_key key, const char *when) {
  press_live_button(key, 1, when);
  expect_live_button(words_shown("Live"), when, "the banner says Live at once");
  tell_live_button_view();
  expect_at_live(when);
  expect_live_button(words_shown("Live"), when, "the banner says Live");
  press_live_button(key, 0, "at live already");
  expect_at_live("at live already");
  run_for(6000);
}

static void watch_live_button_channel(int number) {
  live_button_view = (struct player_view){.wanted_speed = 1,
    .timeshift = {.ready = 1, .speed = 1, .buffered_seconds = FOUR_HOURS}};
  expect(ui_watch_channel(number), LIVE_BUTTON_LEAD "a channel plays");
  ui_player_update(UI_PLAYER_PLAYING, "");
  tell_live_button_view();
}

static void check_live_button_after_pause(enum ui_key key) {
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  jump_to_live(key, "paused a moment ago");
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  tell_live_button_view();
  jump_to_live(key, "paused at live");
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  fall_behind_live(FOUR_HOURS);
  run_for(60000);
  jump_to_live(key, "paused for four hours");
}

static void check_live_button_behind(enum ui_key key) {
  fall_behind_live(HALF_AN_HOUR);
  jump_to_live(key, "half an hour behind");
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  tell_live_button_view();
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  tell_live_button_view();
  ui_handle_key(UI_KEY_LEFT);
  tell_live_button_view();
  expect(seconds_behind_live() > HALF_AN_HOUR, LIVE_BUTTON_LEAD "Left goes further back");
  jump_to_live(key, "after Pause, Play and Left");
}

static void check_live_button_at_speed(enum ui_key key) {
  ui_handle_key(UI_KEY_REWIND);
  jump_to_live(key, "Rewind pressed a moment ago");
  ui_handle_key(UI_KEY_REWIND);
  fall_behind_live(HALF_AN_HOUR);
  jump_to_live(key, "while it rewinds");
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_FAST_FORWARD);
  tell_live_button_view();
  jump_to_live(key, "while it fast forwards");
}

static void check_two_live_buttons(void) {
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_NETFLIX);
  ui_handle_key(UI_KEY_APPS);
  tell_live_button_view();
  expect_at_live("two buttons one after the other");
  press_live_button(UI_KEY_APPS, 0, "the second button at live");
  expect_at_live("the second button at live");
}

static void check_live_button_over_menu(enum ui_key key, enum ui_key opens, const char *when) {
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(opens);
  expect_live_button(ui_live_behind_menu(), when, "it opens over live TV");
  press_live_button(key, 0, when);
  expect_live_button(ui_watching() && seconds_behind_live() == HALF_AN_HOUR, when,
    "the first press shows the picture at its place");
  jump_to_live(key, "the second press");
}

static void check_live_button_over_sheets(enum ui_key key) {
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_RED);
  expect(ui_sleep_sheet_open(), LIVE_BUTTON_LEAD "the sleep timer opens");
  press_live_button(key, 0, "the sleep timer");
  expect(!ui_sleep_sheet_open(), LIVE_BUTTON_LEAD "the first press closes the sleep timer");
  jump_to_live(key, "after the sleep timer");
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_BLUE);
  expect(ui_help_showing(), LIVE_BUTTON_LEAD "Help opens");
  jump_to_live(key, "Help");
  expect(!ui_help_showing(), LIVE_BUTTON_LEAD "the press closes Help");
}

static void check_live_button_with_pip(enum ui_key key) {
  for (int window = 0; window < 2; window++) {
    const char *when = window ? "the sound on the small picture" : "the sound on the big picture";
    ui_handle_key(UI_KEY_MENU);
    ui_handle_key(UI_KEY_RIGHT);
    ui_handle_key(UI_KEY_DOWN);
    ui_handle_key(UI_KEY_GREEN);
    if (window) ui_handle_key(UI_KEY_OK);
    expect_live_button(ui_pip_open(), when, "both pictures show");
    press_live_button(key, 0, when);
    expect_live_button(ui_pip_open() && ui_watching(), when, "both pictures stay");
    ui_handle_key(UI_KEY_EXIT);
    expect_live_button(!ui_pip_open(), when, "Exit closes the small picture");
    watch_live_button_channel(2);
  }
}

static void check_live_button_elsewhere(enum ui_key key) {
  ui_watch_recording(0, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  press_live_button(key, 0, "a paused recording");
  expect(!ui_watching() && text_shown(lv_screen_active(), "ABC TV"),
    LIVE_BUTTON_LEAD "a recording gives way to the channel list");
  load_stream_samples(0);
  static const int never_behind[] = {201, 800};
  for (int i = 0; i < 2; i++) {
    const char *when = i ? "an own stream" : "radio";
    watch_live_button_channel(never_behind[i]);
    press_live_button(key, 0, when);
    expect_live_button(ui_watching(), when, "it plays on");
  }
  load_samples();
}

static void check_place_keeps_the_picture(void) {
  fall_behind_live(HALF_AN_HOUR);
  live_button_skips = 0;
  ui_open_place(UI_PLACE_LIVE_TV);
  expect(!live_button_skips && seconds_behind_live() == HALF_AN_HOUR,
    LIVE_BUTTON_LEAD "a spoken request for the channel list keeps the place");
  jump_to_live(UI_KEY_NETFLIX, "after a spoken request");
}

static int nothing_captures(void) {
  return 0;
}

static void hear_live_button(void) {
  struct remote_signal signal;
  while (remote_pop_button(&signal, nothing_captures)) {
    const struct key_press press = key_presses_hear(&live_button_presses, &signal);
    if (!press.starts) continue;
    if (ui_kids_in_use()) ui_kids_take_key(press.key, monotonic_ms(), signal.repeated);
    else ui_handle_key(press.key);
  }
}

static void press_real_button(int held_ms) {
  for (int at = 0; at <= held_ms; at += LIVE_BUTTON_FRAME_MS) {
    remote_push_input(NETFLIX_REMOTE_CODE, NETFLIX_REMOTE_RAW, at > 0);
    hear_live_button();
    run_for(LIVE_BUTTON_FRAME_MS);
  }
}

static void check_real_live_button(void) {
  remote_buttons_load("/dev/null");
  for (int turn = 0; turn < 2; turn++) {
    const enum ui_key opens = turn ? UI_KEY_GUIDE : UI_KEY_MENU;
    fall_behind_live(HALF_AN_HOUR);
    ui_handle_key(opens);
    live_button_skips = 0;
    press_real_button(2000);
    expect(!live_button_skips && ui_watching() && seconds_behind_live() == HALF_AN_HOUR,
      LIVE_BUTTON_LEAD "a button held for 2 s over the menu is one step");
    press_real_button(LIVE_BUTTON_FRAME_MS);
    tell_live_button_view();
    expect_at_live("a press after the held one");
    run_for(6000);
    fall_behind_live(HALF_AN_HOUR);
    ui_handle_key(opens);
    live_button_skips = 0;
    press_real_button(LIVE_BUTTON_FRAME_MS);
    run_for(100);
    press_real_button(LIVE_BUTTON_FRAME_MS);
    expect(live_button_skips == 1, LIVE_BUTTON_LEAD "two presses in 0.4 s are two steps");
    tell_live_button_view();
    expect_at_live("two quick presses");
    run_for(6000);
  }
}

static void check_live_button_in_kids(void) {
  start_kids_checks();
  kids_host_open();
  live_button_skips = 0;
  press_real_button(2000);
  press_real_button(LIVE_BUTTON_FRAME_MS);
  expect(ui_kids_in_use() && !live_button_skips && !ui_live_behind_menu(),
    LIVE_BUTTON_LEAD "the kids menu keeps the button");
  end_kids_checks();
}

static void check_late_reports(void) {
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  tell_live_button_view();
  struct player_view late = live_button_view;
  late.timeshift.behind_seconds++;
  ui_handle_key(UI_KEY_NETFLIX);
  player_on_screen_tell_live_pause(&late);
  ui_player_update(UI_PLAYER_PAUSED, "");
  expect(words_shown("Live") && !text_starts_shown(lv_screen_active(), "Paused"),
    LIVE_BUTTON_LEAD "a late report of the pause does not replace Live");
  tell_live_button_view();
  expect_at_live("after a late report of the pause");
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_REWIND);
  tell_live_button_view();
  late = live_button_view;
  late.timeshift.behind_seconds++;
  ui_handle_key(UI_KEY_NETFLIX);
  player_on_screen_tell_live_pause(&late);
  expect(words_shown("Live"), LIVE_BUTTON_LEAD "a late report of the rewind does not either");
  ui_handle_key(UI_KEY_REWIND);
  expect(live_button_view.wanted_speed == -2, LIVE_BUTTON_LEAD "Rewind starts again at 2");
  tell_live_button_view();
  jump_to_live(UI_KEY_NETFLIX, "after Rewind again");
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  tell_live_button_view();
  late = live_button_view;
  ui_handle_key(UI_KEY_NETFLIX);
  run_for(3500);
  late.timeshift.behind_seconds += 4;
  player_on_screen_tell_live_pause(&late);
  expect(text_starts_shown(lv_screen_active(), "Paused"),
    LIVE_BUTTON_LEAD "a player that stays behind is told after 3 s");
  tell_live_button_view();
}

static void check_live_button_closes_the_rest(void) {
  ui_player_set_audio_choices(&(struct ui_audio_choices){.count = 2, .stream_known = 1,
    .labels = {"English", "Audio description"}});
  fall_behind_live(HALF_AN_HOUR);
  ui_handle_key(UI_KEY_YELLOW);
  expect(ui_subtitles_sheet_open(), LIVE_BUTTON_LEAD "the subtitles sheet opens");
  jump_to_live(UI_KEY_NETFLIX, "the subtitles sheet");
  expect(!ui_subtitles_sheet_open(), LIVE_BUTTON_LEAD "the press closes the subtitles sheet");
  ui_player_set_audio_choices(&(struct ui_audio_choices){0});
  fall_behind_live(HALF_AN_HOUR);
  played_index = -1;
  ui_handle_key(UI_KEY_DIGIT_7);
  jump_to_live(UI_KEY_NETFLIX, "a half-typed number");
  run_for(3000);
  expect(played_index == -1 && ui_watched_channel_number() == 2,
    LIVE_BUTTON_LEAD "the half-typed number changes no channel");
}

static void check_spoken_live(void) {
  static const char *const jumps[] = {"live", "go to live", "jump to live"};
  static const char *const stays[] = {"live TV", "channel list", "all channels"};
  for (int i = 0; i < 3; i++) {
    fall_behind_live(HALF_AN_HOUR);
    live_button_skips = 0;
    kids_hear(VOICE_EVENT_TEXT, stays[i]);
    expect(!live_button_skips, LIVE_BUTTON_LEAD "words for the list keep the place");
    if (!ui_watching()) ui_open_place(UI_PLACE_LIVE_TV);
    for (int over_menu = 0; over_menu < 2; over_menu++) {
      fall_behind_live(HALF_AN_HOUR);
      if (over_menu) ui_handle_key(UI_KEY_MENU);
      live_button_skips = 0;
      kids_hear(VOICE_EVENT_TEXT, jumps[i]);
      expect_live_button(live_button_skips == 1, jumps[i], "the words jump");
      tell_live_button_view();
      expect_at_live(jumps[i]);
      kids_hear(VOICE_EVENT_TEXT, jumps[i]);
      expect_at_live("the words again");
    }
  }
}

static int labels_shown(lv_obj_t *object) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return 0;
  int shown = lv_obj_check_type(object, &lv_label_class);
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) shown += labels_shown(lv_obj_get_child(object, i));
  return shown;
}

static void check_locked_live_button(void) {
  static const struct ui_channel blocked[] = {
    {.number = 2, .name = "ABC TV", .now = "Now: ABC News at Seven", .blocked = 1},
  };
  ui_stop_live();
  ui_set_channels(blocked, 1);
  lock_box(1);
  ui_set_parental(&(struct ui_parental){.blocked_count = 1});
  watch_live_button_channel(2);
  run_for(6000);
  const int before = labels_shown(lv_screen_active());
  expect(ui_lock_screen_showing(), LIVE_BUTTON_LEAD "the lock screen shows");
  press_live_button(UI_KEY_NETFLIX, 0, "a locked channel");
  expect(ui_watching() && labels_shown(lv_screen_active()) == before,
    LIVE_BUTTON_LEAD "no banner over the lock screen");
  ui_stop_live();
  ui_set_parental(&(struct ui_parental){0});
  lock_box(0);
  load_samples();
}

static void check_live_button(void) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  ui_set_player_handlers(ignore_play, ignore_stop, pretend_live_pause);
  ui_set_speed_handler(pretend_live_speed);
  ui_set_skip_handler(pretend_live_skip);
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_LIVE_TV, "");
  set_button(UI_BUTTON_APPS, UI_BUTTON_LIVE_TV, "");
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  for (int turn = 0; turn < 2 * LIVE_BUTTON_KEYS; turn++) {
    const enum ui_key key = live_button_keys[turn % LIVE_BUTTON_KEYS];
    watch_live_button_channel(2);
    press_live_button(key, 0, "at live from the start");
    check_live_button_after_pause(key);
    check_live_button_behind(key);
    check_live_button_at_speed(key);
    check_two_live_buttons();
    check_live_button_over_menu(key, UI_KEY_MENU, "the menu");
    check_live_button_over_menu(key, UI_KEY_GUIDE, "the Guide");
    check_live_button_over_sheets(key);
    check_place_keeps_the_picture();
    check_live_button_with_pip(key);
    check_live_button_elsewhere(key);
  }
  offer_subtitles_everywhere();
  watch_live_button_channel(2);
  check_real_live_button();
  check_late_reports();
  check_live_button_closes_the_rest();
  check_spoken_live();
  check_locked_live_button();
  check_live_button_in_kids();
  ui_stop_live();
  ui_set_pip_handlers(&(struct ui_pip_handlers){0});
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_set_speed_handler(ignore_speed);
  ui_set_skip_handler(note_skip);
  ui_player_set_timeshift(&(struct ui_timeshift){0});
  set_button(UI_BUTTON_NETFLIX, UI_BUTTON_GUIDE, "");
  set_button(UI_BUTTON_APPS, UI_BUTTON_RECORDINGS, "");
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

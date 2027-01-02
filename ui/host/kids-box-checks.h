#include "bluetooth.h"
#include "settings.h"
#include "sleep_timer.h"
#include "tv_cec.h"
#include "updates.h"
#include "voice.h"
#include "voice_actions.h"
#include "voice_kit.h"
#include "volume.h"
#include "voice-rank-by-hand.h"

#define KIDS_OWN_GAME "/tmp/sda1/freetvbox/games/files/thwaite.nes"
#define TEN_MINUTES_LEFT (SEVEN_PM + 60 * 20)
#define LAST_SECONDS_LEFT (SEVEN_PM + 60 * 29 + 18)
#define KIDS_BEDTIME (SEVEN_PM + 60 * 30)

enum kids_play_place { KIDS_PLAYS_RECORDING, KIDS_PLAYS_GAME, KIDS_PLAYS_OWN_GAME };

static struct voice_event heard_event;
static int heard_waits;
static int kids_pip_shown;
static enum tv_volume_answer box_volume_answer = TV_VOLUME_NOT_REFUSED;
static unsigned box_volume_presses;
static enum volume_order box_volume_order;
static unsigned box_volume_kept_at;

static int box_voice_search = 1;
static int box_subtitles;
static int box_muted;
static int box_level = 70;

static struct ui_bluetooth box_bluetooth = {.connected = 1};

unsigned bluetooth_copy(struct ui_bluetooth *out) {
  *out = box_bluetooth;
  return 0;
}

void bluetooth_set_message_handler(bluetooth_message_fn handler) {
  (void)handler;
}

int settings_voice_search(void) {
  return box_voice_search;
}

int settings_subtitles(void) {
  return box_subtitles;
}

int sleep_timer_choice(int minutes) {
  return minutes;
}

void volume_read(int *level, int *muted, int *silenced) {
  *level = box_level;
  *muted = box_muted;
  *silenced = 0;
}

unsigned tv_cec_change_volume(enum volume_order order) {
  box_volume_order = order;
  return ++box_volume_presses;
}

void tv_cec_keep_volume_from_box(void) {
  box_volume_kept_at = box_volume_presses;
}

enum tv_volume_answer tv_cec_volume_answer(unsigned press) {
  (void)press;
  return box_volume_answer;
}

int updates_clock_synced(void) {
  return 1;
}

int voice_kit_percent(void) {
  return 100;
}

void voice_kit_request(void) {
}

enum kit_state voice_kit_state(void) {
  return KIT_READY;
}

int voice_note_message(const char *message) {
  (void)message;
  return 0;
}

void voice_start(void) {
}

void voice_stop_when_off(void) {
}

int voice_take_event(struct voice_event *event) {
  if (!heard_waits) return 0;
  heard_waits = 0;
  *event = heard_event;
  return 1;
}

static int kids_voice_shows(void) {
  return ui_voice_busy() || ui_voice_showing_results();
}

static void kids_turn(void) {
  struct ui_channel channels[KIDS_CHANNELS];
  memcpy(channels, kids_channels, sizeof channels);
  const struct voice_sources sources = {.channels = channels, .channel_count = KIDS_CHANNELS,
    .recordings = kids_recordings, .recording_count = kids_recording_total};
  voice_actions_apply(&sources, ui_kids_controls(kids_state.phase));
}

static void kids_hear_one(enum voice_event_kind kind, const char *words) {
  heard_event = (struct voice_event){.kind = kind};
  snprintf(heard_event.text, sizeof heard_event.text, "%s", words);
  heard_waits = 1;
  kids_turn();
}

static void kids_hear(enum voice_event_kind kind, const char *words) {
  voice_actions_lists_changed();
  if (kind != VOICE_EVENT_LISTENING) kids_hear_one(VOICE_EVENT_LISTENING, "");
  if (kind == VOICE_EVENT_TEXT) kids_hear_one(VOICE_EVENT_WORKING, "");
  kids_hear_one(kind, words);
  run_for(100);
}

static void check_kids_voice(void) {
  static const char *const words[] = {"open the guide", "open settings", "channel 2", "play golf",
    "golf", "Gogglebox Australia", "go back", "stop", "record this"};
  for (int place = 0; place < 8; place++) {
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
      to_kids_place(place);
      const enum ui_kids_where where = ui_kids_where();
      kids_hear(VOICE_EVENT_LISTENING, "");
      expect_held("the mic", UI_KEY_MIC);
      expect(!kids_voice_shows(), "kids: the mic shows nothing");
      kids_hear(VOICE_EVENT_TEXT, words[i]);
      expect_held(words[i], UI_KEY_MIC);
      expect(ui_kids_where() == where && !kids_voice_shows(), "kids: words change nothing");
    }
  }
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  kids_hear(VOICE_EVENT_TEXT, "channel 2");
  expect(ui_watched_channel_number() == 2, "kids: the same words work in the full menu");
  ui_stop_live();
  kids_hear(VOICE_EVENT_LISTENING, "");
  expect(kids_voice_shows(), "kids: the mic works in the full menu");
  kids_host_open();
  expect(!kids_voice_shows(), "kids: the kids menu closes a voice search");
  kids_hear(VOICE_EVENT_TEXT, "channel 2");
  expect_held("words that were on their way", UI_KEY_MIC);
}

static void to_full_menu(int watching) {
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  ui_show_home();
  ui_settings_lock_again();
  if (watching) ui_watch_channel(2);
  if (watching) ui_player_update(UI_PLAYER_PLAYING, "");
}

static void type_search(const char *words) {
  ui_open_search();
  ui_keyboard_set_text(words);
  voice_actions_apply(&(struct voice_sources){0}, 0);
}

static void check_kids_words_open(lv_display_t *display, const char *directory) {
  static const char *const words[] = {"kids", "kids menu", "open kids"};
  voice_actions_start(&(struct voice_action_handlers){0}, NULL);
  for (int i = 0; i < 6; i++) {
    to_full_menu(i % 2);
    kids_hear(VOICE_EVENT_TEXT, words[i / 2]);
    expect(ui_voice_list_showing() && !ui_kids_over_menu(),
      "kids: the spoken word lists the Kids screen first");
    press(UI_KEY_OK, 1);
    kids_turn();
    expect(ui_kids_over_menu() && !ui_watching() && !ui_pin_showing(),
      "kids: the spoken word opens the Kids screen");
    to_full_menu(0);
    type_search(words[i / 2]);
    if (!i) capture(display, directory, "kids-q1-typed");
    press(UI_KEY_GREEN, 1);
    press(UI_KEY_OK, 1);
    expect(ui_kids_over_menu() && !ui_pin_showing(),
      "kids: the first result of the typed word opens the Kids screen");
  }
  to_full_menu(0);
  type_search("kids");
  press(UI_KEY_GREEN, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing() && !ui_kids_in_use(), "kids: the settings of Kids come next, with the PIN");
  ui_pin_cancel();
  to_full_menu(0);
  kids_hear(VOICE_EVENT_TEXT, "kids settings");
  press(UI_KEY_OK, 1);
  kids_turn();
  expect(ui_pin_showing() && !ui_kids_in_use(), "kids: kids settings asks for the PIN");
  ui_pin_cancel();
  ui_set_kids_row(0);
  type_search("kids");
  capture(display, directory, "kids-q2-typed-not-in-the-menu");
  press(UI_KEY_GREEN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing() && !ui_kids_in_use(),
    "kids: with Kids not in the menu the typed word finds only its settings");
  ui_pin_cancel();
  kids_hear(VOICE_EVENT_TEXT, "open kids");
  press(UI_KEY_OK, 1);
  kids_turn();
  expect(ui_pin_showing() && !ui_kids_in_use(),
    "kids: with Kids not in the menu the spoken word opens its settings, with the PIN");
  ui_pin_cancel();
  ui_set_kids_row(1);
  kids_host_open();
  kids_hear(VOICE_EVENT_TEXT, "kids settings");
  expect_held("kids settings in the kids menu", UI_KEY_MIC);
}

static void kids_pip_show(int index, int corner) {
  (void)index;
  (void)corner;
  kids_pip_shown++;
}

static void ignore_pip(void) {
}

static void ignore_pip_number(int number) {
  (void)number;
}

static void check_kids_picture_in_picture(void) {
  const struct ui_pip_handlers pip = {kids_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  for (int window_focused = 0; window_focused < 2; window_focused++) {
    kids_clock(SEVEN_PM, 1);
    kids_host_leave();
    ui_watch_channel(2);
    ui_player_update(UI_PLAYER_PLAYING, "");
    ui_handle_key(UI_KEY_BACK);
    ui_handle_key(UI_KEY_DOWN);
    ui_handle_key(UI_KEY_GREEN);
    expect(ui_pip_open() && kids_pip_shown == window_focused + 1,
      "kids: green opens picture in picture in the full menu");
    if (window_focused) ui_handle_key(UI_KEY_RIGHT);
    kids_host_open();
    run_for(100);
    expect(!ui_pip_open() && !ui_watching(), "kids: the kids menu closes picture in picture");
    expect_held("picture in picture", UI_KEY_NONE);
  }
  kids_pip_shown = 0;
  for (int place = 0; place < 8; place++) {
    to_kids_place(place);
    kids_press(UI_KEY_GREEN, 2);
    run_for(60);
    expect_held("green", UI_KEY_GREEN);
  }
  expect(!kids_pip_shown, "kids: green opens no small window in the kids menu");
  ui_set_pip_handlers(&(struct ui_pip_handlers){0});
}

static int kids_place_plays(enum kids_play_place place) {
  if (place == KIDS_PLAYS_RECORDING) return ui_watching_recording();
  if (place == KIDS_PLAYS_OWN_GAME) return ui_game_file_showing();
  return ui_game_playing();
}

static void open_kids_play_place(enum kids_play_place place) {
  to_kids_place(place == KIDS_PLAYS_RECORDING ? 2 : 3);
  if (place != KIDS_PLAYS_OWN_GAME) return;
  ui_game_quit();
  ui_games_play_path(KIDS_OWN_GAME);
  run_for(300);
}

static void check_kids_bedtime_over(lv_display_t *display, const char *directory,
  enum kids_play_place place, const char *name) {
  char what[96];
  char file[64];
  struct ui_board_place card;
  int corner = 0;
  kids_clock(SEVEN_PM, 1);
  open_kids_play_place(place);
  snprintf(what, sizeof what, "kids: %s plays at 7pm", name);
  expect(kids_place_plays(place) && !ui_kids_warning_showing(), what);
  expect(!ui_kids_warning_place(&card, &corner), what);
  kids_clock(TEN_MINUTES_LEFT, 1);
  run_for(300);
  snprintf(what, sizeof what, "kids: %s plays on under the 10 minute message", name);
  expect(kids_place_plays(place) &&
    text_shown(lv_layer_top(), "10 minutes until bedtime"), what);
  snprintf(file, sizeof file, "kids-c5-ten-minutes-%s", name);
  capture_now(display, directory, file);
  const int screen_right = lv_display_get_horizontal_resolution(display);
  expect(ui_kids_warning_place(&card, &corner) && card.x > screen_right / 2 && card.y > 0 &&
    card.width > 0 && card.height > 0 && corner > 0 && card.x + card.width < screen_right,
    "kids: the message has a place on the screen");
  for (int i = 0; i < 11; i++) {
    kids_clock(kids_moment.clock + 1, 1);
    run_for(1000);
  }
  expect(!ui_kids_warning_showing() && kids_place_plays(place),
    "kids: the 10 minute message goes after 10 seconds");
  kids_clock(LAST_SECONDS_LEFT, 1);
  run_for(300);
  snprintf(what, sizeof what, "kids: %s plays on under the count", name);
  expect(kids_place_plays(place) && ui_kids_warning_showing(), what);
  snprintf(file, sizeof file, "kids-c6-one-minute-%s", name);
  capture_now(display, directory, file);
  kids_clock(KIDS_BEDTIME, 1);
  run_for(100);
  snprintf(what, sizeof what, "kids: %s stops at bedtime", name);
  expect(!ui_watching() && !ui_game_playing() && kids_state.phase == UI_KIDS_BEDTIME &&
    !ui_kids_warning_showing(), what);
  expect_held(name, UI_KEY_NONE);
}

static void check_kids_tv_over_game(void) {
  for (int turn = 0; turn < 2; turn++) {
    kids_clock(SEVEN_PM, 1);
    open_kids_play_place(KIDS_PLAYS_OWN_GAME);
    ui_watch_channel(22);
    expect(ui_game_playing() && !ui_game_file_showing(), "kids: the game waits for the channel");
    ui_player_update(UI_PLAYER_FAILED, "All tuners are busy");
    expect(ui_game_playing() && !ui_watching() && ui_kids_in_use(),
      "kids: a channel that can't start keeps the game");
    ui_watch_channel(22);
    ui_player_update(UI_PLAYER_PLAYING, "");
    expect(!ui_game_playing() && ui_watching() && ui_kids_in_use(),
      "kids: a chosen channel from the phone closes the game and stays in Kids");
    ui_kids_stop();
  }
}

static void check_kids_bedtimes(lv_display_t *display, const char *directory) {
  static const struct ui_game_file files[1] = {
    {.name = "Thwaite", .path = KIDS_OWN_GAME, .system = UI_GAME_NES},
  };
  const struct ui_games_handlers handlers = {ignore_game_file, ignore_game_pause,
    ignore_game_action, ignore_game_action, ignore_game_key, ignore_game_best, ignore_game_sound,
    note_deleted_game, note_cleared_game, note_music, note_music_pause, NULL, NULL, NULL,
    NULL, NULL};
  struct ui_kids_rules chosen;
  kids_menu_copy(&chosen);
  ui_set_games_handlers(&handlers);
  ui_set_game_files(files, 1);
  ui_kids_choose_game(&chosen, KIDS_OWN_GAME, 1);
  kids_host_save(&chosen);
  check_kids_bedtime_over(display, directory, KIDS_PLAYS_RECORDING, "recording");
  check_kids_bedtime_over(display, directory, KIDS_PLAYS_GAME, "game");
  check_kids_bedtime_over(display, directory, KIDS_PLAYS_OWN_GAME, "own-game");
  check_kids_tv_over_game();
  ui_kids_choose_game(&chosen, KIDS_OWN_GAME, 0);
  kids_clock(SEVEN_PM, 1);
  kids_host_save(&chosen);
  ui_set_game_files(NULL, 0);
}

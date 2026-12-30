#include "own_stream_reasons.h"

#define STREAM_UUID(number) "stream-00000000000000" #number

static struct ui_channel stream_channels[RADIO_SAMPLES + 5];

static void load_stream_samples(int swapped) {
  static const struct ui_channel streams[] = {
    {.number = 800, .name = "Harbour Community TV", .uuid = STREAM_UUID(80)},
    {.number = 801, .name = "City Council Live", .uuid = STREAM_UUID(81)},
    {.number = 900, .name = "Harbour FM", .uuid = STREAM_UUID(90), .radio = 1},
    {.number = 901, .name = "Night Jazz Radio", .uuid = STREAM_UUID(91), .radio = 1},
    {.number = 902, .name = "Valley Community Radio", .uuid = STREAM_UUID(92), .radio = 1},
  };
  memcpy(stream_channels, radio_samples, sizeof radio_samples);
  for (int i = 0; i < 5; i++) {
    const int from = swapped && i >= 2 ? 6 - i : i;
    stream_channels[RADIO_SAMPLES + i] = streams[from];
    stream_channels[RADIO_SAMPLES + i].number = streams[i].number;
  }
  ui_set_channels(stream_channels, RADIO_SAMPLES + 5);
  load_radio_guide();
}

static void show_stream(const char *id, enum ui_stream_state state, const char *title) {
  struct ui_stream_now now = {.state = state};
  snprintf(now.id, sizeof now.id, "%s", id);
  snprintf(now.title, sizeof now.title, "%s", title);
  ui_player_set_stream(&now);
}

static void show_refused_stream(const char *id, const char *reason) {
  struct ui_stream_now now = {.state = UI_STREAM_SILENT};
  snprintf(now.id, sizeof now.id, "%s", id);
  snprintf(now.reason, sizeof now.reason, "%s", reason);
  ui_player_set_stream(&now);
}

static void focus_first_rows(void) {
  tune_number(25);
  ui_stop_live();
  tune_number(2);
  ui_stop_live();
  ui_show_home();
}

static void capture_stream_lists(lv_display_t *display, const char *directory) {
  focus_first_rows();
  ui_handle_key(UI_KEY_MENU);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_DOWN, 6);
  capture_after(display, directory, "streams-13-live-tv", 600);
  expect(text_shown(lv_screen_active(), "Harbour Community TV"), "streams: Live TV lists them");
  expect(!text_shown(lv_screen_active(), "Harbour FM"), "streams: Live TV lists no station");
  press(UI_KEY_LEFT, 1);
  press(UI_KEY_DOWN, RAIL_STEPS_TO_RADIO);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_DOWN, 10);
  capture_after(display, directory, "streams-12-radio", 600);
  press(UI_KEY_BACK, 1);
}

static void expect_no_tempo(const char *what);

static void capture_stream_station(lv_display_t *display, const char *directory) {
  tune_number(900);
  capture_after(display, directory, "streams-14a-connecting", 1000);
  show_stream(STREAM_UUID(90), UI_STREAM_PLAYING, "The Salt Flats, Headland");
  capture_after(display, directory, "streams-14b-banner", 200);
  expect(text_shown(lv_screen_active(), "The Salt Flats, Headland") ||
    text_shown(lv_screen_active(), "Now: The Salt Flats, Headland"), "streams: the banner title");
  run_for(6000);
  capture(display, directory, "streams-14-station-plays");
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  expect(text_shown(lv_screen_active(), "Radio can't be paused"), "streams: no pause on a station");
  run_for(6000);
  ui_handle_key(UI_KEY_RECORD);
  capture_after(display, directory, "streams-17b-record-station", 400);
  expect(words_shown("Internet streams can't be recorded"),
    "streams: Record is refused on a station");
  run_for(6000);
  load_stream_samples(1);
  run_for(6000);
  expect(text_shown(lv_screen_active(), "The Salt Flats, Headland"),
    "streams: a new list keeps the song title");
  expect(ui_watched_channel_number() == 902, "streams: a new order keeps the station that plays");
  ui_handle_key(UI_KEY_BACK);
  capture_after(display, directory, "streams-12b-now-title", 600);
  expect(text_shown(lv_screen_active(), "Now: The Salt Flats, Headland"),
    "streams: the list shows the song of the station that plays");
  load_stream_samples(0);
  tune_number(902);
  show_stream(STREAM_UUID(92), UI_STREAM_SILENT, "");
  run_for(6000);
  capture(display, directory, "streams-15-station-offline");
  expect(text_shown(lv_screen_active(), "This station isn't playing right now"),
    "streams: a station that is off air says so");
  show_refused_stream(STREAM_UUID(92), own_stream_reason_of("refused_by_site")->text);
  run_for(1000);
  capture(display, directory, "streams-15a-station-reason");
  char whole_reason[UI_LONG_TEXT * 2];
  snprintf(whole_reason, sizeof whole_reason, "%s. " UI_STREAM_CHECK_TEXT,
    own_stream_reason_of("refused_by_site")->text);
  expect(text_shown(lv_screen_active(), whole_reason), "streams: and gives the whole reason");
  show_stream(STREAM_UUID(92), UI_STREAM_PLAYING, "");
  run_for(1000);
  expect(!text_shown(lv_screen_active(), "This station isn't playing right now"),
    "streams: the message goes when it plays");
  expect_no_tempo("speed: an internet stream has no speed");
}

static void capture_stream_channel(lv_display_t *display, const char *directory) {
  tune_number(800);
  show_stream(STREAM_UUID(80), UI_STREAM_PLAYING, "");
  run_for(500);
  ui_handle_key(UI_KEY_RECORD);
  capture_after(display, directory, "streams-17-record", 400);
  expect(text_shown(lv_screen_active(), "Internet stream"), "streams: the banner names the kind");
  run_for(6000);
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  expect(text_shown(lv_screen_active(), "Internet streams can't be paused"),
    "streams: no pause on a TV stream");
  run_for(6000);
  ui_handle_key(UI_KEY_BLUE);
  capture(display, directory, "streams-30-help");
  expect(text_shown(lv_screen_active(), "Watching an internet stream"),
    "streams: help names the keys that work on a stream");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  show_stream(STREAM_UUID(80), UI_STREAM_SILENT, "");
  capture_after(display, directory, "streams-16-channel-offline", 400);
  expect(ui_stream_silent_showing(), "streams: a TV channel that is off air says so");
  const char *longest = own_stream_reason_of("refused_by_site")->text;
  show_refused_stream(STREAM_UUID(80), longest);
  capture_after(display, directory, "streams-16a-channel-reason", 400);
  char shown_reason[UI_LONG_TEXT * 2];
  snprintf(shown_reason, sizeof shown_reason, "%s. " UI_STREAM_CHECK_TEXT, longest);
  expect(text_shown(lv_screen_active(), shown_reason), "streams: and gives the whole reason");
  ui_handle_key(UI_KEY_BACK);
  capture_after(display, directory, "streams-16b-menu-over-offline", 600);
  ui_handle_key(UI_KEY_EXIT);
  run_for(400);
  tune_number(2);
  expect(!ui_stream_silent_showing(), "streams: another channel hides the message");
  show_stream("", UI_STREAM_NONE, "");
  tune_number(801);
  load_radio_samples();
  expect(ui_watched_channel_number() != 801, "streams: a stream that is gone is not watched");
  ui_stop_live();
  load_stream_samples(0);
}

static void capture_stream_settings(lv_display_t *display, const char *directory) {
  const struct ui_network network = {.address = "192.168.1.51"};
  ui_settings_update_network(&network);
  open_settings_group(SETTINGS_CHANNELS);
  focus_settings_row(ROW_ADD_CHANNELS);
  capture_after(display, directory, "streams-18-channels", 600);
  expect(text_shown(lv_screen_active(), "5 of your own"), "streams: Channels counts them");
  open_settings_row(ROW_ADD_CHANNELS, "Add channels");
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "streams-19-add-channels");
  expect(text_shown(lv_screen_active(), "3 radio, 2 TV"), "streams: Add channels counts each kind");
  press(UI_KEY_OK, 1);
  capture(display, directory, "streams-21-your-streams");
  expect_page_title("Your streams");
  press(UI_KEY_BACK, 1);
  expect_page_title("Add channels");
  load_radio_samples();
  capture(display, directory, "streams-19b-none");
  expect(text_shown(lv_screen_active(), "None"), "streams: none yet");
  press(UI_KEY_OK, 1);
  capture(display, directory, "streams-21b-none");
  press(UI_KEY_BACK, 1);
}

static void check_stream_locks(lv_display_t *display, const char *directory) {
  const struct ui_settings_lock_handlers handlers = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&handlers);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  const struct ui_parental controls = {.pin_set = 1, .limit = UI_LIMIT_MA15};
  ui_set_parental(&controls);
  played_index = -1;
  ui_watch_channel(800);
  expect(ui_lock_screen_showing() && played_index < 0, "streams: a TV stream asks for the PIN");
  capture(display, directory, "streams-40-locked");
  press(UI_KEY_OK, 1);
  capture(display, directory, "streams-41-pin");
  type_pin("1234");
  expect(!ui_lock_screen_showing() && played_index >= 0, "streams: the PIN plays it");
  show_stream(STREAM_UUID(80), UI_STREAM_SILENT, "");
  expect(ui_stream_silent_showing(), "streams: an unlocked stream can be off air");
  load_stream_samples(1);
  expect(!ui_lock_screen_showing(), "streams: a new list keeps the unlock");
  ui_watch_channel(801);
  expect(ui_lock_screen_showing() && !ui_stream_silent_showing(),
    "streams: the unlock opens one stream only");
  played_index = -1;
  ui_watch_channel(900);
  expect(!ui_lock_screen_showing() && played_index >= 0, "streams: radio needs no PIN");
  ui_watch_channel(800);
  expect(ui_lock_screen_showing(), "streams: the lock comes back after another channel");
  const struct ui_parental timed = {.pin_set = 1, .limit = UI_LIMIT_MA15, .unlock_minutes = 60};
  ui_set_parental(&timed);
  press(UI_KEY_OK, 1);
  type_pin("1234");
  ui_watch_channel(900);
  ui_watch_channel(800);
  expect(!ui_lock_screen_showing(), "streams: a set unlock time outlasts a channel change");
  ui_set_parental(&(struct ui_parental){0});
  ui_parental_relock();
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_stop_live();
  show_stream("", UI_STREAM_NONE, "");
  load_stream_samples(0);
}

static void check_deleted_while_locked(void) {
  const struct ui_parental controls = {.pin_set = 1, .limit = UI_LIMIT_MA15};
  ui_set_settings_lock(1);
  ui_set_parental(&controls);
  for (int behind_menu = 0; behind_menu <= 1; behind_menu++) {
    load_stream_samples(0);
    ui_watch_channel(801);
    if (behind_menu) ui_handle_key(UI_KEY_BACK);
    played_index = -1;
    expect(ui_lock_screen_showing() || behind_menu, "streams: the stream is locked");
    load_radio_samples();
    expect(played_index < 0, "streams: a deleted stream behind the lock starts no other channel");
    expect(!ui_lock_screen_showing(), "streams: and its lock screen goes");
    ui_set_channels(stream_channels, RADIO_SAMPLES);
    expect(played_index < 0, "streams: nor does the next list");
    ui_show_home();
  }
  load_stream_samples(0);
  ui_watch_channel(801);
  played_index = -1;
  load_radio_samples();
  ui_set_parental(&(struct ui_parental){0});
  expect(played_index < 0, "streams: a lock that goes with its stream starts nothing");
  ui_show_home();
  ui_parental_relock();
  ui_set_settings_lock(0);
  load_stream_samples(0);
}

static void capture_stream_logos(lv_display_t *display, const char *directory) {
  static uint32_t pixels[UI_SHARP_PIXELS(UI_LOGO_ROW_WIDTH, UI_LOGO_ROW_HEIGHT)];
  for (size_t i = 0; i < sizeof pixels / sizeof pixels[0]; i++) pixels[i] = 0xff3ba4ffU;
  const struct ui_channel_logo aerial = {28, pixels, pixels, pixels};
  const struct ui_channel_logo own = {900, pixels, pixels, pixels};
  ui_set_channel_logos(NULL, 0);
  ui_set_stream_logos(&own, 1);
  expect(!ui_logo_of(900, UI_LOGO_ROW), "streams: no logo while channel logos are off");
  ui_set_channel_logos(&aerial, 1);
  expect(ui_logo_of(900, UI_LOGO_ROW) && !ui_logo_of(901, UI_LOGO_ROW),
    "streams: a logo shows beside the channel logos");
  tune_number(901);
  ui_handle_key(UI_KEY_BACK);
  capture_after(display, directory, "streams-31-logos", 600);
  ui_stop_live();
  ui_set_stream_logos(NULL, 0);
  ui_set_channel_logos(NULL, 0);
}

static int capture_own_streams(lv_display_t *display, const char *directory) {
  ui_stop_live();
  ui_show_home();
  load_stream_samples(0);
  capture_stream_lists(display, directory);
  capture_stream_station(display, directory);
  capture_stream_channel(display, directory);
  capture_stream_logos(display, directory);
  check_stream_locks(display, directory);
  check_deleted_while_locked();
  ui_show_home();
  capture_stream_settings(display, directory);
  ui_show_home();
  load_samples();
  return failures;
}

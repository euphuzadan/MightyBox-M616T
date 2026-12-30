#include "ui_clash_internal.h"
#include "ui_kids_screens.h"

#define PAGE_GAME_FILE "/tmp/sda1/freetvbox/games/files/thwaite.nes"
#define PAGE_LOAD_LIMIT_MS 6000

enum page_game { PAGE_OVER_FILE, PAGE_OVER_BOARD, PAGE_OVER_LVGL, PAGE_GAMES };

struct game_page {
  const char *name;
  void (*open)(void);
  int (*showing)(void);
  void (*close)(void);
};

static int page_file_paused;
static int page_file_quits;
static lv_display_t *page_display;
static const char *page_directory;

static void note_page_file_pause(int paused) {
  page_file_paused = paused;
}

static void note_page_file_quit(void) {
  page_file_quits++;
}

static void open_pairing_page(void) {
  ui_pair_request("482915");
  ui_pair_apply();
}

static void hide_pairing_page(void) {
  ui_pair_request(NULL);
  ui_pair_apply();
}

static void open_computer_code_page(void) {
  ui_pair_request_computer("482915", "192.168.1.20");
  ui_pair_apply();
}

static void open_add_computer_page(void) {
  ui_pair_request_confirm("192.168.1.20");
  ui_pair_apply();
}

static void open_locked_pairing_page(void) {
  ui_set_settings_lock(1);
  open_pairing_page();
}

static void hide_locked_pairing_page(void) {
  hide_pairing_page();
  ui_set_settings_lock(0);
}

static void close_page_by_back(void) {
  run_for(600);
  ui_handle_key(UI_KEY_BACK);
}

static void open_kids_pin_page(void) {
  ui_pin_open(UI_PIN_LEAVE_KIDS, NULL);
}

static void open_kids_sheet_page(void) {
  const struct ui_kids_state state = {.phase = UI_KIDS_NO_CLOCK, .seconds_left = -1};
  ui_kids_sheet_open(&state, 0, UI_KIDS_AT_POWER_ON);
}

static void open_clash_page(void) {
  const struct ui_clash_prompt prompt = sample_clash_prompt();
  ui_show_clash_prompt(&prompt);
}

static void open_tuner_page(void) {
  struct ui_live_record_clash clash = {.channel_number = 10, .tuners = 4, .count = 1};
  snprintf(clash.title, sizeof clash.title, "Gogglebox Australia");
  snprintf(clash.other_titles[0], sizeof clash.other_titles[0], "ABC News at Seven");
  ui_show_live_record_clash(&clash);
}

static void open_resolution_page(void) {
  ui_resolution_confirm_show("1080p", "720p", 15);
}

static void open_rate_page(void) {
  ui_picture_rate_confirm_show(UI_PICTURE_RATE_60, 15);
}

static void open_install_page(void) {
  ui_set_install_hold(1);
}

static void close_install_page(void) {
  ui_set_install_hold(0);
}

static void open_reminder_page(void) {
  raise_sample_notice(UI_NOTICE_REMINDER, "Starting", "Now", "Watch", "Not now");
}

static int notice_page_showing(void) {
  return ui_notice_shown() != UI_NOTICE_NONE;
}

static const struct game_page game_pages[] = {
  {"the pairing page, closed by the phone", open_pairing_page, ui_pair_showing, hide_pairing_page},
  {"the pairing page, closed by Back", open_pairing_page, ui_pair_showing, close_page_by_back},
  {"the code for a computer", open_computer_code_page, ui_pair_showing, hide_pairing_page},
  {"the question for a computer", open_add_computer_page, ui_pair_showing, close_page_by_back},
  {"the PIN before a pairing page", open_locked_pairing_page, ui_pin_showing,
    hide_locked_pairing_page},
  {"the PIN of the kids menu", open_kids_pin_page, ui_pin_showing, ui_pin_cancel},
  {"the Parents sheet", open_kids_sheet_page, ui_kids_sheet_showing, ui_kids_sheet_close},
  {"the clash question", open_clash_page, ui_clash_open, ui_clash_hide},
  {"the question for a free tuner", open_tuner_page, ui_live_record_open, close_page_by_back},
  {"the question for the resolution", open_resolution_page, ui_resolution_confirm_showing,
    ui_resolution_confirm_hide},
  {"the question for the picture rate", open_rate_page, ui_resolution_confirm_showing,
    ui_resolution_confirm_hide},
  {"the cover of the installer", open_install_page, ui_install_hold_showing, close_install_page},
  {"a reminder", open_reminder_page, notice_page_showing, close_page_by_back},
};
#define GAME_PAGE_COUNT ((int)(sizeof game_pages / sizeof game_pages[0]))

static void expect_page(int passed, const struct game_page *page, const char *what) {
  char check[200];
  snprintf(check, sizeof check, "pages over games: %s: %s", page->name, what);
  expect(passed, check);
}

static int game_frames_cover_pages(void) {
  return ui_game_file_showing() || ui_game_scene() != NULL;
}

static void tick_status(void) {
  struct ui_status status = sample_status();
  status.recordings_in_progress = 0;
  ui_update(&status);
}

static int stays_paused_for(int advance_ms) {
  tick_status();
  for (int spent = 0; spent < advance_ms; spent += SPRITE_REFRESH_MS) {
    step_sprite_board();
    run_for(SPRITE_REFRESH_MS);
    if (game_frames_cover_pages()) return 0;
  }
  return 1;
}

static void use_page_games(int with_board) {
  static const struct ui_game_file files[1] = {
    {.name = "Thwaite", .path = PAGE_GAME_FILE, .system = UI_GAME_NES},
  };
  const struct ui_games_handlers handlers = {ignore_game_file, note_page_file_pause,
    ignore_game_action, note_page_file_quit, ignore_game_key, ignore_game_best, ignore_game_sound,
    note_deleted_game, note_cleared_game, ignore_game_sound, ignore_game_pause, NULL, NULL, NULL,
    NULL, NULL};
  if (with_board) use_sprite_boards();
  else ui_set_board_handlers(&(struct ui_board_handlers){0});
  ui_set_games_handlers(&handlers);
  ui_set_game_files(files, 1);
}

static void start_page_game(enum page_game game) {
  page_file_paused = 0;
  use_page_games(game == PAGE_OVER_BOARD);
  if (game == PAGE_OVER_FILE) ui_games_play_path(PAGE_GAME_FILE);
  else ui_games_play_built_in(SNAKE_SPRITES_GAME);
  run_for(200);
  expect(game_frames_cover_pages(), "pages over games: the game plays");
}

static void check_page_over_game(const struct game_page *page, enum page_game game) {
  start_page_game(game);
  for (int turn = 0; turn < 2; turn++) {
    page->open();
    expect_page(page->showing() && !game_frames_cover_pages(), page, "shows over the game");
    expect_page(stays_paused_for(400) && page->showing(), page, "stays over a game that is paused");
    expect_page(game != PAGE_OVER_FILE || page_file_paused, page, "pauses the emulator");
    expect_page(game != PAGE_OVER_BOARD || sprite_board.paused, page, "pauses the board");
    page->close();
    expect_page(!page->showing(), page, "closes");
    expect_page(stays_paused_for(200) && ui_game_playing() && words_shown("Resume"), page,
      "leaves the pause menu of the game");
    press(UI_KEY_BACK, 1);
    run_for(100);
    expect_page(game_frames_cover_pages(), page, "Back goes on with the game");
  }
  press(UI_KEY_BACK, 1);
  page->open();
  expect_page(page->showing() && stays_paused_for(200), page, "shows over a game that was paused");
  page->close();
  expect_page(ui_game_playing() && words_shown("Resume"), page, "keeps a pause that was there");
  press(UI_KEY_EXIT, 1);
  expect_page(!ui_game_playing(), page, "Exit quits the game after it");
}

static void capture_page_over_load(const struct game_page *page) {
  if (page == game_pages) {
    capture_sprite_board(page_display, page_directory, "gp-pairing-over-snake");
  }
  if (page->open == open_reminder_page) {
    capture_sprite_board(page_display, page_directory, "gp-reminder-over-snake");
  }
}

static void check_page_during_load(const struct game_page *page, int closes_in_time) {
  use_page_games(1);
  sprite_board.ready_held = 1;
  ui_games_play_built_in(SNAKE_SPRITES_GAME);
  run_for(100);
  expect_page(ui_game_load_showing(), page, "opens while the game loads");
  page->open();
  if (closes_in_time) page->close();
  release_sprite_board_ready();
  for (int spent = 0; spent < PAGE_LOAD_LIMIT_MS && ui_game_load_showing(); spent += 10) run_for(10);
  expect_page(!ui_game_load_showing(), page, "lets the game load");
  if (closes_in_time) {
    expect_page(game_frames_cover_pages(), page, "a page that closed in time pauses nothing");
    press(UI_KEY_EXIT, 1);
    return;
  }
  expect_page(page->showing() && stays_paused_for(400), page, "stays over a game that has loaded");
  capture_page_over_load(page);
  page->close();
  expect_page(stays_paused_for(200) && words_shown("Resume"), page,
    "leaves the pause menu after the load");
  press(UI_KEY_BACK, 1);
  run_for(100);
  expect_page(game_frames_cover_pages(), page, "Back starts the loaded game");
  press(UI_KEY_EXIT, 1);
}

static void check_two_pages_over_game(void) {
  for (int first = 0; first < GAME_PAGE_COUNT; first++) {
    const struct game_page *before = &game_pages[first];
    const struct game_page *after = &game_pages[(first + 5) % GAME_PAGE_COUNT];
    start_page_game(PAGE_OVER_BOARD);
    before->open();
    before->close();
    after->open();
    expect_page(after->showing() && stays_paused_for(200), after, "shows straight after another");
    after->close();
    expect_page(stays_paused_for(200) && words_shown("Resume"), after, "two pages leave one pause");
    press(UI_KEY_EXIT, 1);
  }
}

static void check_page_with_pause_key(void) {
  for (int page_first = 0; page_first < 2; page_first++) {
    start_page_game(PAGE_OVER_BOARD);
    if (!page_first) ui_handle_key(UI_KEY_BACK);
    open_pairing_page();
    if (page_first) ui_handle_key(UI_KEY_PLAY_PAUSE);
    expect(ui_pair_showing() && stays_paused_for(200),
      "pages over games: Pause and the pairing page at one moment keep the game paused");
    hide_pairing_page();
    expect(words_shown("Resume"), "pages over games: Pause and the page leave the pause menu");
    press(UI_KEY_EXIT, 1);
  }
}

static void check_exit_on_pairing_page(void) {
  start_page_game(PAGE_OVER_BOARD);
  open_pairing_page();
  run_for(600);
  ui_handle_key(UI_KEY_EXIT);
  expect(!ui_pair_showing() && !ui_game_playing(),
    "pages over games: Exit on the pairing page quits the game too");
}

static void check_pairing_page_expires_over_game(void) {
  start_page_game(PAGE_OVER_BOARD);
  open_pairing_page();
  run_for(2 * 60 * 1000 + 2000);
  expect(!ui_pair_showing() && ui_game_playing() && !game_frames_cover_pages(),
    "pages over games: the game stays paused when the code expires");
  press(UI_KEY_EXIT, 1);
}

static void check_pages_over_games(lv_display_t *display, const char *directory) {
  page_display = display;
  page_directory = directory;
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  ui_set_games_menu(1);
  go_to_rail(RAIL_LIVE);
  for (int i = 0; i < GAME_PAGE_COUNT; i++) {
    for (int game = 0; game < PAGE_GAMES; game++) check_page_over_game(&game_pages[i], game);
    check_page_during_load(&game_pages[i], 0);
    check_page_during_load(&game_pages[i], 1);
  }
  check_two_pages_over_game();
  check_page_with_pause_key();
  check_exit_on_pairing_page();
  check_pairing_page_expires_over_game();
  use_page_games(0);
  ui_set_game_files(NULL, 0);
  ui_set_games_menu(0);
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

enum tv_way { TV_CHANNEL, TV_STATION, TV_RECORDING, TV_FILM, TV_AGENT_CHANNEL, TV_AGENT_RECORDING,
  TV_REMINDER, TV_WAYS };

enum tv_moment { TV_IN_PLAY, TV_IN_PAUSE_MENU, TV_IN_LOAD, TV_UNDER_CLASH, TV_MOMENTS };

#define TV_WAY_CHANNEL 7
#define TV_WAY_STATION 25
#define TV_FILM_PATH "Movies/The Dish.mp4"

static void offer_tv_samples(void) {
  static struct ui_channel channels[] = {
    {2, "ABC TV", "Now: ABC News at Seven", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {TV_WAY_CHANNEL, "7 Sydney", "Now: Home and Away", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {TV_WAY_STATION, "ABC SYDNEY", "Now: Drive", "", "", UI_DEFINITION_UNKNOWN,
      RADIO_AIRING(50, 180)},
  };
  ui_set_channels(channels, (int)(sizeof channels / sizeof channels[0]));
}

static void watch_from_reminder(enum ui_notice_kind kind, enum ui_notice_answer answer) {
  if (kind == UI_NOTICE_REMINDER && answer == UI_NOTICE_ACCEPT) ui_watch_channel(TV_WAY_CHANNEL);
}

static void ask_for_tv(enum tv_way way) {
  static const struct ui_media_file film = {"usb-sdb1", TV_FILM_PATH, "The Dish",
    UI_MEDIA_KIND_VIDEO, 5000, 90};
  if (way == TV_CHANNEL) ui_watch_channel(TV_WAY_CHANNEL);
  if (way == TV_STATION) ui_watch_channel(TV_WAY_STATION);
  if (way == TV_RECORDING) ui_watch_recording_from_web(0);
  if (way == TV_FILM) ui_media_play_file(&film);
  if (way == TV_AGENT_CHANNEL) {
    expect(agent_starts(UI_AGENT_PLAY_CHANNEL, TV_WAY_CHANNEL, 0) == UI_AGENT_OK,
      "TV over games: an agent may play a channel over a game");
  }
  if (way == TV_AGENT_RECORDING) {
    expect(agent_starts(UI_AGENT_PLAY_RECORDING, 0, 0) == UI_AGENT_OK,
      "TV over games: an agent may play a recording over a game");
  }
  if (way != TV_REMINDER) return;
  open_reminder_page();
  run_for(600);
  ui_handle_key(UI_KEY_OK);
}

static void expect_tv(int passed, enum tv_way way, enum tv_moment moment, const char *what) {
  static const char *const ways[] = {"a channel", "a station", "a recording", "a film",
    "a channel of an agent", "a recording of an agent", "Watch on a reminder"};
  static const char *const moments[] = {"in play", "in the pause menu", "in a load",
    "under a question"};
  char check[200];
  snprintf(check, sizeof check, "TV over games: %s %s: %s", ways[way], moments[moment], what);
  expect(passed, check);
}

static void start_game_for_tv(enum page_game game, enum tv_moment moment) {
  if (moment != TV_IN_LOAD) {
    start_page_game(game);
    if (moment == TV_IN_PAUSE_MENU) press(UI_KEY_BACK, 1);
    if (moment == TV_UNDER_CLASH) open_clash_page();
    return;
  }
  use_page_games(1);
  sprite_board.ready_held = 1;
  ui_games_play_built_in(SNAKE_SPRITES_GAME);
  run_for(100);
  expect(ui_game_load_showing(), "TV over games: the game loads");
}

static void end_load_for_tv(enum tv_moment moment) {
  if (moment != TV_IN_LOAD) return;
  release_sprite_board_ready();
  for (int spent = 0; spent < PAGE_LOAD_LIMIT_MS && ui_game_load_showing(); spent += 10) run_for(10);
}

static void check_tv_closes_game(enum tv_way way, enum page_game game, enum tv_moment moment) {
  page_file_quits = 0;
  start_game_for_tv(game, moment);
  ask_for_tv(way);
  ui_player_update(UI_PLAYER_TUNING, "");
  tick_status();
  end_load_for_tv(moment);
  expect_tv(ui_game_playing() && stays_paused_for(200), way, moment,
    "the game waits until the player starts");
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect_tv(!ui_game_playing() && ui_watching(), way, moment, "the TV shows what plays");
  expect_tv(lv_obj_has_flag(ui_games_stage(), LV_OBJ_FLAG_HIDDEN) && !words_shown("Resume"), way,
    moment, "nothing of the game stays");
  expect_tv(game != PAGE_OVER_FILE || page_file_quits == 1, way, moment, "the emulator ends");
  expect_tv(game != PAGE_OVER_BOARD || !sprite_board.running, way, moment, "the board ends");
  ui_clash_hide();
  if (!ui_stop_live()) ui_stop_watching();
}

static void check_no_tv_keeps_game(enum tv_way way, enum page_game game, enum tv_moment moment) {
  page_file_quits = 0;
  start_game_for_tv(game, moment);
  ask_for_tv(way);
  end_load_for_tv(moment);
  ui_player_update(UI_PLAYER_FAILED, "All tuners are busy");
  expect_tv(ui_game_playing() && !ui_watching() && stays_paused_for(200) && !page_file_quits, way,
    moment, "no free tuner keeps the game, paused");
  expect_tv(words_shown("All tuners are busy"), way, moment, "the message shows");
  ui_clash_hide();
  press(UI_KEY_BACK, 1);
  run_for(100);
  expect_tv(game_frames_cover_pages(), way, moment, "Back goes on with the game");
  press(UI_KEY_EXIT, 1);
}

static int page_pin_right;
static int tv_stops;

static enum ui_pin_answer answer_page_pin(const char *pin, int *wait_seconds) {
  (void)pin;
  (void)wait_seconds;
  return page_pin_right ? UI_PIN_RIGHT : UI_PIN_WRONG;
}

static void check_blocked_tv_over_game(enum page_game game) {
  const struct ui_settings_lock_handlers lock = {.check = answer_page_pin};
  ui_set_settings_lock_handlers(&lock);
  ui_set_settings_lock(1);
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .blocked_count = 1});
  static struct ui_channel blocked[1] = {
    {TV_WAY_CHANNEL, "7 Sydney", "Now: Home and Away", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
  };
  blocked[0].blocked = 1;
  ui_set_channels(blocked, 1);
  for (int turn = 0; turn < 2; turn++) {
    start_page_game(game);
    page_pin_right = 0;
    played_index = -1;
    ui_watch_channel(TV_WAY_CHANNEL);
    expect(ui_pin_showing() && played_index == -1 && stays_paused_for(200),
      "TV over games: a blocked channel asks for the PIN over the paused game");
    ui_handle_key(UI_KEY_BACK);
    expect(!ui_pin_showing() && !ui_watching() && ui_game_playing() && words_shown("Resume"),
      "TV over games: with no PIN the game stays");
    page_pin_right = 1;
    ui_watch_channel(TV_WAY_CHANNEL);
    type_pin("1234");
    expect(played_index == 0 && ui_game_playing(), "TV over games: the right PIN starts the channel");
    ui_player_update(UI_PLAYER_PLAYING, "");
    expect(!ui_game_playing() && ui_watching(), "TV over games: and the channel shows");
    ui_stop_live();
    ui_parental_relock();
  }
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  offer_tv_samples();
}

static void count_tv_stop(void) {
  tv_stops++;
}

static void offer_blocked_and_free(void) {
  static struct ui_channel channels[2] = {
    {2, "ABC TV", "Now: ABC News at Seven", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {TV_WAY_CHANNEL, "7 Sydney", "Now: Home and Away", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
  };
  channels[1].blocked = 1;
  static const struct ui_settings_lock_handlers lock = {.check = answer_page_pin};
  ui_set_settings_lock_handlers(&lock);
  ui_set_settings_lock(1);
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .blocked_count = 1});
  ui_set_channels(channels, 2);
  page_pin_right = 1;
}

static void forget_blocked(void) {
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  offer_tv_samples();
}

static void check_pin_through_ticks(enum page_game game) {
  offer_blocked_and_free();
  for (int watches = 1; watches <= 2; watches++) {
    for (int ticks = 0; ticks < 3; ticks++) {
      start_page_game(game);
      ui_parental_relock();
      played_index = -1;
      for (int i = 0; i < watches; i++) ui_watch_channel(TV_WAY_CHANNEL);
      type_pin_keys("12");
      for (int i = 0; i < ticks; i++) tick_status();
      expect(ui_pin_asking_for(UI_PIN_WATCH) && ui_watching(),
        "TV over games: the PIN page keeps its watch through the status");
      type_pin("34");
      expect(played_index == 1 && !ui_pin_showing(),
        "TV over games: the PIN counts with the digits from before the status");
      ui_player_update(UI_PLAYER_PLAYING, "");
      expect(!ui_game_playing() && ui_watching(), "TV over games: and the channel shows");
      ui_stop_live();
    }
  }
  forget_blocked();
}

static void check_newer_watch_over_pin(enum page_game game) {
  offer_blocked_and_free();
  for (int way = 0; way < 3; way++) {
    start_page_game(game);
    ui_parental_relock();
    ui_watch_channel(TV_WAY_CHANNEL);
    tick_status();
    if (way == 0) ui_watch_channel(2);
    if (way == 1) {
      ask_for_tv(TV_FILM);
      tick_status();
      expect(ui_pin_asking_for(UI_PIN_WATCH) && !strcmp(ui_media_now()->title, "The Dish"),
        "TV over games: the page asks for the newer film, and the film keeps its name");
      type_pin("1234");
    }
    if (way == 2) ui_watch_recording_from_web(0);
    tick_status();
    expect(!ui_pin_showing() && ui_watching() && ui_game_playing(),
      "TV over games: a newer watch closes the PIN page of the older one");
    ui_player_update(UI_PLAYER_PLAYING, "");
    expect(!ui_game_playing() && ui_watching(), "TV over games: and the newer one shows");
    if (!ui_stop_live()) ui_stop_watching();
  }
  forget_blocked();
}

static void check_exit_on_watch_pin(enum page_game game) {
  static const enum ui_key keys[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_MENU};
  offer_blocked_and_free();
  for (int i = 0; i < 6; i++) {
    start_page_game(game);
    ui_parental_relock();
    ui_watch_channel(TV_WAY_CHANNEL);
    tick_status();
    ui_handle_key(keys[i % 3]);
    tick_status();
    expect(!ui_pin_showing() && !ui_watching() && ui_game_playing() && words_shown("Resume"),
      "TV over games: Back, Exit and Menu on the PIN page keep the game");
    press(UI_KEY_EXIT, 1);
  }
  forget_blocked();
}

enum wait_end { WAIT_RESUME, WAIT_OK, WAIT_RESTART, WAIT_OTHER_GAME, WAIT_STOP_KEY, WAIT_PHONE_STOP,
  WAIT_STANDBY, WAIT_LIMIT, WAIT_ENDS };

static void end_wait_for_tv(enum wait_end end, enum page_game game) {
  if (end == WAIT_RESUME) ui_handle_key(UI_KEY_BACK);
  if (end == WAIT_OK) ui_handle_key(UI_KEY_OK);
  if (end == WAIT_RESTART) {
    press(UI_KEY_DOWN, game == PAGE_OVER_FILE ? 1 : PAUSE_RESTART_ROW);
    ui_handle_key(UI_KEY_OK);
  }
  if (end == WAIT_OTHER_GAME) ui_games_play_built_in(1);
  if (end == WAIT_STOP_KEY) ui_handle_key(UI_KEY_STOP);
  if (end == WAIT_PHONE_STOP) ui_playback(UI_PLAYBACK_STOP);
  if (end == WAIT_STANDBY) ui_leave_for_standby();
  for (int second = 0; end == WAIT_LIMIT && second < 100; second++) {
    run_for(1000);
    tick_status();
  }
}

static void check_wait_ends(enum tv_way way, enum page_game game, enum wait_end end) {
  static const char *const names[] = {"Back", "Resume", "Restart", "another game", "the key Stop",
    "Stop from the phone", "standby", "a long wait"};
  char check[160];
  start_page_game(game);
  ask_for_tv(way);
  ui_player_update(UI_PLAYER_TUNING, "");
  tick_status();
  tv_stops = 0;
  end_wait_for_tv(end, game);
  snprintf(check, sizeof check, "TV over games: %s ends a watch that waits", names[end]);
  expect(!ui_watching() && tv_stops > 0 && ui_game_playing(), check);
  run_for(300);
  tick_status();
  ui_player_update(UI_PLAYER_PLAYING, "");
  tick_status();
  snprintf(check, sizeof check, "TV over games: a late picture after %s closes no game", names[end]);
  expect(!ui_watching() && ui_game_playing(), check);
  const int plays_on = end <= WAIT_OTHER_GAME;
  snprintf(check, sizeof check, "TV over games: the game is as %s leaves it", names[end]);
  expect(plays_on == game_frames_cover_pages(), check);
  ui_game_quit();
  ui_show_home();
}

static void check_wait_ends_everywhere(void) {
  static const enum tv_way ways[] = {TV_CHANNEL, TV_RECORDING, TV_FILM};
  ui_set_player_handlers(ignore_play, count_tv_stop, ignore_pause);
  for (int way = 0; way < 3; way++) {
    for (int game = 0; game < PAGE_GAMES; game++) {
      for (enum wait_end end = 0; end < WAIT_ENDS; end++) {
        for (int turn = 0; turn < 2; turn++) check_wait_ends(ways[way], game, end);
      }
    }
  }
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
}

#define SILENT_STREAM "stream-00000000000000a1"

static void stream_becomes(enum ui_stream_state state) {
  struct ui_stream_now now = {.id = SILENT_STREAM, .state = state};
  ui_player_set_stream(&now);
  ui_player_update(state == UI_STREAM_CONNECTING ? UI_PLAYER_TUNING : UI_PLAYER_PLAYING, "");
  tick_status();
}

static void check_silent_stream(enum page_game game, int radio) {
  static struct ui_channel stream[1] = {
    {900, "Harbour FM", "", "", "", UI_DEFINITION_UNKNOWN, .uuid = SILENT_STREAM},
  };
  stream[0].radio = radio;
  ui_set_channels(stream, 1);
  ui_set_player_handlers(ignore_play, count_tv_stop, ignore_pause);
  for (int turn = 0; turn < 2; turn++) {
    start_page_game(game);
    ui_watch_channel(900);
    stream_becomes(UI_STREAM_CONNECTING);
    tv_stops = 0;
    stream_becomes(UI_STREAM_SILENT);
    expect(ui_game_playing() && !ui_watching() && tv_stops == 1 && stays_paused_for(200),
      "TV over games: a stream that does not answer keeps the game");
    expect(words_shown(radio ? UI_STATION_SILENT_TEXT : UI_CHANNEL_SILENT_TEXT),
      "TV over games: and says that it isn't playing");
    ui_watch_channel(900);
    ui_player_set_stream(&(struct ui_stream_now){0});
    stream_becomes(UI_STREAM_PLAYING);
    expect(!ui_game_playing() && ui_watching(), "TV over games: a stream that plays shows");
    ui_stop_live();
  }
  ui_player_set_stream(&(struct ui_stream_now){0});
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  offer_tv_samples();
}

static void check_deleted_stream_under_pin(void) {
  static struct ui_channel streams[2] = {
    {2, "ABC TV", "Now: ABC News at Seven", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {900, "Harbour FM", "", "", "", UI_DEFINITION_UNKNOWN, .uuid = SILENT_STREAM, .blocked = 1},
  };
  offer_blocked_and_free();
  for (int over_game = 0; over_game < 2; over_game++) {
    for (int turn = 0; turn < 2; turn++) {
      ui_set_channels(streams, 2);
      if (over_game) start_page_game(PAGE_OVER_BOARD);
      ui_parental_relock();
      ui_watch_channel(900);
      if (!over_game) ui_handle_key(UI_KEY_OK);
      tick_status();
      expect(ui_pin_asking_for(UI_PIN_WATCH) && ui_watching(),
        "TV over games: a blocked stream asks for the PIN");
      ui_set_channels(streams, 1);
      expect(!ui_pin_showing() && !ui_watching() && ui_game_playing() == over_game,
        "TV over games: the PIN page goes with a stream that is deleted");
      ui_game_quit();
    }
  }
  forget_blocked();
}

static void check_long_wait_message(void) {
  start_page_game(PAGE_OVER_BOARD);
  ui_watch_channel(TV_WAY_CHANNEL);
  for (int second = 0; second < 100 && ui_watching(); second++) {
    run_for(1000);
    tick_status();
  }
  expect(words_shown("That didn't start. Try again"), "TV over games: a long wait ends with words");
  press(UI_KEY_EXIT, 1);
}

static void check_nobody_asked_for_tv(void) {
  for (int game = 0; game < PAGE_GAMES; game++) {
    for (int turn = 0; turn < 2; turn++) {
      start_page_game(game);
      if (turn) press(UI_KEY_BACK, 1);
      expect(ui_follow_recording(0), "TV over games: a recording that starts by itself plays nothing");
      expect(ui_game_playing() && !ui_watching() && (turn || game_frames_cover_pages()),
        "TV over games: and the game goes on");
      press(UI_KEY_EXIT, 1);
    }
  }
  expect(!ui_follow_recording(0) && ui_watching(), "TV over games: with no game it plays");
  expect(ui_follow_recording(0), "TV over games: and not over what plays");
  ui_stop_watching();
}

static void check_agent_game_over_game(void) {
  start_page_game(PAGE_OVER_FILE);
  expect(agent_starts(UI_AGENT_PLAY_GAME, 1, 0) == UI_AGENT_GAME_OPEN && ui_game_playing(),
    "TV over games: an agent does not replace a game with a game");
  press(UI_KEY_EXIT, 1);
}

static void check_tv_over_games(void) {
  ui_set_games_menu(1);
  ui_set_notice_handler(watch_from_reminder);
  offer_tv_samples();
  for (enum tv_way way = 0; way < TV_WAYS; way++) {
    for (enum tv_moment moment = 0; moment < TV_MOMENTS; moment++) {
      if (moment == TV_UNDER_CLASH && way >= TV_AGENT_CHANNEL) continue;
      for (int game = 0; game < PAGE_GAMES; game++) {
        if (moment == TV_IN_LOAD && game != PAGE_OVER_BOARD) continue;
        for (int turn = 0; turn < 2; turn++) {
          check_tv_closes_game(way, game, moment);
          check_no_tv_keeps_game(way, game, moment);
        }
      }
    }
  }
  for (int game = 0; game < PAGE_GAMES; game++) {
    check_blocked_tv_over_game(game);
    check_pin_through_ticks(game);
    check_newer_watch_over_pin(game);
    check_exit_on_watch_pin(game);
    check_silent_stream(game, 0);
    check_silent_stream(game, 1);
  }
  check_wait_ends_everywhere();
  check_deleted_stream_under_pin();
  check_long_wait_message();
  check_nobody_asked_for_tv();
  check_agent_game_over_game();
  use_page_games(0);
  ui_set_game_files(NULL, 0);
  ui_set_games_menu(0);
  ui_set_notice_handler(note_notice_answer);
  load_samples();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

static void check_updating_over_game(void) {
  for (int game = 0; game < PAGE_GAMES; game++) {
    start_page_game(game);
    ui_show_updating();
    expect(ui_updating_showing() && stays_paused_for(400),
      "pages over games: the update page shows over the game");
    ui_show_updating();
    expect(ui_updating_showing() && stays_paused_for(100),
      "pages over games: the update page stays over the game");
    ui_game_quit();
  }
  use_page_games(0);
  ui_set_game_files(NULL, 0);
}

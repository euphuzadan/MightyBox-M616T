#define RETURN_LEAD "standby return: "
#define RETURN_OLD 2
#define RETURN_SEVEN 7
#define RETURN_STATION 25
#define RETURN_STREAM 800
#define RETURN_MENU (-1)
#define RETURN_TURNS 5
#define RETURN_SEVEN_AT 1
#define RETURN_CHANNELS 5
#define RETURN_IN_FOLDER 2
#define RETURN_ALONE 9
#define RETURN_GROWING 0
#define RETURN_WATCHED 3
#define RETURN_TIMES .definition = UI_DEFINITION_SD, .now_start = SAMPLE_NOW - 720, \
  .now_stop = SAMPLE_NOW + 1080

struct return_calls {
  int plays;
  int channel_index;
  int recordings;
  int recording_index;
  enum ui_recording_action action;
  int pauses;
};

struct return_state {
  const char *name;
  void (*open)(void);
  enum ui_place place;
  int returns;
};

static struct return_calls return_calls;
static const char *return_reason = "";
static struct ui_channel return_channels[RETURN_CHANNELS];

static void note_return_play(enum ui_media media, int index) {
  (void)media;
  return_calls.plays++;
  return_calls.channel_index = index;
}

static void note_return_pause(int paused) {
  (void)paused;
  return_calls.pauses++;
}

static void note_return_recording(enum ui_recording_action action, int index) {
  return_calls.recordings++;
  return_calls.recording_index = index;
  return_calls.action = action;
}

static void take_return_calls(void) {
  ui_set_player_handlers(note_return_play, ignore_stop, note_return_pause);
  ui_set_recording_handler(note_return_recording);
}

static void offer_return_channels(void) {
  static const struct ui_channel samples[RETURN_CHANNELS] = {
    {.number = RETURN_OLD, .name = "ABC TV", .now = "Now: ABC News at Seven", RETURN_TIMES,
      .uuid = "return-abc"},
    {.number = RETURN_SEVEN, .name = "7 Sydney", .now = "Now: Home and Away", RETURN_TIMES,
      .uuid = "return-seven"},
    {.number = 9, .name = "9HD Sydney", .now = "Now: A Current Affair", RETURN_TIMES,
      .uuid = "return-nine"},
    {.number = RETURN_STATION, .name = "ABC SYDNEY", .now = "Now: Drive", RETURN_TIMES,
      .uuid = "return-station", .radio = 1},
    {.number = RETURN_STREAM, .name = "Harbour Community TV", .uuid = STREAM_UUID(80)},
  };
  memcpy(return_channels, samples, sizeof return_channels);
  ui_set_channels(return_channels, RETURN_CHANNELS);
}

static void expect_return(int holds, const char *row, const char *what) {
  char check[240];
  snprintf(check, sizeof check, RETURN_LEAD "%s: %s", row, what);
  expect(holds, check);
}

static void go_to_standby(void) {
  ui_leave_for_standby();
  return_calls = (struct return_calls){0};
}

static void wake_with_a_key(void) {
  fake_ms += 60000;
  ui_show_home();
  return_reason = ui_return_after_standby();
}

static void watch_for_return(int number) {
  ui_watch_channel(number);
  ui_player_update(UI_PLAYER_PLAYING, "");
}

static void expect_channel_back(int number, const char *row) {
  struct ui_now_playing now;
  ui_now_playing(&now);
  expect_return(return_calls.plays == 1 && !return_calls.recordings && ui_watching() &&
    ui_watched_channel_number() == number, row, "its channel opens once");
  expect_return(!now.paused && !now.behind_live_seconds && !return_calls.pauses, row,
    "it is live");
  expect_return(!ui_pip_open() && !ui_modal_showing(), row, "nothing else is on the screen");
}

static void expect_menu_back(const char *row) {
  expect_return(!return_calls.plays && !return_calls.recordings && !ui_watching(), row,
    "nothing plays");
}

static void expect_reason(const char *reason, const char *row) {
  char what[80];
  snprintf(what, sizeof what, "the log says %s", reason);
  expect_return(!strcmp(return_reason, reason), row, what);
}

static void begin_return_state(const char *row) {
  ui_stop_playing();
  ui_show_home();
  offer_return_channels();
  load_sample_recordings();
  take_return_calls();
  go_to_rail(RAIL_LIVE);
  watch_for_return(RETURN_OLD);
  go_to_standby();
  wake_with_a_key();
  expect_return(return_calls.plays == 1 && ui_watched_channel_number() == RETURN_OLD, row,
    "an earlier channel came back");
  ui_stop_playing();
}

static void open_return_live(void) {
  watch_for_return(RETURN_SEVEN);
}

static void open_return_paused(void) {
  open_return_live();
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .speed = 1, .buffered_seconds = 60});
  ui_set_paused(1);
}

static void open_return_behind(void) {
  open_return_live();
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .speed = 1, .shifted = 1,
    .behind_seconds = 300, .buffered_seconds = 600});
}

static void open_return_station(void) {
  watch_for_return(RETURN_STATION);
}

static void open_return_stream(void) {
  watch_for_return(RETURN_STREAM);
}

static void open_return_no_picture_yet(void) {
  ui_watch_channel(RETURN_SEVEN);
  ui_player_update(UI_PLAYER_TUNING, "");
}

static void open_return_no_signal(void) {
  open_return_no_picture_yet();
  ui_player_update(UI_PLAYER_FAILED, "No signal for this channel");
  expect_return(!ui_watching(), "S19 no signal", "the menu is on the screen before standby");
}

static void open_return_details(void) {
  open_return_live();
  ui_handle_key(UI_KEY_INFO);
}

static void open_return_help(void) {
  open_return_live();
  ui_handle_key(UI_KEY_BLUE);
  expect_return(ui_help_showing(), "S15 Help", "it opens");
}

static void open_return_voice_list(void) {
  open_return_live();
  show_many_voice_results();
  expect_return(ui_voice_showing_results(), "S15 voice list", "it opens");
}

static void open_return_stop_question(void) {
  open_return_live();
  snprintf(sample_recordings[RETURN_GROWING].channel_uuid,
    sizeof sample_recordings[RETURN_GROWING].channel_uuid, "%s",
    return_channels[RETURN_SEVEN_AT].uuid);
  return_channels[RETURN_SEVEN_AT].recording_now = 1;
  ui_set_channels(return_channels, RETURN_CHANNELS);
  ui_set_recordings(sample_recordings, sample_recording_count);
  run_for(RECORD_PRESS_SETTLE_MS);
  ui_handle_key(UI_KEY_STOP);
  expect_return(words_shown("End recording?"), "S15 stop question", "it opens");
}

static void open_return_clash_question(void) {
  open_return_live();
  ui_show_live_record_clash(&(struct ui_live_record_clash){.channel_number = RETURN_SEVEN,
    .title = "Home and Away", .channel = "7 Sydney", .tuners = 3});
  expect_return(ui_live_record_open(), "S15 clash question", "it opens");
}

static void open_return_menu_over_live(void) {
  open_return_live();
  ui_handle_key(UI_KEY_BACK);
  expect_return(ui_live_behind_menu(), "S13 menu", "live TV goes on behind it");
}

static void open_return_file(void) {
  prepare_media();
  set_media_places(1, 1, 0, 0);
  open_media_stick();
  press_media(UI_KEY_DOWN, 4);
  start_second_video();
  expect_return(ui_watching(), "S11 file", "it plays");
  take_return_calls();
}

static void open_return_photos(void) {
  open_slideshow_on_stick();
  expect_return(ui_slideshow_showing(), "S11 photos", "they show");
  take_return_calls();
}

static void open_return_film(void) {
  open_return_live();
  ui_welcome_play();
  expect_return(ui_welcome_playing(), "S18 welcome film", "it plays");
}

static void open_return_remote_set_up(void) {
  ui_show_learning(UI_KEY_UP, 0, 10, 0);
}

static void check_return_states(void) {
  static const struct return_state states[] = {
    {"S1 live TV", open_return_live, 0, RETURN_SEVEN},
    {"S2 paused", open_return_paused, 0, RETURN_SEVEN},
    {"S2 behind live", open_return_behind, 0, RETURN_SEVEN},
    {"S4 radio", open_return_station, 0, RETURN_STATION},
    {"S5 own stream", open_return_stream, 0, RETURN_STREAM},
    {"S11 file", open_return_file, 0, RETURN_MENU},
    {"S11 photos", open_return_photos, 0, RETURN_MENU},
    {"S13 menu", open_return_menu_over_live, 0, RETURN_MENU},
    {"S13 Guide", open_return_live, UI_PLACE_GUIDE, RETURN_MENU},
    {"S13 Settings", open_return_live, UI_PLACE_SYSTEM, RETURN_MENU},
    {"S14 menu", ui_show_home, 0, RETURN_MENU},
    {"S14 Guide", ui_show_home, UI_PLACE_GUIDE, RETURN_MENU},
    {"S14 Recordings", ui_show_home, UI_PLACE_RECORDINGS, RETURN_MENU},
    {"S14 Settings", ui_show_home, UI_PLACE_SYSTEM, RETURN_MENU},
    {"S15 Info", open_return_details, 0, RETURN_SEVEN},
    {"S15 Help", open_return_help, 0, RETURN_SEVEN},
    {"S15 voice list", open_return_voice_list, 0, RETURN_SEVEN},
    {"S15 stop question", open_return_stop_question, 0, RETURN_SEVEN},
    {"S15 clash question", open_return_clash_question, 0, RETURN_SEVEN},
    {"S18 welcome film", open_return_film, 0, RETURN_MENU},
    {"S18 remote set-up", open_return_remote_set_up, 0, RETURN_MENU},
    {"S19 no picture yet", open_return_no_picture_yet, 0, RETURN_SEVEN},
    {"S19 no signal", open_return_no_signal, 0, RETURN_MENU},
  };
  for (size_t i = 0; i < sizeof states / sizeof states[0]; i++) {
    begin_return_state(states[i].name);
    states[i].open();
    if (states[i].place) ui_open_place(states[i].place);
    if (states[i].place) expect_return(!ui_watching(), states[i].name, "it is over the picture");
    go_to_standby();
    ui_player_set_timeshift(&(struct ui_timeshift){0});
    wake_with_a_key();
    if (states[i].returns == RETURN_MENU) expect_menu_back(states[i].name);
    expect_reason(states[i].returns == RETURN_MENU ? "empty-note" : "came-back", states[i].name);
    if (states[i].returns == RETURN_MENU) continue;
    expect_channel_back(states[i].returns, states[i].name);
  }
}

static void check_return_from_two_pictures(void) {
  static const struct {
    const char *name;
    int focuses;
    int swaps;
    int returns;
  } cases[] = {
    {"S3 sound on the large picture", 0, 0, RETURN_OLD},
    {"S3 sound on the small picture", 1, 0, RETURN_OLD},
    {"S3 swapped", 0, 1, RETURN_SEVEN},
    {"S3 swapped, sound on the other", 1, 1, RETURN_SEVEN},
  };
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    begin_return_state(cases[i].name);
    watch_for_return(RETURN_OLD);
    press(UI_KEY_BACK, 1);
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_GREEN, 1);
    expect_return(ui_pip_open(), cases[i].name, "two pictures show");
    press(UI_KEY_OK, cases[i].focuses);
    press(UI_KEY_GREEN, cases[i].swaps);
    go_to_standby();
    wake_with_a_key();
    expect_channel_back(cases[i].returns, cases[i].name);
  }
  ui_set_pip_handlers(&(struct ui_pip_handlers){0});
}

static void load_game_for_return(const char *row) {
  use_page_games(1);
  sprite_board.ready_held = 1;
  ui_games_play_built_in(SNAKE_SPRITES_GAME);
  run_for(100);
  expect_return(ui_game_load_showing(), row, "the game loads");
}

static void check_return_from_games(void) {
  static const struct {
    const char *name;
    int loads;
    int channel_waits;
  } cases[] = {
    {"S12 game", 0, 0},
    {"S12 game with a channel that waits", 0, 1},
    {"S12 game that loads", 1, 0},
    {"S12 game that loads with a channel that waits", 1, 1},
  };
  ui_set_games_menu(1);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const char *row = cases[i].name;
    begin_return_state(row);
    if (cases[i].loads) load_game_for_return(row);
    else start_page_game(PAGE_OVER_BOARD);
    if (cases[i].channel_waits) ui_watch_channel(RETURN_SEVEN);
    expect_return(ui_game_playing() && ui_watching() == cases[i].channel_waits, row,
      "it is so before standby");
    go_to_standby();
    wake_with_a_key();
    expect_menu_back(row);
    expect_return(ui_game_playing() == !cases[i].loads, row, "the game is as today");
    if (cases[i].loads) release_sprite_board_ready();
    ui_game_quit();
  }
  use_page_games(0);
  ui_set_game_files(NULL, 0);
  ui_set_games_menu(0);
}

static void set_return_pin(const struct ui_parental *controls) {
  static const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  ui_set_parental(controls);
}

static void clear_return_pin(void) {
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_parental_set_clock(SAMPLE_NOW, 1);
}

static void expect_lock_back(const char *row) {
  expect_return(ui_watching() && ui_lock_screen_showing(), row, "the lock screen shows");
  expect_return(!return_calls.plays && !return_calls.recordings && !return_calls.pauses, row,
    "the player gets no call before the PIN");
}

static void expect_pin_opens_channel(const char *row) {
  type_lock_pin();
  expect_return(return_calls.plays == 1 && return_calls.channel_index == RETURN_SEVEN_AT, row,
    "the PIN opens the channel");
}

static void check_return_to_locked_channel(void) {
  static const char *const rows[] = {"S16 lock screen of a channel",
    "S16 channel opened with the PIN"};
  for (int opened = 0; opened < 2; opened++) {
    begin_return_state(rows[opened]);
    set_return_pin(&(struct ui_parental){.pin_set = 1, .blocked_count = 1});
    return_channels[RETURN_SEVEN_AT].blocked = 1;
    ui_set_channels(return_channels, RETURN_CHANNELS);
    ui_watch_channel(RETURN_SEVEN);
    if (opened) type_lock_pin();
    expect_return(ui_lock_screen_showing() != opened, rows[opened], "it is so before standby");
    go_to_standby();
    wake_with_a_key();
    expect_lock_back(rows[opened]);
    expect_pin_opens_channel(rows[opened]);
    clear_return_pin();
  }
}

static void block_in_standby(void) {
  return_channels[RETURN_SEVEN_AT].blocked = 1;
  ui_set_channels(return_channels, RETURN_CHANNELS);
}

static void start_pin_hours_in_standby(void) {
  ui_parental_set_clock(SAMPLE_NOW + 3600, 1);
}

static void start_programme_over_limit(void) {
  return_channels[RETURN_SEVEN_AT].now_rating = UI_RATING_M;
  ui_set_channels(return_channels, RETURN_CHANNELS);
}

static void check_lock_that_came_in_standby(void) {
  static const struct {
    const char *name;
    void (*change)(void);
    int rating;
    struct ui_parental controls;
  } cases[] = {
    {"C5 channel blocked", block_in_standby, UI_RATING_PG,
      {.pin_set = 1, .limit = UI_LIMIT_PG, .blocked_count = 1}},
    {"C5 PIN hours on", start_pin_hours_in_standby, UI_RATING_M,
      {.pin_set = 1, .limit = UI_LIMIT_PG, .hours = {1, 20 * 60, 22 * 60}}},
    {"C5 programme over the limit", start_programme_over_limit, UI_RATING_PG,
      {.pin_set = 1, .limit = UI_LIMIT_PG}},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    begin_return_state(cases[i].name);
    ui_parental_set_clock(SAMPLE_NOW, 1);
    set_return_pin(&cases[i].controls);
    return_channels[RETURN_SEVEN_AT].now_rating = cases[i].rating;
    ui_set_channels(return_channels, RETURN_CHANNELS);
    watch_for_return(RETURN_SEVEN);
    expect_return(!ui_lock_screen_showing(), cases[i].name, "it is open before standby");
    go_to_standby();
    cases[i].change();
    wake_with_a_key();
    expect_lock_back(cases[i].name);
    expect_pin_opens_channel(cases[i].name);
    clear_return_pin();
  }
}

static void remove_in_standby(void) {
  memmove(&return_channels[RETURN_SEVEN_AT], &return_channels[RETURN_SEVEN_AT + 1],
    sizeof return_channels[0] * (RETURN_CHANNELS - RETURN_SEVEN_AT - 1));
  ui_set_channels(return_channels, RETURN_CHANNELS - 1);
}

static void hide_in_standby(void) {
  return_channels[RETURN_SEVEN_AT].hidden = 1;
  ui_set_channels(return_channels, RETURN_CHANNELS);
}

static void empty_in_standby(void) {
  ui_set_channels(return_channels, 0);
}

static void renumber_in_standby(void) {
  const struct ui_channel seven = return_channels[RETURN_SEVEN_AT];
  return_channels[RETURN_SEVEN_AT] = return_channels[0];
  return_channels[0] = seven;
  return_channels[0].number = 70;
  return_channels[RETURN_SEVEN_AT].number = RETURN_SEVEN;
  ui_set_channels(return_channels, RETURN_CHANNELS);
}

static void check_channels_that_change_in_standby(void) {
  static const struct {
    const char *name;
    void (*change)(void);
    int returns;
    const char *reason;
  } cases[] = {
    {"C3 channel gone", remove_in_standby, RETURN_MENU, "missing"},
    {"C3 channel hidden", hide_in_standby, RETURN_MENU, "hidden"},
    {"C4 number changed", renumber_in_standby, 70, "came-back"},
    {"C9 no lists", empty_in_standby, RETURN_MENU, "missing"},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    begin_return_state(cases[i].name);
    watch_for_return(RETURN_SEVEN);
    go_to_standby();
    cases[i].change();
    wake_with_a_key();
    expect_reason(cases[i].reason, cases[i].name);
    if (cases[i].returns == RETURN_MENU) expect_menu_back(cases[i].name);
    else expect_channel_back(cases[i].returns, cases[i].name);
  }
}

static void check_return_under_a_page(void) {
  static const char *const rows[] = {"rule 3 welcome page", "rule 3 remote set-up",
    "rule 3 notice"};
  for (int page = 0; page < 3; page++) {
    begin_return_state(rows[page]);
    watch_for_return(RETURN_SEVEN);
    go_to_standby();
    ui_show_home();
    if (page == 0) ui_set_welcome_page(UI_WELCOME_PAGE_NO_VIDEO);
    if (page == 1) ui_show_learning(UI_KEY_UP, 0, 10, 0);
    if (page == 2) {
      raise_sample_notice(UI_NOTICE_DISK, "The disk is failing", "", "Disk health", "Close");
    }
    return_reason = ui_return_after_standby();
    expect_reason("not-on-menu", rows[page]);
    expect_menu_back(rows[page]);
    ui_set_welcome_page(UI_WELCOME_PAGE_NONE);
    ui_show_home();
  }
}

static void check_signal_lost_in_standby(void) {
  const char *row = "S19 signal lost in standby";
  begin_return_state(row);
  watch_for_return(RETURN_SEVEN);
  go_to_standby();
  wake_with_a_key();
  expect_channel_back(RETURN_SEVEN, row);
  ui_player_update(UI_PLAYER_FAILED, "No signal for this channel");
  expect_return(!ui_watching() && words_shown("No signal for this channel"), row,
    "the message of today shows");
}

static void check_many_standbys_on_a_channel(void) {
  begin_return_state("W9 channel");
  watch_for_return(RETURN_SEVEN);
  for (int turn = 0; turn < RETURN_TURNS; turn++) {
    go_to_standby();
    wake_with_a_key();
    expect_channel_back(RETURN_SEVEN, "W9 channel");
    if (turn % 2) ui_player_update(UI_PLAYER_PLAYING, "");
  }
  press(UI_KEY_BACK, 1);
  go_to_standby();
  wake_with_a_key();
  expect_menu_back("W9 menu after the channel");
  go_to_standby();
  wake_with_a_key();
  expect_menu_back("W9 menu twice");
}

static void check_return_with_kids(void) {
  for (int locked = 0; locked < 2; locked++) {
    const char *row = locked ? "S17 locked kids menu" : "S17 kids menu that is not locked";
    begin_return_state(row);
    if (locked) start_kids_checks();
    else start_open_kids(NULL, 1);
    take_return_calls();
    kids_host_open();
    run_for(RETURN_WAIT_MS);
    ui_kids_shelves_focus_first();
    kids_press(UI_KEY_OK, 1);
    ui_player_update(UI_PLAYER_PLAYING, "");
    expect_return(ui_kids_in_use() && ui_watching(), row, "a channel plays inside it");
    go_to_standby();
    ui_kids_set_standby(1);
    kids_menu_note_standby();
    kids_host_step();
    ui_show_home();
    ui_kids_set_standby(0);
    kids_host_step();
    ui_return_after_standby();
    expect_menu_back(row);
    expect_return(ui_kids_in_use() == locked, row, "the same menu as today shows");
    kids_host_leave();
    end_kids_checks();
  }
}

static void play_for_return(int index) {
  ui_watch_recording(index, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
}

static const struct {
  const char *name;
  int index;
  int paused;
  int fast;
  int listed;
} return_recordings[] = {
  {"S6 recording that plays", RETURN_ALONE, 0, 0, 1},
  {"S6 recording in a folder", RETURN_IN_FOLDER, 0, 0, 1},
  {"S7 recording that is paused", RETURN_ALONE, 1, 0, 1},
  {"S8 recording that still records", RETURN_GROWING, 0, 0, 1},
  {"S9 recording at its end", RETURN_WATCHED, 0, 0, 0},
  {"S10 fast forward", RETURN_ALONE, 0, 1, 1},
};

#define RETURN_RECORDINGS (sizeof return_recordings / sizeof return_recordings[0])

static void stand_by_over_recording(size_t row) {
  begin_return_state(return_recordings[row].name);
  play_for_return(return_recordings[row].index);
  if (return_recordings[row].paused) ui_set_paused(1);
  if (return_recordings[row].fast) press(UI_KEY_FAST_FORWARD, 1);
  expect_return(ui_watching_recording(), return_recordings[row].name, "it is on the screen");
  go_to_standby();
}

static void expect_list_back(const char *row) {
  expect_menu_back(row);
  expect_return(ui_agent_screen_now() == UI_AGENT_SCREEN_RECORDINGS, row,
    "the Recordings list shows");
}

static void expect_ok_plays(int index, const char *row) {
  press(UI_KEY_OK, 1);
  if (ui_recordings_choices_open()) press(UI_KEY_OK, 1);
  expect_return(return_calls.recordings == 1 && return_calls.recording_index == index, row,
    "OK plays that recording");
  const int resumes = sample_recordings[index].position_seconds > 0;
  expect_return(!resumes || return_calls.action == UI_RECORDING_CONTINUE, row, "from its place");
}

static void check_return_to_recordings(void) {
  for (size_t row = 0; row < RETURN_RECORDINGS; row++) {
    const char *name = return_recordings[row].name;
    stand_by_over_recording(row);
    wake_with_a_key();
    expect_reason(return_recordings[row].listed ? "came-back" : "watched", name);
    if (!return_recordings[row].listed) {
      expect_menu_back(name);
      expect_return(ui_agent_screen_now() != UI_AGENT_SCREEN_RECORDINGS, name, "the menu shows");
      continue;
    }
    expect_list_back(name);
    expect_ok_plays(return_recordings[row].index, name);
  }
  stand_by_over_recording(0);
  ui_set_recordings(sample_recordings, RETURN_ALONE);
  wake_with_a_key();
  expect_reason("missing", "C1 recording deleted");
  expect_menu_back("C1 recording deleted");
  expect_return(ui_agent_screen_now() != UI_AGENT_SCREEN_RECORDINGS, "C1 recording deleted",
    "the menu shows");
}

static void check_return_to_locked_recording(void) {
  static const char *const rows[] = {"C5 recording blocked", "S16 lock screen of a recording"};
  for (int before = 0; before < 2; before++) {
    begin_return_state(rows[before]);
    set_return_pin(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG});
    sample_recordings[RETURN_ALONE].blocked = before;
    ui_set_recordings(sample_recordings, sample_recording_count);
    play_for_return(RETURN_ALONE);
    expect_return(ui_lock_screen_showing() == before, rows[before], "it is so before standby");
    go_to_standby();
    sample_recordings[RETURN_ALONE].blocked = 1;
    ui_set_recordings(sample_recordings, sample_recording_count);
    wake_with_a_key();
    expect_list_back(rows[before]);
    press(UI_KEY_OK, 2);
    expect_lock_back(rows[before]);
    type_lock_pin();
    expect_return(return_calls.recordings == 1, rows[before], "the PIN plays it");
    clear_return_pin();
  }
}

static void check_many_standbys_on_a_recording(void) {
  stand_by_over_recording(0);
  for (int turn = 0; turn < RETURN_TURNS; turn++) {
    wake_with_a_key();
    expect_list_back("W9 recording");
    go_to_standby();
  }
  wake_with_a_key();
  expect_ok_plays(RETURN_ALONE, "W9 recording");
}

static void check_standby_return(void) {
  load_samples();
  ui_parental_set_clock(SAMPLE_NOW, 1);
  check_return_states();
  check_return_from_two_pictures();
  check_return_from_games();
  check_return_to_locked_channel();
  check_lock_that_came_in_standby();
  check_channels_that_change_in_standby();
  check_return_under_a_page();
  check_signal_lost_in_standby();
  check_many_standbys_on_a_channel();
  check_return_with_kids();
  check_return_to_recordings();
  check_return_to_locked_recording();
  check_many_standbys_on_a_recording();
  ui_stop_playing();
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_set_recording_handler(apply_recording_action);
  load_samples();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

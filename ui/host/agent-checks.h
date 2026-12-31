#define AGENT_PIN "1357"
#define AGENT_FUZZ_PRESSES 6000

static const struct ui_agent_box agent_box_on;
static int agent_pauses;
static int agent_plays;
static int agent_stops;
static int agent_paused;
static int agent_screens_seen[UI_AGENT_SCREEN_COUNT];

static int shows_private_thing(void) {
  return ui_pin_showing() || ui_pair_showing() || ui_uninstall_showing() ||
    ui_search_showing() || ui_settings_typing() || ui_scheduled_typing() ||
    ui_notice_shown() != UI_NOTICE_NONE || ui_learning_showing();
}

static void class_capture(const char *name) {
  if (!lv_obj_get_child_count(lv_screen_active()) || !strcmp(name, "disk-screen")) return;
  const enum ui_agent_screen screen = ui_agent_screen_now();
  const struct ui_agent_screen_rule *rule = ui_agent_rule(screen);
  agent_screens_seen[screen]++;
  if (screen == UI_AGENT_SCREEN_UNKNOWN) {
    fprintf(stderr, "FAIL: AGENT SCREEN %s has no class\n", name);
    failures++;
  }
  if ((rule->picture || rule->message) && shows_private_thing()) {
    fprintf(stderr, "FAIL agents: a picture of %s is allowed\n", name);
    failures++;
  }
}

static void expect_agent_screen(enum ui_agent_screen wanted, const char *what) {
  const enum ui_agent_screen shown = ui_agent_screen_now();
  if (shown != wanted) fprintf(stderr, "agent screen %d, wanted %d: %s\n", shown, wanted, what);
  expect(shown == wanted, what);
}

static void agent_play_seen(enum ui_media media, int index) {
  (void)media;
  played_index = index;
  agent_plays++;
  agent_paused = 0;
}

static void agent_stop_seen(void) {
  agent_stops++;
  agent_paused = 0;
}

static enum ui_agent_answer agent_order(enum ui_agent_playback what, int seconds);
static void agent_pause_seen(int paused);

static void agent_show_pause(void) {
  if (ui_watched_channel_number() < 0) {
    ui_player_update(agent_paused ? UI_PLAYER_PAUSED : UI_PLAYER_PLAYING, "");
    return;
  }
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .shifted = agent_paused,
    .paused = agent_paused, .speed = 1, .behind_seconds = agent_paused ? 5 : 0});
}

static void expect_pause_after_a_person(const char *what) {
  agent_show_pause();
  agent_pause_seen(!agent_paused);
  agent_show_pause();
  const int before = agent_pauses;
  agent_order(UI_AGENT_PAUSE, 0);
  expect(agent_pauses == before + 1 && agent_paused, what);
}

static void agent_pause_seen(int paused) {
  agent_pauses++;
  agent_paused = paused;
}

static void agent_record_action(enum ui_recording_action action, int index) {
  started_recording = index;
  started_action = action;
  agent_plays++;
  agent_paused = 0;
}

static enum ui_agent_answer agent_order(enum ui_agent_playback what, int seconds) {
  return ui_agent_control(&(struct ui_agent_playback_order){what, seconds}, &agent_box_on);
}

static enum ui_agent_answer agent_starts(enum ui_agent_play_kind kind, int target, int from_start) {
  char replaced[UI_LONG_TEXT * 2];
  static const struct ui_media_file film = {"usb-sdb1", "Movies/The Dish.mp4", "The Dish",
    UI_MEDIA_KIND_VIDEO, 5000, 90};
  const struct ui_agent_play wanted = {kind, target, &film, from_start, "Claude Code"};
  const enum ui_agent_answer refusal = ui_agent_play_refusal(&wanted, &agent_box_on);
  if (refusal != UI_AGENT_OK) return refusal;
  return ui_agent_play(&wanted, 0, replaced, sizeof replaced);
}

static struct ui_now_playing agent_now(void) {
  struct ui_now_playing now;
  ui_now_playing(&now);
  return now;
}

static void lock_box(int on) {
  static const struct ui_settings_lock_handlers lock = {host_lock_check, host_lock_wait,
    host_lock_set, NULL};
  ui_set_settings_lock_handlers(&lock);
  host_lock_set(AGENT_PIN);
  ui_set_settings_lock(on);
  ui_settings_lock_again();
}

static void start_agent_checks(void) {
  ui_stop_live();
  ui_stop_watching();
  ui_close_overlays();
  ui_show_home();
  ui_set_games_menu(1);
  load_samples();
  ui_set_player_handlers(agent_play_seen, agent_stop_seen, agent_pause_seen);
  ui_set_recording_handler(agent_record_action);
  ui_set_skip_handler(note_skip);
  ui_set_speed_handler(ignore_speed);
}

static void end_agent_checks(void) {
  if (ui_game_playing()) ui_game_quit();
  ui_close_overlays();
  if (!ui_stop_live()) ui_stop_watching();
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_set_recording_handler(apply_recording_action);
  ui_set_games_menu(0);
  recordings_changed = 1;
  load_samples();
  go_to_rail(RAIL_LIVE);
}

static void check_agent_pages(void) {
  static const struct {
    enum ui_place place;
    enum ui_agent_screen screen;
  } places[] = {
    {UI_PLACE_LIVE_TV, UI_AGENT_SCREEN_CHANNEL_LIST}, {UI_PLACE_GUIDE, UI_AGENT_SCREEN_GUIDE},
    {UI_PLACE_RECORDINGS, UI_AGENT_SCREEN_RECORDINGS},
    {UI_PLACE_SCHEDULED, UI_AGENT_SCREEN_SCHEDULED}, {UI_PLACE_GAMES, UI_AGENT_SCREEN_GAMES},
    {UI_PLACE_HELP, UI_AGENT_SCREEN_HELP}, {UI_PLACE_SETTINGS, UI_AGENT_SCREEN_SETTINGS},
    {UI_PLACE_SYSTEM, UI_AGENT_SCREEN_SETTINGS}, {UI_PLACE_DEVELOPER, UI_AGENT_SCREEN_SETTINGS},
    {UI_PLACE_SSH_ACCESS, UI_AGENT_SCREEN_SETTINGS},
    {UI_PLACE_MCP_SERVER, UI_AGENT_SCREEN_SETTINGS}, {UI_PLACE_HTTP_API, UI_AGENT_SCREEN_SETTINGS},
    {UI_PLACE_SHARING, UI_AGENT_SCREEN_SETTINGS}, {UI_PLACE_STATUS, UI_AGENT_SCREEN_SETTINGS},
    {UI_PLACE_RECORD_WHEN_SHOWN, UI_AGENT_SCREEN_KEYBOARD},
  };
  for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
    ui_close_overlays();
    ui_open_place(places[i].place);
    expect_agent_screen(places[i].screen, "agents: the class of each page");
    const enum ui_agent_answer picture = ui_agent_may(UI_AGENT_PICTURE, &agent_box_on);
    const int is_private = !ui_agent_rule(places[i].screen)->picture;
    expect((picture == UI_AGENT_OK) != is_private, "agents: a picture only of an open page");
  }
  ui_scheduled_stop_typing();
  ui_open_place(UI_PLACE_RECORDINGS);
  ui_open_search();
  expect_agent_screen(UI_AGENT_SCREEN_KEYBOARD, "agents: search has a keyboard");
  ui_search_hide();
  ui_open_sleep_timer();
  expect_agent_screen(UI_AGENT_SCREEN_QUESTION, "agents: the sleep timer is a question");
  ui_sleep_close();
  ui_pair_request("123456");
  ui_pair_apply();
  expect_agent_screen(UI_AGENT_SCREEN_PAIRING, "agents: a pairing code");
  expect(ui_agent_may(UI_AGENT_PICTURE, &agent_box_on) == UI_AGENT_PRIVATE_SCREEN &&
    ui_agent_message("Claude Code", "hello", 5, &agent_box_on) == UI_AGENT_PRIVATE_SCREEN &&
    ui_agent_press(UI_KEY_BACK, &agent_box_on) == UI_AGENT_KEY_REFUSED &&
    agent_starts(UI_AGENT_PLAY_CHANNEL, 2, 0) == UI_AGENT_PRIVATE_SCREEN && ui_pair_showing(),
    "agents: nobody sees, hides or covers a pairing code");
  ui_pair_request(NULL);
  ui_pair_apply();
  lv_obj_t *new_page = ui_modal_tint(lv_layer_top());
  lv_obj_remove_flag(new_page, LV_OBJ_FLAG_HIDDEN);
  lv_obj_t *words = ui_text(new_page, ui_fonts.body, COLOUR_TEXT_1, "A page of tomorrow");
  (void)words;
  expect_agent_screen(UI_AGENT_SCREEN_UNKNOWN, "agents: a page that nobody classed is refused");
  lv_obj_delete(new_page);
}

static void check_agent_keys(void) {
  lock_box(1);
  go_to_rail(RAIL_SETTINGS);
  if (ui_agent_screen_now() != UI_AGENT_SCREEN_MENU_SETTINGS) ui_handle_key(UI_KEY_DOWN);
  expect_agent_screen(UI_AGENT_SCREEN_MENU_SETTINGS, "agents: the Settings row of the menu");
  expect(ui_agent_may(UI_AGENT_PICTURE, &agent_box_on) == UI_AGENT_PRIVATE_SCREEN,
    "agents: no picture beside the Settings row");
  expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_KEY_REFUSED &&
    ui_agent_press(UI_KEY_RIGHT, &agent_box_on) == UI_AGENT_KEY_REFUSED && !ui_pin_showing(),
    "agents: Settings does not open");
  expect(ui_agent_press(UI_KEY_UP, &agent_box_on) == UI_AGENT_OK &&
    ui_agent_screen_now() != UI_AGENT_SCREEN_MENU_SETTINGS, "agents: Up leaves the Settings row");
  ui_open_place(UI_PLACE_GUIDE);
  expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_OK, "agents: OK opens a programme");
  expect_agent_screen(UI_AGENT_SCREEN_PROGRAMME, "agents: the page of a programme");
  expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_KEY_REFUSED,
    "agents: OK books nothing there");
  expect(ui_agent_press(UI_KEY_BACK, &agent_box_on) == UI_AGENT_OK, "agents: Back works there");
  expect_agent_screen(UI_AGENT_SCREEN_GUIDE, "agents: and returns to the guide");
  const struct ui_notice notice = {.kind = UI_NOTICE_SLEEP, .title = "Going to standby"};
  ui_show_notice(&notice);
  pass_key_guard();
  expect(ui_agent_press(UI_KEY_BACK, &agent_box_on) == UI_AGENT_KEY_REFUSED &&
    ui_notice_shown() == UI_NOTICE_SLEEP, "agents: a key does not stop the countdown");
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 2, 0) == UI_AGENT_PRIVATE_SCREEN,
    "agents: nothing starts under a question");
  ui_hide_notice(UI_NOTICE_SLEEP);
  lock_box(0);
}

static void check_agent_zap_to_unlocked(lv_display_t *display) {
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG, .blocked_count = 1,
    .unlock_minutes = 60});
  host_lock_set("1234");
  tune_number(7);
  type_media_pin(display);
  expect(!ui_lock_screen_showing() && ui_watched_channel_number() == 7,
    "agents: a person opens a blocked programme for an hour");
  tune_number(2);
  expect(ui_agent_press(UI_KEY_CHANNEL_UP, &agent_box_on) == UI_AGENT_BLOCKED && !ui_shows_video(),
    "agents: a key does not reach it");
  tune_number(2);
  ui_handle_key(UI_KEY_CHANNEL_UP);
  expect(ui_watched_channel_number() == 7 && !ui_lock_screen_showing(),
    "agents: the remote of a person does");
  expect(ui_agent_press(UI_KEY_INFO, &agent_box_on) == UI_AGENT_OK && ui_watching(),
    "agents: a key that changes no channel stops nothing");
  ui_stop_live();
  ui_parental_relock();
  host_lock_set(AGENT_PIN);
}

static void set_agent_clock(const char *text) {
  struct ui_status status = sample_status();
  snprintf(status.clock, sizeof status.clock, "%s", text);
  ui_update(&status);
}

static void check_agent_unsure_clock(void) {
  tune_number(2);
  set_agent_clock("--:--");
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 2, 0) == UI_AGENT_BLOCKED,
    "agents: with a rating limit and no sure clock, no channel starts");
  expect(ui_agent_press(UI_KEY_CHANNEL_UP, &agent_box_on) == UI_AGENT_BLOCKED &&
    ui_watched_channel_number() == 2,
    "agents: and a key that changes the channel leaves the one that plays");
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .blocked_count = 1});
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 2, 0) == UI_AGENT_OK,
    "agents: with no limit it does");
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG, .blocked_count = 1});
  set_agent_clock("7:42pm");
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 2, 0) == UI_AGENT_OK,
    "agents: and so it does when the box has the time");
}

static void check_agent_blocks(lv_display_t *display, const char *directory) {
  lock_box(1);
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG, .blocked_count = 1});
  struct ui_channel channels[3] = {
    {.number = 2, .name = "ABC TV", .now = "Now: ABC News", .uuid = "a0",
      .now_start = SAMPLE_NOW - 60, .now_stop = SAMPLE_NOW + 3600, .now_rating = UI_RATING_G},
    {.number = 7, .name = "7 Sydney", .now = "Now: Late film", .uuid = "a1",
      .now_start = SAMPLE_NOW - 60, .now_stop = SAMPLE_NOW + 3600, .now_rating = UI_RATING_MA15},
    {.number = 9, .name = "9HD Sydney", .uuid = "a2", .blocked = 1},
  };
  ui_set_channels(channels, 3);
  tune_number(2);
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 7, 0) == UI_AGENT_BLOCKED,
    "agents: a programme above the limit");
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 9, 0) == UI_AGENT_BLOCKED, "agents: a blocked channel");
  check_agent_unsure_clock();
  channels[2].blocked = 0;
  ui_set_channels(channels, 3);
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 9, 0) == UI_AGENT_BLOCKED,
    "agents: a channel with no known programme");
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 55, 0) == UI_AGENT_NO_CHANNEL, "agents: no channel");
  expect(agent_starts(UI_AGENT_PLAY_FILE, 0, 0) == UI_AGENT_BLOCKED, "agents: a film needs the PIN");
  expect(ui_watched_channel_number() == 2 && !ui_lock_screen_showing() && !ui_pin_showing(),
    "agents: a refused order changes nothing on the screen");
  ui_watch_channel(7);
  expect_agent_screen(UI_AGENT_SCREEN_LOCK_PAGE, "agents: the lock page");
  capture(display, directory, "agent-lock-page");
  expect(agent_now().state == UI_PLAYING_BLOCKED, "agents: the state says blocked");
  expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_KEY_REFUSED && !ui_pin_showing(),
    "agents: OK does not ask for the PIN");
  expect(agent_order(UI_AGENT_RESUME, 0) == UI_AGENT_BLOCKED, "agents: play does not unlock");
  ui_handle_key(UI_KEY_OK);
  type_media_pin(display);
  ui_handle_key(UI_KEY_BACK);
  ui_stop_live();
  for (const char *pin = AGENT_PIN; ui_pin_showing() && *pin; pin++) {
    ui_handle_key((enum ui_key)(UI_KEY_DIGIT_0 + *pin - '0'));
  }
  ui_pin_cancel();
  tune_number(2);
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 7, 0) == UI_AGENT_BLOCKED,
    "agents: time that a PIN opened does not count");
  check_agent_zap_to_unlocked(display);
  struct ui_recording recordings[2] = {
    {.title = "Hard Quiz", .uuid = "r0", .rating = UI_RATING_G, .duration_seconds = 1800},
    {.title = "Late film", .uuid = "r1", .rating = UI_RATING_MA15, .duration_seconds = 1800},
  };
  ui_set_recordings(recordings, 2);
  expect(agent_starts(UI_AGENT_PLAY_RECORDING, 1, 0) == UI_AGENT_BLOCKED,
    "agents: a recording above the limit");
  expect(agent_starts(UI_AGENT_PLAY_RECORDING, 0, 0) == UI_AGENT_OK, "agents: one below it");
  ui_stop_watching();
  ui_set_parental(&(struct ui_parental){0});
  lock_box(0);
  load_samples();
}

static void check_agent_live(lv_display_t *display, const char *directory) {
  ui_open_place(UI_PLACE_LIVE_TV);
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_NOTHING_PLAYS, "agents: nothing plays");
  expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 3, 0) == UI_AGENT_OK &&
    ui_watched_channel_number() == 3, "agents: a channel starts");
  expect(agent_now().state == UI_PLAYING_STARTING, "agents: it starts first");
  ui_player_update(UI_PLAYER_PLAYING, "");
  capture_after(display, directory, "agent-started-channel", 200);
  expect(words_shown("SBS · started by Claude Code"), "agents: the notice names the agent");
  const struct ui_now_playing now = agent_now();
  expect(now.kind == UI_PLAYING_CHANNEL && now.state == UI_PLAYING_PLAYS && now.number == 3 &&
    !strcmp(now.title, "SBS World News"), "agents: the state of live TV");
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_CANNOT_PAUSE &&
    agent_order(UI_AGENT_SKIP, -30) == UI_AGENT_CANNOT_SKIP, "agents: live TV is not stored yet");
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .speed = 1});
  agent_pauses = 0;
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1, "agents: pause");
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1,
    "agents: a second pause before the player answers does not play again");
  run_for(6000);
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1,
    "agents: nor does one 6 seconds later, when the player starts slowly");
  agent_show_pause();
  run_for(4000);
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1 && agent_now().paused,
    "agents: nor one later");
  expect(agent_order(UI_AGENT_SKIP, 120) == UI_AGENT_OK && skipped_seconds == 120,
    "agents: forward after a pause");
  agent_paused = 0;
  expect(agent_order(UI_AGENT_RESUME, 0) == UI_AGENT_OK && agent_pauses == 1 &&
    !agent_now().paused, "agents: it plays already");
  agent_show_pause();
  ui_handle_key(UI_KEY_MENU);
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && ui_watching() && agent_pauses == 2,
    "agents: pause works from the menu over live TV");
  expect_pause_after_a_person("agents: live TV pauses again after a person pressed Play");
  expect(agent_order(UI_AGENT_STOP, 0) == UI_AGENT_OK && !ui_shows_video(), "agents: stop");
}

static void check_agent_streams(lv_display_t *display, const char *directory) {
  load_stream_samples(0);
  static const int numbers[] = {900, 800};
  for (int i = 0; i < 2; i++) {
    const char *id = i ? STREAM_UUID(80) : STREAM_UUID(90);
    expect(agent_starts(UI_AGENT_PLAY_CHANNEL, numbers[i], 0) == UI_AGENT_OK,
      "agents: a stream starts");
    show_stream(id, UI_STREAM_CONNECTING, "");
    expect(agent_now().state == UI_PLAYING_STARTING, "agents: a stream connects");
    ui_player_update(UI_PLAYER_PLAYING, "");
    show_stream(id, UI_STREAM_PLAYING, "The Salt Flats");
    expect(agent_now().kind == UI_PLAYING_STREAM && agent_now().state == UI_PLAYING_PLAYS &&
      !strcmp(agent_now().title, "The Salt Flats"), "agents: a stream plays");
    agent_pauses = 0;
    expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_CANNOT_PAUSE && !agent_pauses,
      "agents: a stream does not pause, and the answer says so");
    expect(agent_order(UI_AGENT_SKIP, -30) == UI_AGENT_CANNOT_SKIP, "agents: nor skip");
    expect(agent_order(UI_AGENT_RESUME, 0) == UI_AGENT_OK && !agent_pauses,
      "agents: play on a stream that plays is right");
    show_stream(id, UI_STREAM_SILENT, "");
    const struct ui_now_playing silent = agent_now();
    expect(silent.state == UI_PLAYING_SILENT && !strcmp(silent.message, i
      ? "This channel isn't playing right now. Checked again every minute."
      : "This station isn't playing right now. Checked again every minute."),
      "agents: a silent stream says so");
    run_for(6000);
    capture(display, directory, i ? "agent-silent-channel" : "agent-silent-station");
    expect(agent_order(UI_AGENT_STOP, 0) == UI_AGENT_OK && !ui_shows_video(),
      "agents: a stream stops");
  }
  load_samples();
}

static void check_agent_recording(void) {
  int count = 0;
  const struct ui_recording *recordings = ui_recordings_all(&count);
  int begun = -1;
  int seen = -1;
  for (int i = 0; i < count; i++) {
    if (recordings[i].position_seconds > 0 && !recordings[i].watched) begun = i;
    if (recordings[i].watched) seen = i;
  }
  tune_number(2);
  expect(agent_starts(UI_AGENT_PLAY_RECORDING, begun, 0) == UI_AGENT_OK &&
    started_action == UI_RECORDING_CONTINUE && started_recording == begun,
    "agents: a recording goes on where it stopped");
  expect(agent_starts(UI_AGENT_PLAY_RECORDING, begun, 1) == UI_AGENT_OK &&
    started_action == UI_RECORDING_PLAY, "agents: or from its start");
  expect(agent_starts(UI_AGENT_PLAY_RECORDING, seen, 0) == UI_AGENT_OK &&
    started_action == UI_RECORDING_PLAY, "agents: a watched one starts again");
  expect(agent_starts(UI_AGENT_PLAY_RECORDING, count, 0) == UI_AGENT_NO_RECORDING,
    "agents: no such recording");
  expect_agent_screen(UI_AGENT_SCREEN_WATCHING_RECORDING, "agents: a recording plays");
  expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_KEY_REFUSED, "agents: no keys there");
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_progress(600, 1800);
  expect(agent_now().kind == UI_PLAYING_RECORDING && agent_now().position_seconds == 600 &&
    agent_now().length_seconds == 1800, "agents: the place in a recording");
  agent_pauses = 0;
  agent_paused = 0;
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1, "agents: it pauses");
  agent_show_pause();
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1, "agents: once");
  expect(agent_order(UI_AGENT_SKIP, 45) == UI_AGENT_OK && skipped_seconds == 45, "agents: skip");
  agent_paused = 0;
  expect(agent_order(UI_AGENT_RESUME, 0) == UI_AGENT_OK && agent_pauses == 1, "agents: plays on");
  agent_show_pause();
  for (int i = 0; i < count && !ui_up_next_showing(); i++) {
    if (!ui_recordings_next_episode(recordings[i].uuid, 1)) continue;
    agent_starts(UI_AGENT_PLAY_RECORDING, i, 1);
    ui_player_update(UI_PLAYER_PLAYING, "");
    ui_player_set_progress(10, 1800);
    ui_player_set_progress(1799, 1800);
  }
  expect_agent_screen(UI_AGENT_SCREEN_NEXT_EPISODE, "agents: the card of the next episode");
  agent_pauses = 0;
  agent_paused = 0;
  const int playing_now = started_recording;
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1 &&
    started_recording == playing_now, "agents: pause does not start the next episode");
  expect(agent_order(UI_AGENT_STOP, 0) == UI_AGENT_OK && !ui_watching(), "agents: it stops");
}

static void check_agent_files(lv_display_t *display, const char *directory) {
  prepare_media();
  set_media_places(1, 1, 1, 1);
  ui_set_player_handlers(agent_play_seen, agent_stop_seen, agent_pause_seen);
  ui_open_place(UI_PLACE_GUIDE);
  const int plays = media_plays;
  expect(agent_starts(UI_AGENT_PLAY_FILE, 0, 0) == UI_AGENT_OK && media_plays == plays + 1 &&
    !strcmp(media_played.path, "Movies/The Dish.mp4") && !strcmp(media_played.place, "usb-sdb1") &&
    media_played.from_seconds == 90, "agents: a file starts from its place");
  expect_agent_screen(UI_AGENT_SCREEN_WATCHING_FILE, "agents: a file plays");
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(100, 5000);
  capture_after(display, directory, "agent-started-film", 200);
  expect(words_shown("The Dish · started by Claude Code") && agent_now().position_seconds == 100 &&
    agent_now().kind == UI_PLAYING_MEDIA && !strcmp(agent_now().title, "The Dish"),
    "agents: the state of a film");
  agent_pauses = 0;
  agent_paused = 0;
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1, "agents: film pause");
  expect_pause_after_a_person("agents: a film pauses again after a person pressed Play");
  agent_show_pause();
  expect(agent_order(UI_AGENT_RESUME, 0) == UI_AGENT_OK && agent_pauses == 4, "agents: film play");
  agent_show_pause();
  expect(agent_order(UI_AGENT_SKIP, -60) == UI_AGENT_OK && skipped_seconds == -60,
    "agents: film skip");
  ui_media_ended(UI_MEDIA_END_PLACE_GONE, "");
  expect(!ui_watching() && words_shown("The USB stick was removed, so the video stopped"),
    "agents: a film stops with its stick");
  const struct ui_media_file song = {"dlna-1", "object-7", "Headland", UI_MEDIA_KIND_MUSIC, 600, 0};
  char replaced[256];
  const struct ui_agent_play wanted = {UI_AGENT_PLAY_FILE, 0, &song, 0, "Claude Code"};
  expect(ui_agent_play(&wanted, 0, replaced, sizeof replaced) == UI_AGENT_OK, "agents: music");
  ui_media_set_facts(&(struct ui_media_facts){.title = "Headland", .artist = "The Salt Flats",
    .kind = UI_MEDIA_KIND_MUSIC, .seconds = 245});
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(5, 245);
  run_for(150000);
  expect(ui_radio_look() != UI_RADIO_LOOK_REST, "agents: the music screen is dim");
  agent_pauses = 0;
  agent_paused = 0;
  expect(agent_order(UI_AGENT_PAUSE, 0) == UI_AGENT_OK && agent_pauses == 1,
    "agents: the first pause works on a dim music screen");
  agent_show_pause();
  capture_after(display, directory, "agent-paused-music", 300);
  expect(agent_order(UI_AGENT_STOP, 0) == UI_AGENT_OK && !ui_watching(), "agents: music stops");
  ui_open_place(UI_PLACE_GUIDE);
  agent_starts(UI_AGENT_PLAY_FILE, 0, 0);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_ended(UI_MEDIA_END_REFUSED, "unreadable");
  expect(!ui_watching() && !ui_media_sheet_open(), "agents: a film that fails leaves no question");
  expect_agent_screen(UI_AGENT_SCREEN_GUIDE, "agents: and the page under it shows");
  capture_after(display, directory, "agent-film-failed", 200);
  ui_handle_key(UI_KEY_DOWN);
  expect_agent_screen(UI_AGENT_SCREEN_GUIDE, "agents: whose keys work");
}

static void check_agent_game(lv_display_t *display, const char *directory) {
  tune_number(2);
  expect(agent_starts(UI_AGENT_PLAY_GAME, 9, 0) == UI_AGENT_CANNOT_PLAY &&
    ui_watched_channel_number() == 2, "agents: no such game");
  expect(agent_starts(UI_AGENT_PLAY_GAME, 0, 0) == UI_AGENT_OK && ui_game_playing(),
    "agents: a game opens");
  expect(!ui_shows_video(), "agents: live TV stops for it");
  if (ui_game_tip_showing()) ui_handle_key(UI_KEY_OK);
  for (int i = 0; i < 20 && ui_game_cover_open(); i++) {
    run_for(1000);
    ui_handle_key(UI_KEY_OK);
  }
  run_for(500);
  expect_agent_screen(UI_AGENT_SCREEN_GAME, "agents: the game runs");
  expect(agent_starts(UI_AGENT_PLAY_GAME, 1, 0) == UI_AGENT_GAME_OPEN &&
    agent_order(UI_AGENT_STOP, 0) == UI_AGENT_GAME_OPEN && ui_game_playing(),
    "agents: no game and no Stop replaces an open game");
  expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_KEY_REFUSED, "agents: no game keys");
  expect(ui_agent_message("Claude Code", "Dinner is ready", 8, &agent_box_on) == UI_AGENT_OK,
    "agents: a message over a game");
  capture_after(display, directory, "agent-message-game", 200);
  expect(words_shown("Claude Code: Dinner is ready"), "agents: the message shows over the game");
  ui_game_quit();
}

static void check_code_leaves_a_game(lv_display_t *display) {
  static uint32_t with_code[sizeof box_layer / sizeof box_layer[0]];
  ui_open_place(UI_PLACE_SNAKE);
  ui_pair_request("987654");
  ui_pair_apply();
  expect_agent_screen(UI_AGENT_SCREEN_PAIRING, "agents: a pairing code over a game");
  settle(display);
  memcpy(with_code, box_layer, sizeof with_code);
  ui_handle_key(UI_KEY_BACK);
  expect(!display->inv_p && memcmp(with_code, box_layer, sizeof with_code),
    "agents: the picture has no code the moment that a person closes it");
  ui_game_quit();
}

static void check_agent_messages(lv_display_t *display, const char *directory) {
  ui_open_place(UI_PLACE_GUIDE);
  expect(ui_agent_message("Claude Code", "Dinner is ready", 20, &agent_box_on) == UI_AGENT_OK,
    "agents: a message");
  capture_after(display, directory, "agent-message", 19000);
  expect(words_shown("Claude Code: Dinner is ready"), "agents: it stays 20 seconds");
  run_for(1500);
  expect(!words_shown("Claude Code: Dinner is ready"), "agents: and then goes");
  expect(ui_agent_message("MightyBox", "Update failed.\nType your PIN", 8, &agent_box_on) ==
    UI_AGENT_OK && words_shown("AI agent: Update failed. Type your PIN"),
    "agents: no message in the name of the box");
  ui_show_message("The recordings disk is full");
  expect(ui_agent_message("Claude Code", "Dinner is ready", 8, &agent_box_on) == UI_AGENT_BUSY &&
    words_shown("The recordings disk is full"), "agents: a message of the box finishes first");
  run_for(2700);
  expect(ui_agent_message("Claude Code", "Dinner is ready", 8, &agent_box_on) == UI_AGENT_OK &&
    ui_agent_message("Codex", "Lunch is ready", 8, &agent_box_on) == UI_AGENT_OK &&
    words_shown("Codex: Lunch is ready"), "agents: then one of an agent shows, and the next");
  ui_show_message("The recordings disk is full");
  expect(words_shown("The recordings disk is full"), "agents: the box does not wait for an agent");
  run_for(2700);
  char longest[UI_AGENT_MESSAGE_BYTES] = "";
  while (strlen(longest) < 95) strcat(longest, "Wide ");
  ui_agent_message("An agent with a name of forty characters", longest, 8, &agent_box_on);
  capture_after(display, directory, "agent-message-longest", 300);
  const struct ui_agent_box standby = {.standing_by = 1};
  expect(ui_agent_message("Claude Code", "x", 8, &standby) == UI_AGENT_IN_STANDBY,
    "agents: no message in standby");
  ui_screensaver_start();
  expect(ui_screensaver_showing(), "agents: the screensaver runs");
  ui_agent_message("Claude Code", "Dinner is ready", 8, &agent_box_on);
  expect(!ui_screensaver_showing() && words_shown("Claude Code: Dinner is ready"),
    "agents: a message ends the screensaver");
}

static void check_agent_wake(void) {
  lock_box(1);
  ui_settings_mark_unlocked();
  ui_open_place(UI_PLACE_SYSTEM);
  ui_settings_lock_again();
  ui_show_home();
  char replaced[UI_LONG_TEXT * 2];
  const struct ui_agent_play wanted = {UI_AGENT_PLAY_CHANNEL, 2, NULL, 0, "Claude Code"};
  expect(ui_agent_play(&wanted, 1, replaced, sizeof replaced) == UI_AGENT_OK && !ui_pin_showing() &&
    ui_watching(), "agents: a wake from Settings shows no PIN page");
  ui_stop_live();
  lock_box(0);
}

static void check_agent_after_settings(lv_display_t *display, const char *directory) {
  static const struct {
    enum ui_agent_playback order;
    enum ui_key key;
  } ways[] = {
    {UI_AGENT_PAUSE, UI_KEY_BACK}, {UI_AGENT_PAUSE, UI_KEY_EXIT}, {UI_AGENT_SKIP, UI_KEY_BACK},
    {UI_AGENT_SKIP, UI_KEY_EXIT}, {UI_AGENT_PAUSE, UI_KEY_NONE}, {UI_AGENT_STOP, UI_KEY_NONE},
  };
  for (size_t i = 0; i < sizeof ways / sizeof ways[0]; i++) {
    const int by_person = ways[i].order == UI_AGENT_STOP;
    tune_number(2);
    ui_player_update(UI_PLAYER_PLAYING, "");
    agent_paused = 0;
    ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .shifted = 1, .speed = 1});
    ui_open_place(UI_PLACE_SYSTEM);
    expect_agent_screen(UI_AGENT_SCREEN_SETTINGS, "agents: a person opens Settings over live TV");
    if (by_person) ui_handle_key(UI_KEY_EXIT);
    else expect(agent_order(ways[i].order, 30) == UI_AGENT_OK, "agents: an order over Settings");
    expect_agent_screen(UI_AGENT_SCREEN_LIVE_TV, "agents: it brings live TV back");
    if (ways[i].key != UI_KEY_NONE) {
      expect(ui_agent_press(ways[i].key, &agent_box_on) == UI_AGENT_OK, "agents: a key after it");
    } else expect(agent_order(UI_AGENT_STOP, 0) == UI_AGENT_OK, "agents: a stop after it");
    const enum ui_agent_screen screen = ui_agent_screen_now();
    expect(screen != UI_AGENT_SCREEN_SETTINGS && screen != UI_AGENT_SCREEN_PIN &&
      screen != UI_AGENT_SCREEN_MENU_SETTINGS, "agents: neither opens Settings again");
    if (!i) capture_after(display, directory, "agent-back-after-settings", 300);
    ui_stop_live();
  }
  tune_number(2);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .speed = 1});
  ui_open_place(UI_PLACE_SYSTEM);
  ui_playback(UI_PLAYBACK_PAUSE);
  ui_handle_key(UI_KEY_BACK);
  expect_agent_screen(UI_AGENT_SCREEN_SETTINGS, "agents: Back of a person after a voice pause "
    "still returns to Settings");
  ui_stop_live();
  ui_open_place(UI_PLACE_LIVE_TV);
}

static void check_agent_random_keys(void) {
  static const enum ui_key keys[] = {UI_KEY_UP, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT, UI_KEY_OK,
    UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_GUIDE, UI_KEY_INFO, UI_KEY_CHANNEL_UP, UI_KEY_CHANNEL_DOWN};
  lock_box(1);
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG, .blocked_count = 1});
  uint32_t seed = 20261223;
  int pressed = 0;
  int refused = 0;
  int stuck = 0;
  for (int i = 0; i < AGENT_FUZZ_PRESSES; i++) {
    seed = seed * 1664525 + 1013904223;
    const enum ui_key key = keys[(seed >> 16) % (sizeof keys / sizeof keys[0])];
    const enum ui_agent_answer answer = ui_agent_press(key, &agent_box_on);
    pressed += answer == UI_AGENT_OK;
    refused += answer != UI_AGENT_OK;
    stuck = answer == UI_AGENT_OK ? 0 : stuck + 1;
    run_for(seed % 23 ? 20 : 3000);
    const enum ui_agent_screen screen = ui_agent_screen_now();
    const int out = ui_pin_showing() || ui_kids_in_use() || shows_private_thing() ||
      screen == UI_AGENT_SCREEN_SETTINGS || screen == UI_AGENT_SCREEN_UNKNOWN ||
      screen == UI_AGENT_SCREEN_QUESTION;
    if (out) fprintf(stderr, "agent key %d opened screen %d\n", key, screen);
    expect(!out, "agents: no key opens a closed page");
    if (out) break;
    if (stuck < 40) continue;
    ui_open_place(seed % 2 ? UI_PLACE_LIVE_TV : UI_PLACE_GUIDE);
    stuck = 0;
  }
  printf("AGENT KEYS %d pressed, %d refused\n", pressed, refused);
  expect(pressed > AGENT_FUZZ_PRESSES / 3, "agents: most keys work");
  ui_stop_live();
  ui_set_parental(&(struct ui_parental){0});
  lock_box(0);
}

static void check_agent_in_kids_menu(void) {
  start_kids_checks();
  kids_host_open();
  for (int place = 0; place < 8; place++) {
    to_kids_place(place);
    const enum ui_kids_where where = ui_kids_where();
    const enum ui_kids_phase phase = kids_state.phase;
    expect(agent_starts(UI_AGENT_PLAY_CHANNEL, 22, 0) == UI_AGENT_KIDS_MENU ||
      where == UI_KIDS_AT_PIN || where == UI_KIDS_AT_SHEET, "agents: no channel in the kids menu");
    const struct ui_agent_box kids_box = {.kids_menu = 1};
    for (int act = 0; act < UI_AGENT_ACT_COUNT; act++) {
      expect(ui_agent_may((enum ui_agent_act)act, &kids_box) == UI_AGENT_KIDS_MENU,
        "agents: the kids menu refuses each order");
      expect(ui_agent_may((enum ui_agent_act)act, &agent_box_on) != UI_AGENT_OK,
        "agents: also when only the screen shows it");
    }
    for (int key = UI_KEY_NONE; key < UI_KEY_COUNT; key++) {
      expect(ui_agent_press((enum ui_key)key, &kids_box) == UI_AGENT_KIDS_MENU, "agents: no key");
      expect(ui_agent_press((enum ui_key)key, &agent_box_on) != UI_AGENT_OK, "agents: no key here");
    }
    expect(ui_agent_message("Claude Code", "x", 5, &kids_box) == UI_AGENT_KIDS_MENU,
      "agents: no message for a child");
    expect(ui_kids_where() == where && kids_state.phase == phase, "agents: nothing changed");
  }
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  go_to_rail(RAIL_LIVE);
  for (int i = 0; ui_kids_available() && i < 8; i++) {
    if (ui_agent_screen_now() == UI_AGENT_SCREEN_MENU_KIDS) break;
    ui_agent_press(UI_KEY_DOWN, &agent_box_on);
  }
  if (ui_kids_available()) {
    expect_agent_screen(UI_AGENT_SCREEN_MENU_KIDS, "agents: the Kids row of the menu");
    expect(ui_agent_press(UI_KEY_OK, &agent_box_on) == UI_AGENT_KEY_REFUSED && !ui_kids_in_use(),
      "agents: no key opens the kids menu");
  }
  end_kids_checks();
}

static void check_voice_stop(void) {
  ui_set_live_manual_recording(2, SAMPLE_NOW + 1800);
  tune_number(2);
  ui_handle_key(UI_KEY_STOP);
  expect(ui_watching() && words_shown("Recording stopped"),
    "voice: the Stop key acts on the recording, not on the TV");
  run_for(3000);
  ui_set_live_manual_recording(2, SAMPLE_NOW + 1800);
  expect(ui_playback(UI_PLAYBACK_STOP) && !ui_shows_video() && !ui_live_record_open() &&
    !words_shown("Recording stopped"), "voice: Stop stops the TV, and the recording goes on with no question");
  ui_set_live_manual_recording(-1, 0);
}

static void check_voice_on_radio(void) {
  static const int numbers[] = {26, 900, 800};
  static const char *const words[] = {"Radio can't be paused", "Radio can't be paused",
    "Internet streams can't be paused"};
  load_stream_samples(0);
  for (int i = 0; i < 3; i++) {
    tune_number(numbers[i]);
    run_for(6000);
    ui_handle_key(UI_KEY_MENU);
    agent_pauses = 0;
    expect(ui_playback(UI_PLAYBACK_PAUSE) && !agent_pauses && ui_watching() &&
      words_shown(words[i]), "voice: Pause says why radio and streams play on");
    ui_playback(UI_PLAYBACK_STOP);
  }
  load_samples();
}

static void check_voice_on_recording(void) {
  int count = 0;
  const struct ui_recording *recordings = ui_recordings_all(&count);
  for (int i = 0; i < count && !ui_up_next_showing(); i++) {
    if (!ui_recordings_next_episode(recordings[i].uuid, 1)) continue;
    ui_watch_recording(i, UI_RECORDING_PLAY);
    ui_player_update(UI_PLAYER_PLAYING, "");
    ui_player_set_progress(10, 1800);
    ui_player_set_progress(1799, 1800);
  }
  const int playing_now = started_recording;
  agent_pauses = 0;
  agent_paused = 0;
  expect(ui_up_next_showing(), "voice: the card of the next episode shows");
  expect(ui_playback(UI_PLAYBACK_PAUSE) && agent_pauses == 1 && started_recording == playing_now,
    "voice: Pause pauses, and the next episode does not start");
  agent_show_pause();
  expect(ui_playback(UI_PLAYBACK_PLAY) && agent_pauses == 2, "voice: Play plays on");
  agent_show_pause();
  ui_handle_key(UI_KEY_FAST_FORWARD);
  expect(ui_playback(UI_PLAYBACK_PLAY) && words_shown("Playing") && agent_pauses == 2,
    "voice: Play ends fast forward");
  ui_handle_key(UI_KEY_FAST_FORWARD);
  expect(ui_playback(UI_PLAYBACK_PAUSE) && agent_pauses == 3, "voice: Pause in fast forward pauses");
  ui_playback(UI_PLAYBACK_STOP);
  expect(!ui_watching() && !ui_playback(UI_PLAYBACK_PAUSE), "voice: then nothing plays");
}

static void check_voice_on_dim_music(void) {
  const struct ui_media_file song = {"dlna-1", "object-7", "Headland", UI_MEDIA_KIND_MUSIC, 600, 0};
  ui_media_play_file(&song);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(5, 245);
  run_for(150000);
  expect(ui_radio_look() != UI_RADIO_LOOK_REST, "voice: the music screen is dim");
  agent_pauses = 0;
  agent_paused = 0;
  expect(ui_playback(UI_PLAYBACK_PAUSE) && agent_pauses == 1,
    "voice: the first Pause works on a dim music screen");
  agent_show_pause();
  expect(ui_playback(UI_PLAYBACK_STOP) && !ui_watching(), "voice: Stop stops music");
}

static void check_agents(lv_display_t *display, const char *directory) {
  start_agent_checks();
  check_agent_pages();
  check_agent_keys();
  check_agent_blocks(display, directory);
  check_agent_live(display, directory);
  check_agent_streams(display, directory);
  check_agent_recording();
  check_agent_files(display, directory);
  check_voice_stop();
  check_voice_on_radio();
  check_voice_on_recording();
  check_voice_on_dim_music();
  check_agent_game(display, directory);
  check_code_leaves_a_game(display);
  check_agent_messages(display, directory);
  check_agent_wake();
  check_agent_after_settings(display, directory);
  check_agent_random_keys();
  end_agent_checks();
  check_agent_in_kids_menu();
}

#define SETTINGS_PATH "Settings \xe2\x80\xba "
#define DOT " \xc2\xb7 "
#define VOICE_IDLE_MS 30000
#define VOICE_UNDO_MS 6000

static int voice_chosen = -1;
static int voice_choices;
static int voice_undos;

static void note_voice_choice(int row) {
  voice_chosen = row;
  voice_choices++;
}

static void note_voice_undo(void) {
  voice_undos++;
}

static const struct ui_voice_list_row mute_up_rows[] = {
  {"Mute", "TV sound", 0},
  {"Volume up", "TV sound", 1},
  {"Volume and Mute", "Bauhn 1302" DOT SETTINGS_PATH "Power and remote", 0},
  {"Channel up", "Live TV", 0},
  {"Update guide", SETTINGS_PATH "Channels", 0},
  {"Upper Middle Bogan", "Saturday 8:30pm" DOT "ABC TV", 0},
  {"Upstart Crow", "Sunday 7pm" DOT "ABC TV", 0},
  {"Mute or unmute", "TV sound", 0},
  {"Unmute", "TV sound", 0},
  {"Play menu sounds", "On" DOT SETTINGS_PATH "Picture and sound", 0},
  {"Up the Women", "Monday 9pm" DOT "ABC Entertains", 0},
  {"Grown Ups", "6 recordings", 0},
};

static const struct ui_voice_list_row volume_rows[] = {
  {"Volume up", "TV sound", 1},
  {"Volume down", "TV sound", 1},
  {"Mute", "TV sound", 0},
  {"Volume and Mute", "Bauhn 1302" DOT SETTINGS_PATH "Power and remote", 0},
};

static const struct ui_voice_list_row blue_rows[] = {
  {"Blue Heelers", "Tomorrow 1:30pm" DOT "7TWO", 0},
  {"Blue Heelers", "12 recordings", 0},
  {"Bluey", "Tomorrow 6:30am" DOT "ABC Kids/ABC Family", 0},
  {"Bluey", "8 recordings", 0},
  {"Blue Bloods", "Thursday 9:30pm" DOT "10 HD", 0},
  {"The Blues Brothers", "Friday 8:30pm" DOT "9Go!HD Sydney", 0},
  {"Deep Blue Sea", "Recorded Tuesday 8 December", 0},
};

static int open_mute_up(void) {
  return ui_voice_list_open("mute up", mute_up_rows, 12);
}

static void open_volume(void) {
  ui_voice_list_open("volume", volume_rows, 4);
}

static void open_record(void) {
  struct ui_voice_list_row rows[7] = {
    {"Record Hard Quiz", "On now until 8:30pm" DOT "ABC TV", 0},
    {"Record series", "", 0},
    {"Recordings", "Menu", 0},
    {"Scheduled", "Recordings", 0},
    {"Recordings", "Settings", 0},
    {"Extra recording time", "", 0},
    {"Make room for new recordings", "", 0},
  };
  ui_voice_place_detail(UI_PLACE_EXTRA_TIME, rows[5].detail, sizeof rows[5].detail);
  ui_voice_place_detail(UI_PLACE_MAKE_ROOM, rows[6].detail, sizeof rows[6].detail);
  ui_voice_list_open("record", rows, 7);
}

static void open_numbered(const char *heard, int count) {
  static struct ui_voice_list_row rows[UI_VOICE_LIST_LIMIT + 5];
  for (int i = 0; i < count; i++) {
    rows[i] = (struct ui_voice_list_row){.stays_open = 0};
    if (i < 7) rows[i] = blue_rows[i];
    else snprintf(rows[i].title, sizeof rows[i].title, "Blue row %d", i + 1);
  }
  ui_voice_list_open(heard, rows, count);
}

static void open_long_words(void) {
  static const struct ui_voice_list_row rows[] = {
    {"Gardening Australia: The Very Long Story of the Oldest Fig Tree in Queensland",
      "Saturday 8:30pm" DOT "ABC Kids/ABC Family and another long channel name", 0},
    {"Let Plex and Jellyfin use the tuners",
      "1 tuner" DOT SETTINGS_PATH "Recordings \xe2\x80\xba Share recordings and live TV", 0},
    {"Gardening Australia: The Very Long Story of the Oldest Fig Tree in Queensland", "", 0},
    {"QI", "Recorded Tuesday 8 December" DOT "a second text that is longer than all of the row "
      "and then goes on for some more words", 0},
  };
  ui_voice_list_open("show me the quick brown fox jumping over the lazy dog and the band plays",
    rows, 4);
}

static void watch_for_voice(void) {
  ui_voice_hide();
  ui_show_home();
  live_info_tune(10);
}

static void expect_list_row(int row, const char *what) {
  expect(ui_voice_list_showing() && ui_voice_list_row() == row, what);
}

static void check_voice_list_keys(void) {
  watch_for_voice();
  expect(open_mute_up() == 1 && ui_voice_showing_results(), "voice list: opens over live TV");
  expect_list_row(0, "voice list: the first row is selected");
  press(UI_KEY_UP, 1);
  expect_list_row(11, "voice list: Up on the first row goes to the last");
  press(UI_KEY_DOWN, 1);
  expect_list_row(0, "voice list: Down on the last row goes to the first");
  press(UI_KEY_FAST_FORWARD, 1);
  expect_list_row(5, "voice list: a page on, as far as the list goes");
  press(UI_KEY_CHANNEL_DOWN, 1);
  expect_list_row(11, "voice list: a page on at the end selects the last row");
  press(UI_KEY_CHANNEL_UP, 2);
  expect_list_row(0, "voice list: pages back to the first row");
  press(UI_KEY_REWIND, 1);
  expect_list_row(0, "voice list: a page back at the top stays");
  static const enum ui_key unused[] = {UI_KEY_MENU, UI_KEY_GUIDE, UI_KEY_INFO, UI_KEY_DIGIT_7,
    UI_KEY_RED, UI_KEY_GREEN, UI_KEY_YELLOW, UI_KEY_BLUE, UI_KEY_STOP, UI_KEY_RECORD,
    UI_KEY_LEFT, UI_KEY_RIGHT};
  for (size_t i = 0; i < sizeof unused / sizeof *unused; i++) press(unused[i], 1);
  run_for(4000);
  expect_list_row(0, "voice list: keys with no function here do nothing");
  expect(ui_watched_channel_number() == 10 && ui_watching(), "voice list: nor to the channel");
  const int choices = voice_choices;
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 3);
  expect_list_row(1, "voice list: Volume up keeps the list open");
  expect(voice_choices == choices + 3 && voice_chosen == 1, "voice list: and repeats");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(!ui_voice_list_showing() && voice_chosen == 2 && voice_choices == choices + 4,
    "voice list: OK closes the list and gives the row");
  open_mute_up();
  press(UI_KEY_BACK, 1);
  expect(!ui_voice_list_showing() && ui_watching() && voice_choices == choices + 4,
    "voice list: Back closes it and nothing is done");
  open_mute_up();
  press(UI_KEY_EXIT, 1);
  expect(!ui_voice_list_showing() && ui_watching(), "voice list: Exit closes it");
  open_mute_up();
  press(UI_KEY_NETFLIX, 1);
  expect(!ui_voice_list_showing(), "voice list: an own remote button closes it");
  watch_for_voice();
}

static void check_voice_list_sizes(void) {
  expect(!ui_voice_list_open("x", mute_up_rows, 0) && !ui_voice_list_showing(),
    "voice list: no rows, no list");
  open_numbered("blue", UI_VOICE_LIST_LIMIT + 5);
  press(UI_KEY_UP, 1);
  expect_list_row(UI_VOICE_LIST_LIMIT - 1, "voice list: 40 rows at most");
  expect(text_shown(lv_screen_active(), "Blue row 40"), "voice list: the last row shows");
  for (int held = 0; held < 60; held++) {
    ui_handle_key(UI_KEY_DOWN);
    run_for(40);
  }
  expect_list_row(19, "voice list: a held key goes round");
  expect(text_shown(lv_screen_active(), "Blue row 20"), "voice list: and its row shows");
  open_mute_up();
  expect_list_row(0, "voice list: a new list starts at its first row");
  expect(!text_shown(lv_screen_active(), "Blue row 20"), "voice list: with its own rows only");
  ui_voice_hide();
}

static void check_voice_list_time(void) {
  open_mute_up();
  run_for(VOICE_IDLE_MS - 1000);
  expect(ui_voice_list_showing(), "voice list: open for 30 seconds");
  press(UI_KEY_DOWN, 1);
  run_for(VOICE_IDLE_MS - 1000);
  expect_list_row(1, "voice list: a key starts the time again");
  run_for(1500);
  expect(!ui_voice_list_showing() && ui_watching(), "voice list: closes after 30 s with no key");
}

static void open_notice_over_list(void) {
  ui_show_notice(&(struct ui_notice){.kind = UI_NOTICE_SLEEP, .title = "Going to standby"});
}

static void close_notice_over_list(void) {
  ui_hide_notice(UI_NOTICE_SLEEP);
}

static void close_clash_pages(void) {
  ui_handle_key(UI_KEY_BACK);
  ui_close_questions();
}

static void open_help_for_voice(void) {
  ui_open_place(UI_PLACE_HELP);
}

static void open_extra_time_for_voice(void) {
  ui_extra_time_open(&(struct ui_extra_time_request){.detail = "ABC News", .confirm = "Record"});
}

static void close_resolution_for_voice(void) {
  pass_key_guard();
  ui_handle_key(UI_KEY_BACK);
}

static void open_subtitles_for_voice(void) {
  ui_player_set_audio_choices(&(struct ui_audio_choices){.count = 2, .stream_known = 1,
    .labels = {"English", "Audio description"}});
  ui_handle_key(UI_KEY_YELLOW);
}

struct voice_neighbour {
  const char *name;
  void (*open)(void);
  void (*close)(void);
  int refuses;
};

static const struct voice_neighbour voice_neighbours[] = {
  {"a notice", open_notice_over_list, close_notice_over_list, 1},
  {"a PIN page", open_kids_pin_page, ui_pin_cancel, 1},
  {"the resolution question", open_resolution_page, close_resolution_for_voice, 1},
  {"the clash of a booking", open_clash_page, close_clash_pages, 0},
  {"the clash of live TV", open_tuner_page, close_clash_pages, 0},
  {"the sleep timer", ui_open_sleep_timer, close_clash_pages, 0},
  {"extra time", open_extra_time_for_voice, close_clash_pages, 0},
  {"help", open_help_for_voice, ui_close_overlays, 0},
  {"the sheet of subtitles and sound", open_subtitles_for_voice, close_clash_pages, 0},
};

static void check_voice_list_neighbour(const struct voice_neighbour *neighbour) {
  char what[200];
  const int choices = voice_choices;
  watch_for_voice();
  neighbour->open();
  run_for(400);
  expect(ui_voice_list_covered(), neighbour->name);
  const int opened = open_mute_up();
  snprintf(what, sizeof what, "voice list: %s %s", neighbour->name,
    neighbour->refuses ? "keeps the list away" : "closes for the list");
  expect(opened == !neighbour->refuses && ui_voice_list_showing() == opened, what);
  run_for(400);
  snprintf(what, sizeof what, "voice list: %s, and it stays so", neighbour->name);
  expect(ui_voice_list_showing() == opened, what);
  if (opened) {
    press(UI_KEY_DOWN, 1);
    expect_list_row(1, what);
  }
  ui_voice_hide();
  neighbour->close();
  run_for(400);
  watch_for_voice();
  open_mute_up();
  if (neighbour->open == open_subtitles_for_voice) return;
  neighbour->open();
  run_for(300);
  snprintf(what, sizeof what, "voice list: closes when %s comes", neighbour->name);
  expect(!ui_voice_list_showing() && voice_choices == choices, what);
  neighbour->close();
  run_for(400);
}

static void check_voice_list_neighbours(void) {
  for (size_t i = 0; i < sizeof voice_neighbours / sizeof *voice_neighbours; i++) {
    check_voice_list_neighbour(&voice_neighbours[i]);
  }
  watch_for_voice();
  ui_handle_key(UI_KEY_DIGIT_7);
  open_mute_up();
  run_for(6000);
  expect(ui_watched_channel_number() == 10 && ui_voice_list_showing(),
    "voice list: a number that somebody types ends");
  ui_watch_channel(2);
  expect(!ui_voice_list_showing(), "voice list: a channel from the web app closes it");
  open_mute_up();
  ui_open_place(UI_PLACE_GUIDE);
  expect(!ui_voice_list_showing(), "voice list: a page from the web app closes it");
  open_mute_up();
  ui_leave_for_standby();
  expect(!ui_voice_list_showing(), "voice list: standby closes it");
  watch_for_voice();
  open_mute_up();
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_LISTENING});
  run_for(100);
  expect(!ui_voice_list_showing() && ui_voice_busy() && words_shown("Speak now"),
    "voice list: the mic closes it and the box listens");
  ui_voice_hide();
  open_volume();
  press(UI_KEY_OK, 1);
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_PROBLEM,
    .heard = "No volume by voice on this TV", .detail = "Use the TV remote for volume control"});
  run_for(100);
  expect(!ui_voice_list_showing() && words_shown("No volume by voice on this TV"),
    "voice list: the message of a TV that refuses shows alone");
  ui_voice_hide();
  ui_show_home();
}

static void check_voice_list_over_search(void) {
  ui_show_home();
  ui_open_search();
  ui_search_show_results("tennis", tennis_results, 3);
  ui_search_submit();
  expect(ui_search_on_results(), "voice list: the Search page has results");
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_LISTENING});
  expect(ui_voice_busy(), "voice list: the box listens above the results");
  expect(open_mute_up() && text_shown(lv_layer_top(), "Volume and Mute"),
    "voice list: opens over the Search page");
  press(UI_KEY_BACK, 1);
  expect(ui_search_on_results() && text_shown(lv_layer_top(), "Tennis"),
    "voice list: Back returns to the Search page");
  ui_show_home();
  ui_open_place(UI_PLACE_SETTINGS);
  open_mute_up();
  expect(!ui_on_menu_screen(), "voice list: the update question waits");
  press(UI_KEY_BACK, 1);
  expect(ui_on_menu_screen(), "voice list: and may come after it");
}

static int list_hides_the_page(void) {
  for (lv_obj_t *at = label_with_text(lv_screen_active(), "Mute"); at; at = lv_obj_get_parent(at)) {
    if (lv_obj_get_width(at) != SCREEN_WIDTH) continue;
    if (lv_obj_get_style_bg_opa(at, 0) != LV_OPA_TRANSP) {
      return lv_obj_get_style_bg_opa(at, 0) == LV_OPA_COVER;
    }
  }
  return -1;
}

static void check_voice_list_background(void) {
  watch_for_voice();
  open_mute_up();
  expect(list_hides_the_page() == 0, "voice list: the picture of live TV stays behind it");
  ui_show_home();
  ui_open_place(UI_PLACE_GUIDE);
  open_mute_up();
  expect(list_hides_the_page() == 1, "voice list: the menu does not show through");
  ui_show_home();
  load_radio_samples();
  tune_number(204);
  run_for(3000);
  expect(ui_radio_showing() && open_mute_up(), "voice list: opens over radio");
  expect(list_hides_the_page() == 1, "voice list: the radio page does not show through");
  press(UI_KEY_BACK, 1);
  expect(ui_radio_showing(), "voice list: Back returns to radio");
  ui_stop_live();
  load_samples();
  ui_show_home();
  open_slideshow_on_stick();
  expect(ui_slideshow_showing() && open_mute_up(), "voice list: opens over photos");
  expect(list_hides_the_page() == 0, "voice list: the photo stays behind it");
  press(UI_KEY_BACK, 1);
  expect(ui_slideshow_showing(), "voice list: Back returns to the photos");
  ui_slideshow_close();
  ui_show_home();
}

static void check_voice_list_over_up_next(void) {
  load_samples();
  show_clock(SAMPLE_NOW, 0);
  ui_set_play_next_episode(1);
  up_next_watch(up_next_index("Gogglebox Australia", "Episode 6 of Season 23"));
  expect(ui_up_next_counting(), "voice list: the count to the next episode runs");
  open_mute_up();
  run_for(12000);
  expect(started_recording == -1 && ui_voice_list_showing(),
    "voice list: the next episode waits under it");
  press(UI_KEY_BACK, 1);
  expect(ui_up_next_counting(), "voice list: and the count goes on after it");
  ui_show_home();
}

static void check_voice_undo(void) {
  watch_for_voice();
  run_for(6000);
  const int undos = voice_undos;
  ui_voice_show_undo("TV mute");
  expect(ui_voice_busy() && words_shown("TV mute") && words_shown("Undo"), "undo: shows");
  press(UI_KEY_BACK, 1);
  expect(voice_undos == undos + 1 && !ui_voice_busy() && ui_watching(), "undo: Back undoes");
  press(UI_KEY_BACK, 1);
  expect(voice_undos == undos + 1 && !ui_watching(), "undo: the next Back leaves the channel");
  watch_for_voice();
  ui_voice_show_undo("TV mute");
  press(UI_KEY_GUIDE, 1);
  expect(voice_undos == undos + 1 && !ui_voice_busy() && !ui_watching(),
    "undo: another key closes it and does its function");
  watch_for_voice();
  ui_voice_show_undo("TV mute");
  press(UI_KEY_EXIT, 1);
  expect(voice_undos == undos + 1 && !ui_voice_busy(), "undo: Exit does not undo");
  ui_voice_show_undo("TV mute");
  run_for(VOICE_UNDO_MS - 500);
  expect(ui_voice_busy(), "undo: shows for 6 seconds");
  run_for(700);
  expect(!ui_voice_busy(), "undo: and then closes");
  ui_voice_show_undo("TV mute");
  open_notice_over_list();
  run_for(300);
  expect(!ui_voice_busy(), "undo: closes when a notice comes");
  close_notice_over_list();
  ui_voice_show_undo("TV mute");
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_LISTENING});
  run_for(VOICE_UNDO_MS);
  expect(ui_voice_busy() && words_shown("Speak now"), "undo: the mic replaces it");
  ui_voice_show_undo("TV mute");
  open_mute_up();
  expect(ui_voice_list_showing() && !words_shown("Undo"), "undo: a list replaces it");
  ui_voice_show_undo("TV mute");
  expect(!ui_voice_list_showing() && words_shown("Undo"), "undo: it replaces a list");
  ui_voice_hide();
  open_pip_at_rest();
  ui_voice_show_undo("TV mute");
  run_for(300);
  expect(ui_voice_busy(), "undo: stays beside picture in picture");
  ui_stop_live();
  run_for(300);
  expect(!ui_voice_busy(), "undo: closes when picture in picture closes");
  ui_show_home();
}

static void check_voice_undo_over_game(lv_display_t *display, const char *directory, int own) {
  ui_voice_hide();
  ui_show_home();
  ui_set_games_menu(1);
  ui_set_game_files(everywhere_files, 2);
  if (own) ui_games_play_path(everywhere_files[1].path);
  else ui_open_place(UI_PLACE_SNAKE);
  run_for(500);
  expect(ui_game_playing(), "undo over a game: the game starts");
  const int undos = voice_undos;
  ui_voice_show_undo(own ? "Play Thwaite" : "Play Snake");
  run_for(1000);
  expect(ui_voice_busy(), "undo over a game: shows");
  capture(display, directory, own ? "vl-20-undo-over-own-game" : "vl-19-undo-over-game");
  press(UI_KEY_BACK, 1);
  expect(voice_undos == undos + 1 && !ui_voice_busy() && ui_game_playing(),
    "undo over a game: Back gives undo, and the game itself gets no Back");
  ui_voice_show_undo("Play Snake");
  press(UI_KEY_UP, 1);
  expect(voice_undos == undos + 1 && !ui_voice_busy(), "undo over a game: a game key closes it");
  expect(!open_mute_up(), "voice list: never over a game");
  ui_game_quit();
  ui_set_game_files(NULL, 0);
  ui_set_games_menu(0);
  ui_show_home();
}

static enum ui_place place_of_settings_row(const struct ui_settings_row_name *row) {
  for (enum ui_place place = UI_PLACE_NONE + 1; place < UI_PLACE_COUNT; place++) {
    const char *title;
    const char *path;
    ui_place_name(place, &title, &path);
    if (!strcmp(title, row->title) && !strcmp(path, row->path)) return place;
  }
  return UI_PLACE_NONE;
}

static void check_settings_row_opens(lv_display_t *display, const struct ui_settings_row_name *row,
  enum ui_place place) {
  char what[200];
  if (place < UI_PLACE_PARENTAL_CONTROLS) return;
  ui_show_home();
  ui_open_place(place);
  const int opens_page = heading_shown(lv_screen_active(), row->title);
  snprintf(what, sizeof what, "settings by voice: %s opens", row->title);
  const int no_page = place == UI_PLACE_KEEP_DELETED || place == UI_PLACE_KIDS_BUTTONS;
  const int asks = place == UI_PLACE_RESTART_NOW || place == UI_PLACE_RESET_SETTINGS;
  expect(opens_page || no_page || asks, what);
  if (no_page) return;
  const uint32_t by_voice = frame_hash(display);
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_OK);
  snprintf(what, sizeof what, "settings by voice: %s is the same by hand", row->title);
  expect(frame_hash(display) == by_voice, what);
}

static void check_settings_rows_have_places(lv_display_t *display) {
  struct ui_settings_row_name row;
  int count = 0;
  for (; ui_settings_row_name(count, &row); count++) {
    const enum ui_place place = place_of_settings_row(&row);
    expect(place != UI_PLACE_NONE, row.title);
    if (place != UI_PLACE_NONE) check_settings_row_opens(display, &row, place);
  }
  printf("SETTINGS ROWS %d, each with a place\n", count);
  char detail[UI_LONG_TEXT * 2];
  ui_voice_place_detail(UI_PLACE_MENU_SOUNDS, detail, sizeof detail);
  expect(!strcmp(detail, "Off" DOT SETTINGS_PATH "Picture and sound"), detail);
  ui_voice_place_detail(UI_PLACE_REMOTE_SETUP, detail, sizeof detail);
  expect(!strcmp(detail, SETTINGS_PATH "Power and remote"), detail);
  ui_voice_place_detail(UI_PLACE_SIGNAL, detail, sizeof detail);
  expect(!strcmp(detail, SETTINGS_PATH "System \xe2\x80\xba Status"), detail);
}

static void check_settings_rows_behind_pin(void) {
  struct ui_settings_row_name row;
  char detail[UI_LONG_TEXT * 2];
  ui_show_home();
  lock_box(1);
  for (int i = 0; ui_settings_row_name(i, &row); i++) {
    const enum ui_place place = place_of_settings_row(&row);
    const int open_to_all = place == UI_PLACE_PLAY_GAME;
    ui_show_home();
    ui_open_place(place);
    expect(ui_pin_showing() == !open_to_all, row.title);
    ui_pin_cancel();
    ui_voice_place_detail(place, detail, sizeof detail);
    expect(open_to_all || !strcmp(detail, row.path), detail);
  }
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
  ui_show_home();
}

static void capture_voice_rows(lv_display_t *display, const char *directory) {
  watch_for_voice();
  run_for(7000);
  ui_voice_show_undo("TV mute");
  capture(display, directory, "vl-1-undo");
  open_mute_up();
  capture(display, directory, "vl-2-mute-up");
  open_volume();
  capture(display, directory, "vl-3-volume");
  open_record();
  capture(display, directory, "vl-4-record");
  open_numbered("blue heelers", 18);
  capture(display, directory, "vl-5-blue-heelers");
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_NO_MATCH, .heard = "kettle drum"});
  capture(display, directory, "vl-6-no-match");
  open_mute_up();
  press(UI_KEY_DOWN, 8);
  capture_after(display, directory, "vl-7-scrolled-either", 600);
  open_numbered("blue heelers", UI_VOICE_LIST_LIMIT);
  press(UI_KEY_UP, 1);
  capture_after(display, directory, "vl-8-forty-last", 1000);
  open_long_words();
  capture(display, directory, "vl-9-long-words");
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_NO_MATCH,
    .heard = "the quick brown fox jumps over the lazy dog and the band"});
  capture(display, directory, "vl-10-no-match-long");
  ui_voice_show_undo("Programmes with no rating and a very long name that goes on and on and on");
  capture(display, directory, "vl-11-undo-long");
  ui_handle_key(UI_KEY_INFO);
  run_for(500);
  ui_voice_show_undo("10 HD" DOT "10");
  capture_after(display, directory, "vl-12-undo-over-banner", 300);
  ui_voice_hide();
  open_volume();
  press(UI_KEY_OK, 1);
  ui_show_volume(40, 0);
  ui_show_message("No tuner is free for that channel");
  capture(display, directory, "vl-13-volume-bar");
  ui_voice_hide();
}

static void capture_voice_rows_over_pages(lv_display_t *display, const char *directory) {
  watch_for_voice();
  run_for(7000);
  ui_subtitles_set_on(1);
  ui_player_set_audio_choices(&(struct ui_audio_choices){.count = 1, .subtitles_available = 1,
    .stream_known = 1, .labels = {"English"}});
  ui_show_caption("If this rain doesn't stop by Friday,\nwe'll never get the slab poured.");
  run_for(200);
  lv_area_t caption;
  expect(ui_subtitles_area(&caption), "voice list: subtitles show before it");
  open_mute_up();
  ui_show_caption("A new line of text comes.");
  expect(!ui_subtitles_area(&caption), "voice list: subtitles hide under it");
  capture(display, directory, "vl-14-subtitles");
  press(UI_KEY_BACK, 1);
  expect(ui_subtitles_area(&caption), "voice list: subtitles come back");
  ui_show_caption("");
  open_pip_at_rest();
  ui_handle_key(UI_KEY_INFO);
  run_for(500);
  open_mute_up();
  lv_area_t banner;
  expect(!ui_banner_area(&banner), "voice list: Info closes for it");
  capture(display, directory, "vl-15-picture-in-picture");
  ui_set_pip_corner(UI_PIP_BOTTOM_RIGHT);
  ui_voice_show(&(struct ui_voice_view){.state = UI_VOICE_NO_MATCH, .heard = "kettle drum"});
  run_for(300);
  report_pip_fit("no-match", ui_voice_pill_area, pip_window_edge, PIP_WINDOW_CLEARANCE);
  capture(display, directory, "vl-16-no-match-beside-picture");
  ui_voice_show_undo("Programmes with no rating and a very long name that goes on and on and on");
  run_for(300);
  report_pip_fit("undo", ui_voice_pill_area, pip_window_edge, PIP_WINDOW_CLEARANCE);
  ui_voice_hide();
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
  ui_stop_live();
  ui_show_home();
  ui_open_place(UI_PLACE_GUIDE);
  open_mute_up();
  capture(display, directory, "vl-17-over-guide");
  press(UI_KEY_BACK, 1);
  ui_open_search();
  ui_search_show_results("tennis", tennis_results, 3);
  ui_search_submit();
  open_mute_up();
  capture(display, directory, "vl-18-over-search");
  ui_show_home();
}

static int check_voice_rows(lv_display_t *display, const char *directory) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  ui_set_voice_list_handlers(&(struct ui_voice_list_handlers){note_voice_choice, note_voice_undo});
  capture_voice_rows(display, directory);
  if (getenv("FREETVBOX_VOICE_PICTURES_ONLY")) return failures != 0;
  capture_voice_rows_over_pages(display, directory);
  check_voice_list_keys();
  check_voice_list_sizes();
  check_voice_list_time();
  check_voice_list_neighbours();
  check_voice_list_over_search();
  check_voice_list_background();
  check_voice_list_over_up_next();
  check_voice_undo();
  check_voice_undo_over_game(display, directory, 0);
  check_voice_undo_over_game(display, directory, 1);
  check_settings_rows_have_places(display);
  check_settings_rows_behind_pin();
  return failures != 0;
}

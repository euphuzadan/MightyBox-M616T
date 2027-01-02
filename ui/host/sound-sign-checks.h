static struct ui_box_sound sign_sound;

static int sign_words_shown(void) {
  return words_shown("Say \xe2\x80\x9cunmute\xe2\x80\x9d") ||
    words_shown("Press Mute in the web app");
}

static void pass_sign_time(int ms) {
  for (int passed = 0; passed < ms; passed += 50) {
    run_for(50);
    ui_set_box_sound(&sign_sound);
  }
}

static void sign_key(enum ui_key key) {
  press(key, 1);
  pass_sign_time(600);
}

static void new_mute(void) {
  sign_sound = (struct ui_box_sound){.level = 45};
  pass_sign_time(3000);
  sign_sound.muted = 1;
}

static void check_sign_on_live_tv(lv_display_t *display, const char *directory) {
  new_mute();
  expect(!sign_words_shown(), "sound sign: none while the sound is on");
  ui_show_volume(45, 1);
  pass_sign_time(1000);
  expect(!sign_words_shown(), "sound sign: waits while the volume display shows");
  pass_sign_time(3000);
  expect(words_shown("Muted") && words_shown("Say \xe2\x80\x9cunmute\xe2\x80\x9d"),
    "sound sign: whole on live TV");
  capture(display, directory, "05b4-muted-sign");
  ui_show_message("Recording set");
  pass_sign_time(100);
  expect(!sign_words_shown(), "sound sign: makes room for a message");
  pass_sign_time(12000);
  expect(!sign_words_shown(), "sound sign: only the icon after 10 seconds");
  capture(display, directory, "05b5-muted-icon");
}

static void check_sign_in_the_menu(lv_display_t *display, const char *directory) {
  for (int time = 0; time < 2; time++) {
    sign_key(UI_KEY_BACK);
    expect(!ui_watching() && sign_words_shown(), "sound sign: whole in the menu");
    pass_sign_time(12000);
    expect(sign_words_shown(), "sound sign: stays whole in the menu");
    sign_key(UI_KEY_DOWN);
    sign_key(UI_KEY_DOWN);
    expect(sign_words_shown(), "sound sign: stays while the list moves");
    if (!time) capture(display, directory, "05b6-muted-menu");
    sign_key(UI_KEY_UP);
    sign_key(UI_KEY_UP);
    sign_key(UI_KEY_EXIT);
    expect(ui_watching() && !sign_words_shown(), "sound sign: the icon back on live TV");
  }
}

static void check_sign_words(lv_display_t *display, const char *directory) {
  new_mute();
  sign_sound.hint = UI_SOUND_HINT_WEB_APP;
  pass_sign_time(1000);
  expect(words_shown("Press Mute in the web app") && !words_shown("Phone") &&
    !words_shown("Say \xe2\x80\x9cunmute\xe2\x80\x9d"),
    "sound sign: names the web app without voice");
  capture(display, directory, "05b7-muted-web-app");
  sign_key(UI_KEY_BACK);
  expect(!ui_watching() && words_shown("Press Mute in the web app"),
    "sound sign: names the web app in the menu");
  capture(display, directory, "05b7-muted-menu-web-app");
  sign_key(UI_KEY_EXIT);
  sign_sound = (struct ui_box_sound){0};
  pass_sign_time(1000);
  expect(words_shown("Volume 0"), "sound sign: names volume 0");
  capture(display, directory, "05b8-volume-zero");
  sign_sound.path = UI_SOUND_PATH_BITSTREAM;
  pass_sign_time(1000);
  expect(!sign_words_shown(), "sound sign: no Volume 0 while a Dolby bitstream plays");
  sign_sound = (struct ui_box_sound){.level = 45, .muted = 1, .path = UI_SOUND_PATH_BITSTREAM};
  pass_sign_time(1000);
  expect(words_shown("Muted") && sign_words_shown(),
    "sound sign: Muted while a Dolby bitstream plays");
  sign_key(UI_KEY_BACK);
  expect(!ui_watching() && words_shown("Muted"),
    "sound sign: Muted in the menu over a Dolby bitstream");
  sign_key(UI_KEY_EXIT);
  ui_show_volume(45, 1);
  sign_sound = (struct ui_box_sound){.level = 45};
  pass_sign_time(100);
  expect(!words_shown("Muted") && words_shown("45"),
    "sound sign: the volume display follows when a game brings the sound back");
  pass_sign_time(3000);
}

static void check_voice_hint_source(void) {
  const struct ui_bluetooth before = box_bluetooth;
  const struct ui_bluetooth mic = {.running = 1, .available = 1, .paired = 1, .voice = 1};
  box_bluetooth = mic;
  expect(voice_actions_heard_now(), "sound sign: voice with a paired mic remote that sleeps");
  box_bluetooth.voice = 0;
  expect(!voice_actions_heard_now(), "sound sign: no voice with a remote without a mic");
  box_bluetooth = mic;
  box_bluetooth.paired = 0;
  expect(!voice_actions_heard_now(), "sound sign: no voice without a paired remote");
  box_bluetooth = mic;
  box_voice_search = 0;
  expect(!voice_actions_heard_now(), "sound sign: no voice with voice search off");
  box_voice_search = 1;
  ui_pair_request("123456");
  ui_pair_apply();
  run_for(1000);
  expect(!voice_actions_heard_now(), "sound sign: no voice while a page blocks it");
  press(UI_KEY_BACK, 1);
  run_for(100);
  expect(voice_actions_heard_now(), "sound sign: voice again after that page");
  box_bluetooth = before;
}

static void check_sound_sign(lv_display_t *display, const char *directory) {
  check_voice_hint_source();
  check_sign_on_live_tv(display, directory);
  check_sign_in_the_menu(display, directory);
  check_sign_words(display, directory);
}

static void check_sign_beside_a_long_title(lv_display_t *display, const char *directory) {
  new_mute();
  ui_set_menu_title(UI_MENU_TITLE_CUSTOM, "Wonderful Wednesdays");
  sign_key(UI_KEY_BACK);
  expect(sign_words_shown(), "sound sign: stands beside a long title");
  capture(display, directory, "05b9-muted-long-title");
  sign_sound.hint = UI_SOUND_HINT_WEB_APP;
  pass_sign_time(600);
  capture(display, directory, "05b10-muted-long-title-web-app");
  ui_set_menu_title(UI_MENU_TITLE_FREETVBOX, "");
  sign_key(UI_KEY_EXIT);
}

static lv_obj_t *label_on_screen(lv_obj_t *object, const char *text) {
  if (!lv_obj_is_visible(object)) return NULL;
  const int is_label = lv_obj_check_type(object, &lv_label_class);
  if (is_label && !strcmp(lv_label_get_text(object), text)) return object;
  lv_obj_t *found = NULL;
  for (uint32_t i = 0; !found && i < lv_obj_get_child_count(object); i++) {
    found = label_on_screen(lv_obj_get_child(object, i), text);
  }
  return found;
}

static const char *words_under_sign(lv_obj_t *object, lv_obj_t *box) {
  if (object == box || !lv_obj_is_visible(object)) return NULL;
  lv_area_t sign_area;
  lv_area_t area;
  lv_area_t shared;
  lv_obj_get_coords(box, &sign_area);
  lv_obj_get_coords(object, &area);
  const int is_label = lv_obj_check_type(object, &lv_label_class);
  const int overlaps = lv_area_intersect(&shared, &sign_area, &area);
  if (is_label && overlaps && lv_label_get_text(object)[0]) return lv_label_get_text(object);
  const char *found = NULL;
  for (uint32_t i = 0; !found && i < lv_obj_get_child_count(object); i++) {
    found = words_under_sign(lv_obj_get_child(object, i), box);
  }
  return found;
}

static void check_sign_place(lv_display_t *display, const char *directory, const char *name) {
  char check[160];
  pass_sign_time(4000);
  lv_obj_t *words = label_on_screen(lv_screen_active(), "Muted");
  const char *under = words
    ? words_under_sign(lv_screen_active(), lv_obj_get_parent(words)) : "no sign";
  snprintf(check, sizeof check, "sound sign: clear of other words on %s (%s)", name,
    under ? under : "");
  expect(words && !under, check);
  capture(display, directory, name);
}

static void check_sign_on_each_page(lv_display_t *display, const char *directory) {
  static const struct { enum ui_place place; const char *name; } pages[] = {
    {UI_PLACE_GUIDE, "05c1-sign-guide"}, {UI_PLACE_RECORDINGS, "05c2-sign-recordings"},
    {UI_PLACE_SCHEDULED, "05c3-sign-scheduled"}, {UI_PLACE_GAMES, "05c4-sign-games"},
    {UI_PLACE_SETTINGS, "05c5-sign-settings"}, {UI_PLACE_WIFI, "05c6-sign-wifi"},
  };
  new_mute();
  for (size_t i = 0; i < sizeof pages / sizeof pages[0]; i++) {
    ui_open_place(pages[i].place);
    check_sign_place(display, directory, pages[i].name);
  }
  ui_open_search();
  pass_sign_time(1000);
  capture(display, directory, "05c8-sign-search");
  press(UI_KEY_EXIT, 1);
  load_radio_samples();
  ui_open_place(UI_PLACE_RADIO);
  check_sign_place(display, directory, "05c7-sign-radio-list");
  ui_watch_channel(200);
  ui_player_update(UI_PLAYER_PLAYING, "");
  new_mute();
  check_sign_place(display, directory, "05c9-sign-radio");
  ui_watch_recording(0, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  new_mute();
  check_sign_place(display, directory, "05c10-sign-recording");
}

static void check_sign_around_a_game(void) {
  new_mute();
  ui_open_place(UI_PLACE_SNAKE);
  pass_sign_time(12000);
  expect(ui_game_playing() && !sign_words_shown(), "sound sign: none in a game");
  for (int i = 0; i < 4 && ui_game_playing(); i++) sign_key(UI_KEY_EXIT);
  expect(!ui_game_playing() && sign_words_shown(), "sound sign: a mute of a game shows after it");
}

static int capture_sound_sign(lv_display_t *display, const char *directory) {
  if (load_sample_picture(getenv("FREETVBOX_SOUND_SIGN"))) return 1;
  live_info_tune(10);
  check_sound_sign(display, directory);
  check_sign_beside_a_long_title(display, directory);
  check_sign_around_a_game();
  check_sign_on_each_page(display, directory);
  return failures != 0;
}

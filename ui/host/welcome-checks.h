static enum ui_welcome_answer welcome_answers[8];
static int welcome_answer_count;

static void note_welcome_answer(enum ui_welcome_answer answer) {
  if (welcome_answer_count < 8) welcome_answers[welcome_answer_count] = answer;
  welcome_answer_count++;
}

static int welcome_answered(int count, enum ui_welcome_answer last) {
  return welcome_answer_count == count && (!count || welcome_answers[count - 1] == last);
}

static void show_welcome_page(enum ui_welcome_page page) {
  ui_set_welcome_page(ui_welcome_page_has_room() ? page : UI_WELCOME_PAGE_NONE);
}

static void check_welcome_keys(void) {
  welcome_answer_count = 0;
  press(UI_KEY_OK, 1);
  expect(welcome_answered(0, UI_WELCOME_ANSWER_NONE),
    "welcome page: an OK at the moment it opens does nothing");
  run_for(600);
  for (int key = UI_KEY_NONE; key < UI_KEY_COUNT; key++) {
    if (key == UI_KEY_OK || key == UI_KEY_BACK) continue;
    press((enum ui_key)key, 2);
  }
  expect(welcome_answered(0, UI_WELCOME_ANSWER_NONE) && ui_welcome_page_showing() &&
    !ui_watching() && !ui_help_showing() && !ui_search_showing(),
    "welcome page: only OK and Back do something");
  press(UI_KEY_OK, 1);
  expect(welcome_answered(1, UI_WELCOME_ANSWER_START), "welcome page: OK starts");
  press(UI_KEY_BACK, 1);
  expect(welcome_answered(2, UI_WELCOME_ANSWER_SKIP), "welcome page: Back skips");
}

static void check_welcome_screensaver(lv_display_t *display, const char *directory) {
  welcome_answer_count = 0;
  ui_set_screensaver(1, 10);
  ui_set_screensaver_held(0);
  run_for(10 * 60 * 1000 + 3000);
  expect(ui_screensaver_showing() && ui_welcome_page_showing(),
    "welcome page: the screensaver starts over it");
  capture_after(display, directory, "ws-saver", 100);
  press(UI_KEY_OK, 1);
  expect(!ui_screensaver_showing() && welcome_answered(0, UI_WELCOME_ANSWER_NONE),
    "welcome page: OK only ends the screensaver");
  settle(display);
  expect(text_shown(lv_screen_active(), "MightyBox is ready"),
    "welcome page: it shows again after the screensaver");
  ui_set_screensaver_held(1);
}

static void check_welcome_covers(lv_display_t *display, const char *directory) {
  welcome_answer_count = 0;
  ui_show_volume(40, 0);
  capture_after(display, directory, "ws-volume", 100);
  run_for(6000);
  raise_sample_notice(UI_NOTICE_SLEEP, "Going to standby in 30 seconds",
    "Press any button to stay on.", "", "");
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  expect(ui_welcome_page_showing(), "welcome page: it stays under the standby countdown");
  capture_after(display, directory, "ws-standby-countdown", 100);
  ui_notice_hide_all();
  open_pairing_page();
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  run_for(600);
  capture_after(display, directory, "ws-pairing", 100);
  press(UI_KEY_BACK, 1);
  hide_pairing_page();
  expect(welcome_answered(0, UI_WELCOME_ANSWER_NONE) && ui_welcome_page_showing(),
    "welcome page: keys for the phone code do not answer it");
  ui_leave_for_standby();
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  ui_show_home();
  expect(ui_welcome_page_showing() && !ui_on_menu_screen(),
    "welcome page: standby and waking keep it");
  expect(ui_voice_blocked() == UI_VOICE_BLOCK_BUSY, "welcome page: voice search waits");
}

static void check_welcome_phone_play(void) {
  for (int turn = 0; turn < 2; turn++) {
    ui_watch_channel(2);
    show_welcome_page(UI_WELCOME_PAGE_VIDEO);
    expect(ui_watching() && !ui_welcome_page_showing(),
      "welcome page: it makes way for a channel from the phone");
    ui_stop_playing();
    show_welcome_page(UI_WELCOME_PAGE_VIDEO);
    expect(ui_welcome_page_showing(), "welcome page: it comes back when the channel stops");
  }
  ui_show_learning(UI_KEY_UP, 0, 10, 0);
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  expect(!ui_welcome_page_showing(), "welcome page: it waits for the remote set-up");
  ui_set_install_hold(UI_INSTALL_RUNNING);
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  expect(!ui_welcome_page_showing(), "welcome page: it waits for the install");
  ui_set_install_hold(UI_INSTALL_NONE);
  ui_show_home();
}

static int ends_welcome_video(enum ui_key key) {
  return key == UI_KEY_BACK || key == UI_KEY_EXIT || key == UI_KEY_STOP;
}

static void check_welcome_video_keys(void) {
  for (int key = UI_KEY_NONE + 1; key < UI_KEY_COUNT; key++) {
    if (ends_welcome_video((enum ui_key)key)) continue;
    run_for(6000);
    expect(!ui_welcome_hint_showing(), "welcome video: the hint goes after five seconds");
    press((enum ui_key)key, 2);
    expect(ui_welcome_playing() && ui_welcome_hint_showing(),
      "welcome video: other keys only show the hint");
  }
  const enum ui_key ends[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_STOP};
  for (int i = 0; i < 3; i++) {
    press(ends[i], 1);
    expect(!ui_welcome_playing(), "welcome video: Back, Exit and Stop end it");
    ui_welcome_play();
  }
}

static void check_welcome_page(lv_display_t *display, const char *directory) {
  ui_set_welcome_answer_handler(note_welcome_answer);
  ui_show_home();
  ui_set_install_hold(UI_INSTALL_RUNNING);
  capture_after(display, directory, "ws-1-installing", 1600);
  ui_set_install_hold(UI_INSTALL_NONE);
  ui_show_learning(UI_KEY_UP, 0, 10, 0);
  capture(display, directory, "ws-2-remote");
  ui_show_home();
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  check_welcome_keys();
  capture(display, directory, "ws-3-ready");
  expect_hint("OK", "Start");
  expect_hint("Back", "Skip");
  check_welcome_screensaver(display, directory);
  check_welcome_covers(display, directory);
  check_welcome_phone_play();
  show_welcome_page(UI_WELCOME_PAGE_VIDEO);
  ui_welcome_play();
  expect(!ui_welcome_page_showing() && ui_welcome_playing(), "welcome page: the video replaces it");
  capture_after(display, directory, "ws-4-video", 100);
  check_welcome_video_keys();
  press(UI_KEY_BACK, 1);
  expect(!ui_welcome_playing() && ui_on_menu_screen(),
    "welcome page: Back in the video opens the menu");
  capture(display, directory, "ws-5-menu");
  press(UI_KEY_DOWN, 1);
  lv_obj_t *above = lv_obj_get_child(lv_screen_active(), -1);
  show_welcome_page(UI_WELCOME_PAGE_NO_VIDEO);
  lv_obj_t *top = lv_obj_get_child(lv_screen_active(), -1);
  expect(top != above && text_shown(top, "MightyBox is ready"),
    "welcome page: the scroll bar of the menu stays below it");
  run_for(600);
  capture(display, directory, "ws-6-no-video");
  expect(text_starts_shown(lv_screen_active(), "Press OK to start"),
    "welcome page: the words without the video");
  expect_no_hint("Back");
  ui_set_welcome_page(UI_WELCOME_PAGE_NONE);
  expect(ui_on_menu_screen(), "welcome page: the menu after it");
  press(UI_KEY_UP, 1);
  press(UI_KEY_LEFT, 1);
}

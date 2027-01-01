static int tried_rate = -1;
static int chosen_four_three = -1;

static void note_tried_rate(enum ui_picture_rate rate) {
  tried_rate = rate;
  ui_picture_rate_confirm_show(rate, 15);
}

static void note_four_three(enum ui_four_three choice) {
  chosen_four_three = choice;
}

static void check_picture_rate(lv_display_t *display, const char *directory) {
  ui_set_picture_rate(24);
  expect(text_shown(lv_screen_active(), "24 Hz"), "picture rate: 24 Hz from Fetch shows as it is");
  ui_set_picture_rate(50);
  focus_settings_row(ROW_PICTURE_RATE);
  capture(display, directory, "pra-picture-page");
  press(UI_KEY_OK, 1);
  expect_page_title("Picture rate");
  expect(ui_settings_row() == UI_PICTURE_RATE_50, "picture rate: 50 Hz is focused");
  press(UI_KEY_OK, 1);
  expect(tried_rate == -1, "picture rate: OK on the chosen rate changes nothing");
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "prb-picture-rate");
  press(UI_KEY_OK, 1);
  expect(tried_rate == UI_PICTURE_RATE_60, "picture rate: OK on 60 Hz tries 60 Hz");
  expect(text_starts_shown(lv_screen_active(), "Keep 60"), "picture rate: the question shows");
  expect(text_starts_shown(lv_screen_active(), "Goes back to 50"),
    "picture rate: the countdown shows");
  capture(display, directory, "prc-picture-rate-keep");
  press(UI_KEY_OK, 1);
  expect(resolution_answer == 0, "picture rate: OK on the first focus reverts");
  ui_resolution_confirm_show("1080p", "720p", 15);
  expect(text_starts_shown(lv_screen_active(), "Showing 1080p now."),
    "picture rate: the resolution question keeps its own words");
  ui_resolution_confirm_hide();
  press(UI_KEY_BACK, 1);
}

static void check_four_three(lv_display_t *display, const char *directory) {
  static const char *const names[] = {"prd-four-three-bars", "pre-four-three-fill",
    "prf-four-three-stretch"};
  ui_set_four_three(UI_FOUR_THREE_BARS);
  focus_settings_row(ROW_FOUR_THREE);
  press(UI_KEY_OK, 1);
  expect_page_title("4:3 programmes");
  expect_hint("Back", "Picture");
  for (int i = 0; i < UI_FOUR_THREE_COUNT; i++) {
    expect(ui_settings_row() == i, "4:3 programmes: the row follows the keys");
    capture(display, directory, names[i]);
    if (i < UI_FOUR_THREE_STRETCH) press(UI_KEY_DOWN, 1);
  }
  press(UI_KEY_OK, 1);
  expect(chosen_four_three == UI_FOUR_THREE_STRETCH, "4:3 programmes: OK chooses Stretch");
  expect(text_shown(lv_screen_active(), "Stretch"), "4:3 programmes: the row shows the choice");
  ui_set_four_three(UI_FOUR_THREE_BARS);
}

static void check_picture_pages(lv_display_t *display, const char *directory) {
  ui_set_picture_rate_handler(note_tried_rate);
  ui_set_four_three_handler(note_four_three);
  resolution_answer = -1;
  check_picture_rate(display, directory);
  check_four_three(display, directory);
}

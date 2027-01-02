#define PIP_MARKS_REST_MS 6500
#define PIP_MARKS_PLACES 4
#define PIP_ICON_BRIGHT 0xc0
#define PIP_BIG_LINE 4
#define PIP_SMALL_LINE 2
#define PIP_BIG_LINE_X 32
#define PIP_BIG_LINE_Y 18
#define PIP_KEY_GAP_MS 1000
#define PIP_NUMBER_MS 1600
#define PIP_SWAP_MS 200
#define HOST_WINDOW_COLOUR 0x202830U
#define PIP_DARK_AT_MS 200
#define PIP_BIG_AT_MS 1000
#define PIP_SMALL_AT_MS 1800
#define PIP_FILM_MS 3000
#define PIP_NEXT_EVENT 9390
#define PIP_INFO_OPENS_MS 1500
#define PIP_FILM_STEP_MS 40
#define PIP_SIGN_STEP_MS 50

static void open_waiting_pip(void);

static void draw_once(void) {
  lv_refr_now(lv_display_get_default());
}

static uint32_t composed_colour(const uint32_t *frame, int x, int y) {
  return frame[y * WIDTH + x] & 0xffffffU;
}

static int ring_pixels_of(const lv_area_t *picture, int distance, uint32_t colour) {
  const uint32_t *frame = composed_frame();
  const lv_area_t ring = {picture->x1 - distance, picture->y1 - distance,
    picture->x2 + distance, picture->y2 + distance};
  int found = 0;
  for (int x = ring.x1; x <= ring.x2; x++) {
    found += composed_colour(frame, x, ring.y1) == colour;
    found += composed_colour(frame, x, ring.y2) == colour;
  }
  for (int y = ring.y1 + 1; y < ring.y2; y++) {
    found += composed_colour(frame, ring.x1, y) == colour;
    found += composed_colour(frame, ring.x2, y) == colour;
  }
  return found;
}

static int ring_length(const lv_area_t *picture, int distance) {
  return 2 * (lv_area_get_width(picture) + lv_area_get_height(picture) + 4 * distance) - 4;
}

static int ring_is(const lv_area_t *picture, int distance, uint32_t colour) {
  return ring_pixels_of(picture, distance, colour) == ring_length(picture, distance);
}

static int ring_is_bare(const lv_area_t *picture, int distance) {
  return !ring_pixels_of(picture, distance, COLOUR_BG) &&
    !ring_pixels_of(picture, distance, COLOUR_TEXT_4) &&
    !ring_pixels_of(picture, distance, COLOUR_PRIMARY);
}

static int focus_line_inside(void) {
  return ui_px(PIP_BIG_LINE) - ui_px(PIP_SMALL_LINE);
}

static int border_is(const lv_area_t *picture, int focused) {
  const uint32_t colour = focused ? COLOUR_PRIMARY : COLOUR_BG;
  const int innermost = focused ? 1 - focus_line_inside() : 1;
  const int outermost = ui_px(PIP_SMALL_LINE);
  for (int distance = innermost; distance <= outermost; distance++) {
    if (!ring_is(picture, distance, colour)) return 0;
  }
  return ring_is_bare(picture, innermost - 1) && ring_is_bare(picture, outermost + 1);
}

static int grey_pixels_around(const lv_area_t *picture) {
  int found = 0;
  for (int distance = 0; distance <= ui_px(2) + 3; distance++) {
    found += ring_pixels_of(picture, distance, COLOUR_TEXT_4);
  }
  return found;
}

static int pixels_inside(const lv_area_t *picture, uint32_t colour) {
  const uint32_t *frame = composed_frame();
  lv_area_t mark;
  lv_area_t info;
  const int marked = ui_pip_sound_mark_area(&mark);
  const int covered = ui_banner_area(&info);
  const int lined = ui_pip_window_edge().colour == COLOUR_PRIMARY ? focus_line_inside() : 0;
  int found = 0;
  for (int y = picture->y1; y <= picture->y2; y++) {
    for (int x = picture->x1; x <= picture->x2; x++) {
      const int on_line = x < picture->x1 + lined || x > picture->x2 - lined ||
        y < picture->y1 + lined || y > picture->y2 - lined;
      const int on_mark = marked && x >= mark.x1 && x <= mark.x2 && y >= mark.y1 &&
        y <= mark.y2;
      const int on_info = covered && x >= info.x1 && x <= info.x2 && y >= info.y1 && y <= info.y2;
      found += on_line || on_mark || on_info || composed_colour(frame, x, y) == colour;
    }
  }
  return found == (int)lv_area_get_size(picture);
}

static int panel_is_black(void) {
  lv_area_t picture;
  return ui_pip_video_area(&picture) && pixels_inside(&picture, 0x000000);
}

static int picture_is_clear(void) {
  lv_area_t picture;
  return ui_pip_video_area(&picture) && pixels_inside(&picture, HOST_WINDOW_COLOUR);
}

static lv_area_t inside_big_line(void) {
  const int across = ui_px(PIP_BIG_LINE_X) + ui_px(PIP_BIG_LINE);
  const int down = ui_px(PIP_BIG_LINE_Y) + ui_px(PIP_BIG_LINE);
  return (lv_area_t){across, down, WIDTH - 1 - across, HEIGHT - 1 - down};
}

static int big_line_shows_whole(void) {
  const lv_area_t inside = inside_big_line();
  for (int distance = 1; distance <= ui_px(PIP_BIG_LINE); distance++) {
    if (!ring_is(&inside, distance, COLOUR_PRIMARY)) return 0;
  }
  return !ring_pixels_of(&inside, 0, COLOUR_PRIMARY) &&
    !ring_pixels_of(&inside, ui_px(PIP_BIG_LINE) + 1, COLOUR_PRIMARY);
}

static int big_line_shows(void) {
  const lv_area_t inside = inside_big_line();
  return ring_pixels_of(&inside, 1, COLOUR_PRIMARY) > 0;
}

static int bright_pixels(lv_area_t area) {
  const uint32_t *frame = composed_frame();
  int found = 0;
  for (int y = area.y1; y <= area.y2; y++) {
    for (int x = area.x1; x <= area.x2; x++) {
      const uint32_t colour = composed_colour(frame, x, y);
      found += (colour >> 16) > PIP_ICON_BRIGHT && (colour & 0xff) > PIP_ICON_BRIGHT;
    }
  }
  return found;
}

static int panel_covers_picture(void) {
  lv_area_t panel;
  lv_area_t picture;
  return ui_banner_area(&panel) && ui_pip_video_area(&picture) && panel.x1 < picture.x2 &&
    panel.x2 > picture.x1 && panel.y1 + ui_px(2) < picture.y2;
}

static int areas_touch(const lv_area_t *one, const lv_area_t *two) {
  return one->x1 <= two->x2 && two->x1 <= one->x2 && one->y1 <= two->y2 && two->y1 <= one->y2;
}

static int holds(const lv_area_t *outer, const lv_area_t *inner) {
  return inner->x1 >= outer->x1 && inner->x2 <= outer->x2 && inner->y1 >= outer->y1 &&
    inner->y2 <= outer->y2;
}

static int clear_of(int (*area_of)(lv_area_t *), const lv_area_t *mark) {
  lv_area_t area;
  return !area_of(&area) || !areas_touch(&area, mark);
}

static int icon_is_on(int window_focused, int corner) {
  lv_area_t mark;
  lv_area_t window;
  if (!ui_pip_sound_mark_area(&mark) || !ui_pip_video_area(&window)) return 0;
  const lv_area_t big = inside_big_line();
  const int left = window_focused ? window.x1 + ui_px(10) : SCREEN_PAD;
  const int right = window_focused ? window.x2 - ui_px(10) : WIDTH - 1 - SCREEN_PAD;
  const int at_side = corner == UI_PIP_BOTTOM_LEFT ? mark.x2 == right : mark.x1 == left;
  const int in_place = window_focused ? holds(&window, &mark)
    : holds(&big, &mark) && !areas_touch(&window, &mark);
  return at_side && in_place && bright_pixels(mark) > 0 && clear_of(ui_banner_area, &mark) &&
    clear_of(ui_pip_label_area, &mark) && clear_of(ui_subtitles_area, &mark);
}

static void expect_pip_marks(int window_focused, int info, int corner,
  const char *when) {
  draw_once();
  lv_area_t picture;
  lv_area_t mark;
  char check[260];
  snprintf(check, sizeof check, "picture in picture marks, %s picture, corner %d, %s",
    window_focused ? "small" : "big", corner, when);
  expect(ui_pip_video_area(&picture) && !grey_pixels_around(&picture), check);
  const int window_line = info && window_focused;
  const int big_line = info && !window_focused;
  const size_t end = strlen(check);
  snprintf(check + end, sizeof check - end, ": the line of the small picture");
  expect(panel_covers_picture() ||
    border_is(&picture, window_line), check);
  snprintf(check + end, sizeof check - end, ": the line of the large picture");
  expect(big_line ? big_line_shows_whole() : !big_line_shows(), check);
  snprintf(check + end, sizeof check - end, ": the words of the keys");
  lv_area_t label;
  expect(!ui_pip_label_area(&label) || (words_shown("Swap sizes") && words_shown("Swap focus")),
    check);
  snprintf(check + end, sizeof check - end, ": the sound icon");
  expect(info ? icon_is_on(window_focused, corner) : !ui_pip_sound_mark_area(&mark), check);
}

static void expect_marks_at_rest_and_with_info(int focused, int corner) {
  expect_pip_marks(focused, 0, corner, "at rest");
  ui_handle_key(UI_KEY_INFO);
  expect_pip_marks(focused, 1, corner, "with the banner");
  run_for(PIP_MARKS_REST_MS);
  expect_pip_marks(focused, 0, corner, "after the banner");
}

static void open_pip_at_rest(void) {
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  ui_watch_channel(PIP_WATCH_BIG);
  ui_player_update(UI_PLAYER_PLAYING, "");
  open_pip_beside_live();
  ui_pip_show_window_picture();
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
}

static void move_pip_focus(void) {
  ui_handle_key(UI_KEY_OK);
  run_for(PIP_MARKS_REST_MS);
}

static void check_pip_marks_by_focus(void) {
  open_pip_at_rest();
  for (int turn = 0; turn < 2; turn++) {
    expect_marks_at_rest_and_with_info(0, UI_PIP_TOP_RIGHT);
    move_pip_focus();
    expect_marks_at_rest_and_with_info(1, UI_PIP_TOP_RIGHT);
    move_pip_focus();
  }
}

static void check_pip_marks_by_corner(void) {
  for (int focused = 0; focused < 2; focused++) {
    for (int place = 0; place < PIP_MARKS_PLACES; place++) {
      ui_set_pip_corner(place);
      expect_marks_at_rest_and_with_info(focused, place);
    }
    move_pip_focus();
  }
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
}

struct pip_key_step {
  enum ui_key key;
  int wait_ms;
  int info;
  int focused;
  int corner;
  const char *when;
};

static void check_pip_marks_in_mixed_keys(void) {
  static const struct pip_key_step steps[] = {
    {UI_KEY_GREEN, 0, 1, 1, UI_PIP_TOP_RIGHT, "Green at rest"},
    {UI_KEY_GREEN, 0, 1, 0, UI_PIP_TOP_RIGHT, "Green again"},
    {UI_KEY_GREEN, PIP_MARKS_REST_MS, 0, 1, UI_PIP_TOP_RIGHT, "a third Green, then rest"},
    {UI_KEY_RIGHT, 0, 0, 1, UI_PIP_BOTTOM_RIGHT, "Right at rest"},
    {UI_KEY_INFO, 0, 1, 1, UI_PIP_BOTTOM_RIGHT, "Info"},
    {UI_KEY_RIGHT, 0, 1, 1, UI_PIP_BOTTOM_LEFT, "Right with the banner"},
    {UI_KEY_OK, 0, 1, 0, UI_PIP_BOTTOM_LEFT, "OK with the banner"},
    {UI_KEY_OK, 0, 1, 1, UI_PIP_BOTTOM_LEFT, "a second OK"},
    {UI_KEY_GREEN, 0, 1, 0, UI_PIP_BOTTOM_LEFT, "Green with the banner"},
    {UI_KEY_GREEN, 0, 1, 1, UI_PIP_BOTTOM_LEFT, "a second Green"},
    {UI_KEY_LEFT, PIP_MARKS_REST_MS, 0, 1, UI_PIP_BOTTOM_RIGHT, "Left, then rest"},
    {UI_KEY_OK, 0, 1, 0, UI_PIP_BOTTOM_RIGHT, "OK at rest"},
    {UI_KEY_LEFT, 0, 1, 0, UI_PIP_TOP_RIGHT, "Left with the banner"},
    {UI_KEY_LEFT, 0, 1, 0, UI_PIP_TOP_LEFT, "a second Left"},
    {UI_KEY_PLAY_PAUSE, 0, 1, 0, UI_PIP_TOP_LEFT, "Play/Pause"},
    {UI_KEY_PLAY_PAUSE, PIP_MARKS_REST_MS, 0, 0, UI_PIP_TOP_LEFT, "Play/Pause again, then rest"},
    {UI_KEY_PLAY_PAUSE, PIP_MARKS_REST_MS, 0, 0, UI_PIP_TOP_LEFT, "Play/Pause at rest, then rest"},
    {UI_KEY_LEFT, 0, 0, 0, UI_PIP_BOTTOM_LEFT, "Left at rest"},
    {UI_KEY_CHANNEL_UP, 0, 1, 0, UI_PIP_BOTTOM_LEFT, "Channel up"},
    {UI_KEY_CHANNEL_UP, PIP_MARKS_REST_MS, 0, 0, UI_PIP_BOTTOM_LEFT, "Channel up again, then rest"},
    {UI_KEY_OK, PIP_MARKS_REST_MS, 0, 1, UI_PIP_BOTTOM_LEFT, "OK, then rest"},
    {UI_KEY_CHANNEL_DOWN, 0, 1, 1, UI_PIP_BOTTOM_LEFT, "Channel down in the small picture"},
    {UI_KEY_OK, PIP_MARKS_REST_MS, 0, 0, UI_PIP_BOTTOM_LEFT, "OK again, then rest"},
    {UI_KEY_DIGIT_5, 0, 0, 0, UI_PIP_BOTTOM_LEFT, "a number key"},
    {UI_KEY_DIGIT_5, PIP_NUMBER_MS, 1, 0, UI_PIP_BOTTOM_LEFT, "a channel number"},
    {UI_KEY_OK, 0, 1, 1, UI_PIP_BOTTOM_LEFT, "OK after the number"},
    {UI_KEY_BACK, 0, 0, 1, UI_PIP_BOTTOM_LEFT, "Back to the menu"},
    {UI_KEY_EXIT, 0, 1, 1, UI_PIP_BOTTOM_LEFT, "Exit from the menu"},
  };
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
  open_waiting_pip();
  expect_pip_marks(0, 1, UI_PIP_TOP_RIGHT, "at the opening");
  ui_pip_show_window_picture();
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
  expect_pip_marks(0, 0, UI_PIP_TOP_RIGHT, "opened, then rest");
  for (size_t i = 0; i < sizeof steps / sizeof steps[0]; i++) {
    run_for(PIP_KEY_GAP_MS);
    ui_handle_key(steps[i].key);
    if (steps[i].key == UI_KEY_CHANNEL_UP || steps[i].key == UI_KEY_CHANNEL_DOWN) {
      ui_player_update(UI_PLAYER_PLAYING, "");
    }
    if (steps[i].wait_ms) run_for(steps[i].wait_ms);
    if (!ui_watching()) {
      draw_once();
      lv_area_t mark;
      expect(!ui_pip_sound_mark_area(&mark) && !big_line_shows(),
        "picture in picture marks: none over the menu");
      continue;
    }
    expect_pip_marks(steps[i].focused, steps[i].info, steps[i].corner, steps[i].when);
  }
  ui_handle_key(UI_KEY_EXIT);
  draw_once();
  lv_area_t mark;
  expect(!ui_pip_open() && !ui_pip_sound_mark_area(&mark) && !big_line_shows(),
    "picture in picture marks: Exit takes them away");
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
}

static void expect_pip_panel(int solid, int focused, const char *when) {
  char check[200];
  snprintf(check, sizeof check, "picture in picture panel %s: %s", solid ? "solid" : "clear", when);
  draw_once();
  lv_area_t picture;
  expect(ui_pip_video_area(&picture), check);
  expect(solid ? panel_is_black() : picture_is_clear(), check);
  lv_area_t panel;
  const int lit = focused && ui_banner_area(&panel);
  expect(border_is(&picture, lit), check);
  expect(!grey_pixels_around(&picture), check);
}

static void open_waiting_pip(void) {
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  ui_watch_channel(PIP_WATCH_BIG);
  ui_player_update(UI_PLAYER_PLAYING, "");
  open_pip_beside_live();
}

static void check_pip_panel_opening(void) {
  open_waiting_pip();
  expect_pip_panel(1, 0, "at the press of Green");
  run_for(PIP_MARKS_REST_MS);
  expect_pip_panel(1, 0, "while no picture comes");
  ui_show_message("No signal for that channel");
  expect_pip_panel(1, 0, "with a message on the screen");
  run_for(PIP_MARKS_REST_MS);
  ui_handle_key(UI_KEY_OK);
  expect_pip_panel(1, 1, "with the focus on it");
  ui_handle_key(UI_KEY_GREEN);
  expect_pip_panel(1, 0, "after a swap during the wait");
  ui_handle_key(UI_KEY_GREEN);
  expect_pip_panel(1, 1, "after a second swap during the wait");
  ui_pip_show_window_picture();
  expect_pip_panel(0, 1, "in the first frame after the signal");
  lv_obj_t *const screen = lv_screen_active();
  run_for(PIP_MARKS_REST_MS);
  draw_once();
  lv_display_t *const display = lv_obj_get_display(screen);
  ui_pip_show_window_picture();
  expect(!display->inv_p, "picture in picture panel: a signal told again draws nothing");
}

static void check_pip_panel_changes(void) {
  open_waiting_pip();
  ui_pip_show_window_picture();
  run_for(PIP_MARKS_REST_MS);
  expect_pip_panel(0, 0, "with the picture there");
  ui_handle_key(UI_KEY_RIGHT);
  expect_pip_panel(1, 0, "at the press that moves it");
  ui_pip_show_window_picture();
  expect_pip_panel(0, 0, "after the move");
  ui_handle_key(UI_KEY_GREEN);
  expect_pip_panel(0, 1, "after a swap of two running pictures");
  ui_handle_key(UI_KEY_GREEN);
  ui_handle_key(UI_KEY_OK);
  expect_pip_panel(0, 1, "with the focus moved");
  expect(ui_watch_channel(PIP_WATCH_THIRD), "picture in picture panel: the channel changes");
  expect_pip_panel(1, 1, "at a new channel in the small picture");
  ui_pip_show_window_picture();
  expect_pip_panel(0, 1, "when the new channel comes");
  ui_pip_cover_window();
  expect_pip_panel(1, 1, "when the player covers it for a restart");
  ui_pip_set_window_bars(1);
  expect_pip_panel(1, 1, "over the side bars of a 4:3 channel");
  ui_pip_show_window_picture();
  draw_once();
  expect(!panel_is_black(), "picture in picture panel: a 4:3 picture shows between its bars");
  ui_pip_set_window_bars(0);
}

static void check_pip_panel_for_a_swap(void) {
  open_waiting_pip();
  ui_pip_cover_for_swap();
  expect_pip_panel(1, 0, "at a swap before the first picture");
  for (int corner = 0; corner < 4; corner++) {
    ui_pip_show_window_picture();
    ui_pip_set_window_bars(corner % 2);
    ui_pip_cover_for_swap();
    ui_handle_key(UI_KEY_GREEN);
    ui_pip_keep_covered();
    draw_once();
    expect(panel_is_black(), "picture in picture panel: black during a swap");
    lv_area_t picture;
    expect(ui_pip_video_area(&picture) &&
      border_is(&picture, corner % 2 == 0),
      "picture in picture panel: the border shows during a swap");
    ui_pip_show_window_picture();
    draw_once();
    expect(!panel_is_black(), "picture in picture panel: the picture shows after a swap");
    ui_handle_key(UI_KEY_RIGHT);
  }
  ui_pip_set_window_bars(0);
  ui_pip_cover_for_swap();
  ui_pip_cover_window();
  expect_pip_panel(1, 0, "at a new channel");
  ui_handle_key(UI_KEY_EXIT);
}

static uint64_t panel_print(const lv_area_t *panel) {
  const uint32_t *frame = composed_frame();
  uint64_t print = 14695981039346656037U;
  for (int y = panel->y1; y <= panel->y2; y++) {
    for (int x = panel->x1; x <= panel->x2; x++) {
      print = (print ^ composed_colour(frame, x, y)) * 1099511628211U;
    }
  }
  return print;
}

static uint64_t shown_panel_print(void) {
  lv_area_t panel;
  draw_once();
  if (!ui_banner_area(&panel)) return 0;
  lv_area_increase(&panel, -CARD_RADIUS, -ui_px(2));
  return panel_print(&panel);
}

static void put_pip_over_live(enum ui_pip_corner corner, int focused) {
  struct ui_pip_view view = pip_window_at(corner, focused);
  ui_pip_show(&view);
}

static void open_info_over_pip(enum ui_pip_corner corner, int focused) {
  put_pip_over_live(corner, focused);
  pip_details();
  run_for(PIP_INFO_OPENS_MS);
}

static void add_a_next_programme(const char *title) {
  const int count = live_record_guide.event_count++;
  memmove(live_record_events + 2, live_record_events + 1,
    sizeof live_record_events[0] * (size_t)(count - 1));
  live_record_events[1] = live_record_events[0];
  live_record_events[1].id = PIP_NEXT_EVENT;
  live_record_events[1].start = live_record_events[0].stop;
  live_record_events[1].stop = live_record_events[1].start + 30 * 60;
  live_record_events[1].title = live_record_text_at(title);
  live_record_guide.channels[0].event_count++;
  for (int c = 1; c < live_record_guide.channel_count; c++) {
    live_record_guide.channels[c].first_event++;
  }
}

static void watch_a_long_programme(void) {
  const struct ui_audio_choices subtitles = {1, 0, 1, {"English"}, 1};
  pip_build_guide();
  add_a_next_programme("Home and Away");
  show_clock(SAMPLE_NOW, 0);
  ui_set_online_info(1, 1);
  ui_set_channels(pip_channels, (int)(sizeof pip_channels / sizeof pip_channels[0]));
  ui_set_guide(&live_record_guide);
  ui_set_programme_handler(note_programme_request);
  pip_recording_once(1);
  live_info_tune(PIP_BIG);
  ui_player_set_audio_choices(&subtitles);
  ui_pip_show_window_picture();
  run_for(PIP_MARKS_REST_MS);
}

static void expect_caption_clear_of_icon(const char *when) {
  lv_area_t caption;
  lv_area_t mark;
  char check[160];
  snprintf(check, sizeof check, "picture in picture marks: subtitles clear of the icon, %s", when);
  draw_once();
  expect(ui_subtitles_area(&caption) && ui_pip_sound_mark_area(&mark) &&
    !areas_touch(&caption, &mark) && caption.y1 >= 0, check);
}

static void check_pip_marks_beside_subtitles(void) {
  const int subtitles_were_on = ui_subtitles_on();
  watch_a_long_programme();
  ui_set_subtitle_settings(1, 0);
  ui_show_caption("The inspector comes on Monday morning,\nso the whole frame must go up today.");
  for (int corner = 0; corner < PIP_MARKS_PLACES; corner++) {
    put_pip_over_live((enum ui_pip_corner)corner, 0);
    pip_banner();
    expect_caption_clear_of_icon("with the banner");
    ui_handle_key(UI_KEY_INFO);
    live_info_deliver_episode(1, "Season 9, Episode 4");
    run_for(PIP_INFO_OPENS_MS);
    expect(ui_live_details_showing(), "picture in picture marks: Info opens over subtitles");
    expect_caption_clear_of_icon("with Info open");
    pip_rest();
  }
  ui_show_caption("");
  ui_set_subtitle_settings(subtitles_were_on, 0);
  pip_close();
}

static struct {
  int calls;
  int banner_up;
  int black;
} pip_swap_seen;

static void cover_as_on_the_box(void) {
  lv_area_t panel;
  pip_swap_seen.calls++;
  pip_swap_seen.banner_up = ui_banner_area(&panel);
  ui_pip_cover_for_swap();
  draw_once();
  pip_swap_seen.black = panel_is_black();
}

static void press_green(int banner_up_before, const char *when) {
  char check[200];
  memset(&pip_swap_seen, 0, sizeof pip_swap_seen);
  ui_handle_key(UI_KEY_GREEN);
  snprintf(check, sizeof check, "Green in picture in picture, %s: one swap, covered before the "
    "banner changes", when);
  expect(pip_swap_seen.calls == 1 && pip_swap_seen.black &&
    pip_swap_seen.banner_up == banner_up_before, check);
  snprintf(check, sizeof check, "Green in picture in picture, %s: the cover stays", when);
  int black = 1;
  for (int at_ms = 0; at_ms < PIP_SWAP_MS; at_ms += PIP_FILM_STEP_MS) {
    draw_once();
    black = black && panel_is_black();
    run_for(PIP_FILM_STEP_MS);
  }
  expect(black, check);
}

static void expect_gone_in_time(int focused, int corner, const char *when) {
  run_for(4000);
  expect_pip_marks(focused, 1, corner, when);
  run_for(1000);
  expect_pip_marks(focused, 0, corner, when);
}

static void open_pip_beside_a_programme(void) {
  watch_a_long_programme();
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
  open_pip_beside_live();
  ui_pip_show_window_picture();
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
}

static uint64_t banner_words(void) {
  struct ui_banner_parts parts;
  draw_once();
  if (!ui_banner_parts(&parts)) return 0;
  return panel_print(&parts.name) ^ panel_print(&parts.detail);
}

static void check_green_by_banner(void) {
  press_green(0, "at rest");
  expect_pip_marks(1, 1, UI_PIP_TOP_RIGHT, "Green at rest");
  ui_pip_show_window_picture();
  const uint64_t words = banner_words();
  expect_gone_in_time(1, UI_PIP_TOP_RIGHT, "5 s after Green at rest");
  ui_handle_key(UI_KEY_INFO);
  run_for(PIP_INFO_OPENS_MS);
  expect(words && banner_words() == words,
    "Green in picture in picture: the banner names the programme with the sound, as Info does");
  run_for(1500);
  press_green(1, "with the banner up");
  expect_pip_marks(0, 1, UI_PIP_TOP_RIGHT, "Green with the banner up");
  ui_pip_show_window_picture();
  expect_gone_in_time(0, UI_PIP_TOP_RIGHT, "5 s after Green with the banner up");
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  run_for(400);
  expect(banner_words() != words, "Green in picture in picture: the pause message shows first");
  press_green(1, "over the pause message");
  ui_pip_show_window_picture();
  expect_pip_marks(1, 1, UI_PIP_TOP_RIGHT, "Green over the pause message");
  expect(banner_words() == words,
    "Green in picture in picture: the programme takes the place of the pause message");
  run_for(PIP_MARKS_REST_MS);
  press_green(0, "before a swap that does not end");
  run_for(PIP_MARKS_REST_MS);
  expect_pip_marks(0, 0, UI_PIP_TOP_RIGHT, "a swap that does not end");
  expect(panel_is_black(), "Green in picture in picture: a swap that does not end stays black");
  ui_pip_show_window_picture();
}

static void check_quick_greens(void) {
  int focused = 0;
  for (int presses = 2; presses <= 3; presses++) {
    for (int settles = 0; settles < 1 << presses; settles++) {
      for (int press_at = 0; press_at < presses; press_at++) {
        press_green(press_at > 0, "quick presses");
        focused = !focused;
        expect_pip_marks(focused, 1, UI_PIP_TOP_RIGHT, "quick presses");
        if (settles >> press_at & 1) ui_pip_show_window_picture();
      }
      ui_pip_show_window_picture();
      expect_gone_in_time(focused, UI_PIP_TOP_RIGHT, "after quick presses");
    }
  }
  if (focused) press_green(0, "back to the large picture");
  ui_pip_show_window_picture();
  run_for(PIP_MARKS_REST_MS);
}

static void open_details_with_keys(void) {
  ui_handle_key(UI_KEY_INFO);
  run_for(400);
  ui_handle_key(UI_KEY_INFO);
  live_info_deliver_episode(1, "Season 9, Episode 4");
  run_for(PIP_INFO_OPENS_MS);
  expect(ui_live_details_showing(), "Green in picture in picture: Info is open");
}

static void check_green_with_info_open(void) {
  lv_area_t label;
  open_details_with_keys();
  run_for(20000);
  for (int focused = 1; focused >= 0; focused--) {
    press_green(1, "with Info open");
    ui_pip_show_window_picture();
    run_for(focused ? 1000 : 6000);
    expect(ui_live_details_showing() && !ui_pip_label_area(&label),
      "Green in picture in picture: Info stays open");
    expect_pip_marks(focused, 1, UI_PIP_TOP_RIGHT, "Green with Info open");
  }
  run_for(23000);
  expect(ui_live_details_showing(), "Green in picture in picture: Info has its whole time again");
  run_for(2000);
  expect(!ui_live_details_showing(), "Green in picture in picture: Info closes after its time");
  run_for(PIP_MARKS_REST_MS);
  expect_pip_marks(0, 0, UI_PIP_TOP_RIGHT, "after Info");
  open_details_with_keys();
  ui_handle_key(UI_KEY_BACK);
  run_for(100);
  press_green(1, "while Info closes");
  ui_pip_show_window_picture();
  run_for(1000);
  expect(!ui_live_details_showing(), "Green in picture in picture: Info goes on closing");
  expect_pip_marks(1, 1, UI_PIP_TOP_RIGHT, "Green while Info closes");
  run_for(PIP_MARKS_REST_MS);
  expect_pip_marks(1, 0, UI_PIP_TOP_RIGHT, "after Info closed");
  press_green(0, "back to the large picture");
  ui_pip_show_window_picture();
  run_for(PIP_MARKS_REST_MS);
}

static void check_green_beside_others(void) {
  const struct ui_audio_choices subtitles = {1, 0, 1, {"English"}, 1};
  const int subtitles_were_on = ui_subtitles_on();
  lv_area_t area;
  ui_set_subtitle_settings(1, 0);
  for (int corner = 0; corner < PIP_MARKS_PLACES; corner++) {
    ui_set_pip_corner(corner);
    for (int focused = 1; focused >= 0; focused--) {
      ui_show_volume(40, 0);
      ui_show_message("No tuner is free for that channel");
      ui_show_caption("The inspector comes on Monday morning,\nso the whole frame must go up today.");
      press_green(0, "beside a message, the volume and subtitles");
      ui_player_set_audio_choices(&subtitles);
      expect(ui_volume_area(&area) && ui_toast_area(&area) && ui_subtitles_area(&area),
        "Green in picture in picture: the message, the volume and the subtitles stay");
      expect_pip_marks(focused, 1, corner, "Green beside a message, the volume and subtitles");
      ui_pip_show_window_picture();
      run_for(PIP_MARKS_REST_MS);
      expect_pip_marks(focused, 0, corner, "after Green beside a message");
    }
  }
  ui_show_caption("");
  ui_set_subtitle_settings(subtitles_were_on, 0);
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
}

static void check_green_before_the_picture(void) {
  open_waiting_pip();
  run_for(400);
  press_green(1, "before the small picture came");
  expect_pip_marks(1, 1, UI_PIP_TOP_RIGHT, "Green before the small picture came");
  ui_pip_show_window_picture();
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
  memset(&pip_swap_seen, 0, sizeof pip_swap_seen);
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_GREEN);
  expect(!pip_swap_seen.calls, "Green in picture in picture: no swap from the menu");
  ui_handle_key(UI_KEY_EXIT);
  ui_pip_show_window_picture();
  run_for(PIP_MARKS_REST_MS);
}

static void check_green_in_pip(void) {
  ui_set_pip_handlers(&(struct ui_pip_handlers){ignore_pip_show, cover_as_on_the_box,
    ignore_pip_number, ignore_pip_number, ignore_pip});
  for (int recording = 1; recording >= 0; recording--) {
    open_pip_beside_a_programme();
    pip_recording_once(recording);
    check_green_by_banner();
    ui_handle_key(UI_KEY_EXIT);
    ui_stop_live();
  }
  open_pip_beside_a_programme();
  check_quick_greens();
  check_green_with_info_open();
  check_green_beside_others();
  ui_handle_key(UI_KEY_EXIT);
  ui_stop_live();
  load_samples();
  offer_subtitles_everywhere();
  check_green_before_the_picture();
}

static void check_pip_under_info(void) {
  int overlaps = 0;
  watch_a_long_programme();
  for (int corner = 0; corner < PIP_MARKS_PLACES; corner++) {
    for (int focused = 0; focused < 2; focused++) {
      open_info_over_pip((enum ui_pip_corner)corner, focused);
      overlaps += panel_covers_picture();
      expect_pip_marks(focused, 1, corner, "with Info open");
      const uint64_t with_marks = shown_panel_print();
      ui_pip_cover_for_swap();
      const uint64_t with_cover = shown_panel_print();
      ui_pip_show_window_picture();
      put_pip_over_live((enum ui_pip_corner)corner, !focused);
      const uint64_t with_other_marks = shown_panel_print();
      expect(with_marks && with_marks == with_other_marks,
        "picture in picture under Info: the border and the sound icon stay below the panel");
      expect(with_marks == with_cover, "picture in picture under Info: so does a swap's cover");
      pip_rest();
    }
  }
  expect(overlaps > 0, "picture in picture under Info: the panel covers a part of the picture");
  put_pip_over_live(UI_PIP_TOP_RIGHT, 1);
  raise_sample_notice(UI_NOTICE_REMINDER, "Starting", "Now", "Watch", "Not now");
  draw_once();
  lv_area_t picture;
  expect(ui_pip_video_area(&picture) && !ring_pixels_of(&picture, 1, COLOUR_PRIMARY),
    "picture in picture under a notice: its tint lies over the border");
  ui_hide_notice(UI_NOTICE_REMINDER);
  pip_close();
}

static void pass_muted_time(int ms) {
  const struct ui_box_sound muted = {.level = 45, .muted = 1};
  for (int passed = 0; passed < ms; passed += PIP_SIGN_STEP_MS) {
    run_for(PIP_SIGN_STEP_MS);
    ui_set_box_sound(&muted);
  }
}

static int clear_of_pip_marks(const lv_area_t *box) {
  const lv_area_t big = inside_big_line();
  return holds(&big, box) && clear_of(ui_pip_video_area, box) &&
    clear_of(ui_pip_sound_mark_area, box) && clear_of(ui_pip_label_area, box) &&
    clear_of(ui_banner_area, box);
}

static void expect_sign_beside_pip(int focused, int corner, const char *when) {
  lv_area_t sign;
  lv_area_t volume;
  char check[200];
  expect_pip_marks(focused, 1, corner, when);
  snprintf(check, sizeof check, "sound sign beside picture in picture, %s picture, corner %d, %s",
    focused ? "small" : "big", corner, when);
  expect(ui_sound_sign_live_area(&sign) && !ui_volume_area(&volume) &&
    clear_of_pip_marks(&sign), check);
}

static void expect_volume_beside_pip(int focused, int corner, const char *when) {
  lv_area_t sign;
  lv_area_t volume;
  char check[200];
  ui_show_volume(45, 1);
  pass_muted_time(100);
  expect_pip_marks(focused, 1, corner, when);
  snprintf(check, sizeof check, "volume box beside picture in picture, %s picture, corner %d, %s",
    focused ? "small" : "big", corner, when);
  expect(ui_volume_area(&volume) && !ui_sound_sign_live_area(&sign) &&
    clear_of_pip_marks(&volume), check);
}

static void check_sign_beside_pip(void) {
  const struct ui_box_sound sound_on = {.level = 45};
  watch_a_long_programme();
  for (int corner = 0; corner < PIP_MARKS_PLACES; corner++) {
    for (int focused = 0; focused < 2; focused++) {
      put_pip_over_live((enum ui_pip_corner)corner, focused);
      ui_set_box_sound(&sound_on);
      pass_muted_time(1000);
      pip_banner();
      pass_muted_time(100);
      expect_sign_beside_pip(focused, corner, "muted, with the banner");
      expect(words_shown("Muted"), "sound sign beside picture in picture: whole at first");
      expect_volume_beside_pip(focused, corner, "volume, with the banner");
      pip_rest();
      pip_details();
      pass_muted_time(PIP_INFO_OPENS_MS);
      expect(ui_live_details_showing(), "sound sign beside picture in picture: Info is open");
      expect_sign_beside_pip(focused, corner, "muted icon, with Info open");
      expect(!words_shown("Muted"), "sound sign beside picture in picture: then the icon");
      ui_set_box_sound(&sound_on);
      pass_muted_time(1000);
      expect_sign_beside_pip(focused, corner, "muted, with Info open");
      expect(words_shown("Muted"), "sound sign beside picture in picture: whole over Info");
      expect_volume_beside_pip(focused, corner, "volume, with Info open");
      pip_rest();
    }
  }
  ui_set_box_sound(&sound_on);
  pip_close();
}

static void check_pip_panel_closing(void) {
  open_waiting_pip();
  ui_handle_key(UI_KEY_EXIT);
  draw_once();
  lv_area_t picture;
  expect(!ui_pip_open() && !ui_pip_video_area(&picture),
    "picture in picture panel: a close during the wait takes it away");
  open_waiting_pip();
  ui_pip_sync(&(struct ui_pip_truth){0});
  expect(!ui_pip_open(), "picture in picture panel: a channel that cannot open takes it away");
  open_waiting_pip();
  expect_pip_panel(1, 0, "at the next press of Green");
  ui_handle_key(UI_KEY_EXIT);
}

static void check_pip_panel(void) {
  check_pip_panel_opening();
  check_pip_panel_changes();
  check_pip_panel_for_a_swap();
  check_pip_panel_closing();
  ui_pip_show_window_picture();
}

static void check_pip_marks(void) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  uint8_t *const usual_frame = preview_frame;
  uint8_t *const usual_window = pip_window_frame;
  preview_frame = NULL;
  pip_window_frame = NULL;
  ui_set_pip_handlers(&pip);
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  offer_subtitles_everywhere();
  ui_set_resolution(UI_RESOLUTION_AUTOMATIC, "1080p", "1080p");
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
  check_pip_panel();
  check_pip_marks_by_focus();
  check_pip_marks_by_corner();
  check_pip_marks_in_mixed_keys();
  ui_stop_live();
  check_pip_under_info();
  check_sign_beside_pip();
  check_pip_marks_beside_subtitles();
  ui_stop_live();
  check_green_in_pip();
  ui_stop_live();
  preview_frame = usual_frame;
  pip_window_frame = usual_window;
  ui_set_pip_handlers(&(struct ui_pip_handlers){0});
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
  load_samples();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

static void capture_pip_marks_at_rest(lv_display_t *display, const char *directory) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  char name[64];
  ui_set_pip_handlers(&pip);
  offer_subtitles_everywhere();
  open_pip_at_rest();
  for (int focused = 0; focused < 2; focused++) {
    for (int dark = 0; dark < 2; dark++) {
      pip_pictures(dark);
      snprintf(name, sizeof name, "pib-%s-%s", focused ? "small" : "big", dark ? "dark" : "bright");
      capture(display, directory, name);
    }
    move_pip_focus();
  }
}

static void capture_waiting_pip(lv_display_t *display, const char *directory) {
  open_waiting_pip();
  pip_pictures(0);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
  capture(display, directory, "pib-wait-big");
  move_pip_focus();
  capture(display, directory, "pib-wait-small");
  move_pip_focus();
}

static void capture_pip_under_info(lv_display_t *display, const char *directory) {
  watch_a_long_programme();
  pip_pictures(0);
  open_info_over_pip(UI_PIP_TOP_RIGHT, 1);
  capture(display, directory, "pib-info");
  ui_pip_cover_for_swap();
  capture(display, directory, "pib-info-swap");
  ui_pip_show_window_picture();
  pip_close();
  ui_stop_live();
  load_samples();
}

static void capture_green(lv_display_t *display, const char *directory) {
  char name[64];
  for (int corner = UI_PIP_TOP_RIGHT; corner < PIP_MARKS_PLACES; corner += 2) {
    ui_set_pip_corner(corner);
    for (int focused = 1; focused >= 0; focused--) {
      ui_handle_key(UI_KEY_GREEN);
      run_for(PIP_SWAP_MS);
      snprintf(name, sizeof name, "pmk-green-%d-%s", corner, focused ? "small" : "big");
      capture(display, directory, name);
      ui_pip_show_window_picture();
      run_for(PIP_MARKS_REST_MS);
    }
  }
}

static void capture_pip_mark_states(lv_display_t *display, const char *directory) {
  char name[64];
  const struct ui_pip_handlers pip = {ignore_pip_show, cover_as_on_the_box, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  offer_subtitles_everywhere();
  pip_pictures(0);
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
  open_waiting_pip();
  run_for(400);
  capture(display, directory, "pmk-opening");
  ui_pip_show_window_picture();
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
  capture(display, directory, "pmk-rest");
  capture_green(display, directory);
  for (int corner = 0; corner < PIP_MARKS_PLACES; corner++) {
    ui_set_pip_corner(corner);
    for (int focused = 0; focused < 2; focused++) {
      ui_handle_key(UI_KEY_INFO);
      run_for(400);
      snprintf(name, sizeof name, "pmk-banner-%d-%s", corner, focused ? "small" : "big");
      capture(display, directory, name);
      move_pip_focus();
    }
  }
  watch_a_long_programme();
  pip_pictures(0);
  for (int corner = 0; corner < PIP_MARKS_PLACES; corner++) {
    for (int focused = 0; focused < 2; focused++) {
      open_info_over_pip((enum ui_pip_corner)corner, focused);
      snprintf(name, sizeof name, "pmk-info-%d-%s", corner, focused ? "small" : "big");
      capture(display, directory, name);
      pip_rest();
    }
  }
  pip_close();
  ui_stop_live();
  load_samples();
}

static void capture_picture_page(lv_display_t *display, const char *directory) {
  ui_stop_live();
  open_settings_group(SETTINGS_PICTURE_AND_SOUND);
  open_settings_row(ROW_PICTURE, "Picture");
  capture(display, directory, "pmk-picture-page");
}

static void film_pip_opening(lv_display_t *display, const char *directory) {
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  ui_watch_channel(PIP_WATCH_BIG);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_MARKS_REST_MS);
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_DOWN);
  run_for(1000);
  char name[64];
  for (int at_ms = -400; at_ms < PIP_FILM_MS - 400; at_ms += PIP_FILM_STEP_MS) {
    if (at_ms == 0) ui_handle_key(UI_KEY_GREEN);
    if (at_ms == PIP_DARK_AT_MS) preview_frame = pip_stills.big_black;
    if (at_ms == PIP_BIG_AT_MS) preview_frame = pip_stills.big_bright;
    if (at_ms == PIP_SMALL_AT_MS) ui_pip_show_window_picture();
    snprintf(name, sizeof name, "film-%03d", (at_ms + 400) / PIP_FILM_STEP_MS);
    capture_after(display, directory, name, PIP_FILM_STEP_MS);
  }
  ui_handle_key(UI_KEY_EXIT);
}

static int capture_pip_marks(lv_display_t *display, const char *directory) {
  load_samples();
  check_pip_marks();
  if (pip_load_stills(getenv("FREETVBOX_PIP_MARKS"))) {
    capture_pip_marks_at_rest(display, directory);
    capture_waiting_pip(display, directory);
    capture_pip_under_info(display, directory);
    capture_pip_mark_states(display, directory);
    capture_picture_page(display, directory);
    film_pip_opening(display, directory);
  }
  return failures ? 1 : 0;
}

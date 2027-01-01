#define PIP_FOCUS_BORDER_REST_MS 6500
#define PIP_FOCUS_BORDER_PLACES 4
#define PIP_ICON_BRIGHT 0xc0
#define HOST_WINDOW_COLOUR 0x202830U
#define PIP_DARK_AT_MS 200
#define PIP_BIG_AT_MS 1000
#define PIP_SMALL_AT_MS 1800
#define PIP_FILM_MS 3000
#define PIP_NEXT_EVENT 9390
#define PIP_INFO_OPENS_MS 1500
#define PIP_FILM_STEP_MS 40

static int pip_focus_border_saved = -1;

static void note_pip_focus_border(int shown) {
  pip_focus_border_saved = shown;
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

static int border_is(const lv_area_t *picture, uint32_t colour) {
  const int width = ui_px(2);
  for (int distance = 1; distance <= width; distance++) {
    if (!ring_is(picture, distance, colour)) return 0;
  }
  return ring_is_bare(picture, 0) && ring_is_bare(picture, width + 1);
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
  const int mark_reach = ui_px(10 + 40);
  int found = 0;
  for (int y = picture->y1; y <= picture->y2; y++) {
    for (int x = picture->x1; x <= picture->x2; x++) {
      const int on_mark = x > picture->x2 - mark_reach && y > picture->y2 - mark_reach;
      found += on_mark || composed_colour(frame, x, y) == colour;
    }
  }
  return found == (int)lv_area_get_size(picture);
}

static int panel_is_black(void) {
  lv_area_t picture;
  return ui_pip_video_area(&picture) && pixels_inside(&picture, 0x000000);
}

static int panel_is_solid(void) {
  lv_area_t picture;
  return ui_pip_video_area(&picture) && pixels_inside(&picture, COLOUR_BG);
}

static int picture_is_clear(void) {
  lv_area_t picture;
  return ui_pip_video_area(&picture) && pixels_inside(&picture, HOST_WINDOW_COLOUR);
}

static int screen_edge_is(uint32_t colour) {
  const int width = ui_px(2);
  const lv_area_t inside = {width, width, WIDTH - 1 - width, HEIGHT - 1 - width};
  for (int distance = 1; distance <= width; distance++) {
    if (!ring_is(&inside, distance, colour)) return 0;
  }
  return ring_is_bare(&inside, 0);
}

static int screen_edge_is_bare(void) {
  const lv_area_t inside = {3, 3, WIDTH - 4, HEIGHT - 4};
  for (int distance = 0; distance <= 3; distance++) {
    if (!ring_is_bare(&inside, distance)) return 0;
  }
  return 1;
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

static int icon_on_window(const lv_area_t *picture) {
  return bright_pixels(*picture) > 0;
}

static int icon_on_big_picture(void) {
  const int reach = SCREEN_PAD + ui_px(40);
  return bright_pixels((lv_area_t){SCREEN_PAD, SCREEN_PAD, reach, reach}) +
    bright_pixels((lv_area_t){SCREEN_PAD, HEIGHT - reach, reach, HEIGHT - SCREEN_PAD - 1}) > 0;
}

static void expect_pip_focus_borders(int border, int window_focused, const char *place) {
  settle(lv_display_get_default());
  lv_area_t picture;
  char check[200];
  snprintf(check, sizeof check, "picture in picture focus border %s, %s picture in focus, %s",
    border ? "on" : "off", window_focused ? "small" : "big", place);
  expect(ui_pip_video_area(&picture), check);
  expect(!grey_pixels_around(&picture), check);
  if (!border) {
    expect(border_is(&picture, COLOUR_BG) && screen_edge_is_bare(), check);
  } else if (window_focused) {
    expect(border_is(&picture, COLOUR_PRIMARY) && screen_edge_is_bare(), check);
  } else {
    expect(border_is(&picture, COLOUR_BG) && screen_edge_is(COLOUR_PRIMARY), check);
  }
  if (strcmp(place, "at rest")) return;
  strncat(check, ": the sound icon", sizeof check - strlen(check) - 1);
  expect(icon_on_window(&picture) == window_focused && icon_on_big_picture() == !window_focused,
    check);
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
  run_for(PIP_FOCUS_BORDER_REST_MS);
}

static void move_pip_focus(void) {
  ui_handle_key(UI_KEY_OK);
  run_for(PIP_FOCUS_BORDER_REST_MS);
}

static void check_pip_focus_border_states(int border) {
  open_pip_at_rest();
  for (int turn = 0; turn < 2; turn++) {
    expect_pip_focus_borders(border, 0, "at rest");
    move_pip_focus();
    expect_pip_focus_borders(border, 1, "at rest");
    move_pip_focus();
  }
}

static void check_pip_focus_border_places(void) {
  static const char *const names[PIP_FOCUS_BORDER_PLACES] = {"top left", "top right",
    "bottom right", "bottom left"};
  for (int place = 0; place < PIP_FOCUS_BORDER_PLACES; place++) {
    ui_set_pip_corner(place);
    expect_pip_focus_borders(1, 0, names[place]);
  }
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
}

static void check_pip_focus_border_changes_while_open(void) {
  for (int focused = 0; focused < 2; focused++) {
    ui_set_pip_focus_border(0);
    expect_pip_focus_borders(0, focused, "at rest");
    ui_set_pip_focus_border(1);
    expect_pip_focus_borders(1, focused, "at rest");
    move_pip_focus();
  }
}

static void draw_once(void) {
  lv_refr_now(lv_display_get_default());
}

static void expect_pip_panel(int solid, int focused, const char *when) {
  char check[200];
  snprintf(check, sizeof check, "picture in picture panel %s: %s", solid ? "solid" : "clear", when);
  draw_once();
  lv_area_t picture;
  expect(ui_pip_video_area(&picture), check);
  expect(solid ? panel_is_solid() : picture_is_clear(), check);
  expect(ring_is(&picture, 1, focused ? COLOUR_PRIMARY : COLOUR_BG) &&
    ring_is(&picture, ui_px(2), focused ? COLOUR_PRIMARY : COLOUR_BG), check);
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
  run_for(PIP_FOCUS_BORDER_REST_MS);
  expect_pip_panel(1, 0, "while no picture comes");
  ui_show_message("No signal for that channel");
  expect_pip_panel(1, 0, "with a message on the screen");
  run_for(PIP_FOCUS_BORDER_REST_MS);
  ui_handle_key(UI_KEY_OK);
  expect_pip_panel(1, 1, "with the focus on it");
  ui_handle_key(UI_KEY_GREEN);
  expect_pip_panel(1, 0, "after a swap during the wait");
  ui_handle_key(UI_KEY_GREEN);
  expect_pip_panel(1, 1, "after a second swap during the wait");
  ui_pip_show_window_picture();
  expect_pip_panel(0, 1, "in the first frame after the signal");
  lv_obj_t *const screen = lv_screen_active();
  run_for(PIP_FOCUS_BORDER_REST_MS);
  draw_once();
  lv_display_t *const display = lv_obj_get_display(screen);
  ui_pip_show_window_picture();
  expect(!display->inv_p, "picture in picture panel: a signal told again draws nothing");
}

static void check_pip_panel_changes(void) {
  open_waiting_pip();
  ui_pip_show_window_picture();
  run_for(PIP_FOCUS_BORDER_REST_MS);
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
  expect(!panel_is_solid(), "picture in picture panel: a 4:3 picture shows between its bars");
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
      ring_is(&picture, 1, corner % 2 ? COLOUR_BG : COLOUR_PRIMARY),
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

static int panel_covers_picture(void) {
  lv_area_t panel;
  lv_area_t picture;
  return ui_banner_area(&panel) && ui_pip_video_area(&picture) && panel.x1 < picture.x2 &&
    panel.x2 > picture.x1 && panel.y1 + ui_px(2) < picture.y2;
}

static void put_pip_over_live(enum ui_pip_corner corner, int focused, int bordered) {
  struct ui_pip_view view = pip_window_at(corner, focused && bordered);
  view.frame = bordered ? UI_PIP_FRAME_DARK : UI_PIP_FRAME_BARE;
  view.mark = bordered ? UI_PIP_MARK_OUTLINE_SPEAKER : UI_PIP_MARK_OUTLINE;
  ui_pip_show(&view);
}

static void open_info_over_pip(enum ui_pip_corner corner, int focused) {
  put_pip_over_live(corner, focused, 1);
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
  run_for(PIP_FOCUS_BORDER_REST_MS);
}

static void check_pip_under_info(void) {
  int overlaps = 0;
  watch_a_long_programme();
  for (int corner = 0; corner < PIP_FOCUS_BORDER_PLACES; corner++) {
    for (int focused = 0; focused < 2; focused++) {
      open_info_over_pip((enum ui_pip_corner)corner, focused);
      overlaps += panel_covers_picture();
      const uint64_t with_border = shown_panel_print();
      ui_pip_cover_for_swap();
      const uint64_t with_cover = shown_panel_print();
      ui_pip_show_window_picture();
      put_pip_over_live((enum ui_pip_corner)corner, focused, 0);
      const uint64_t with_none = shown_panel_print();
      expect(with_border && with_border == with_none,
        "picture in picture under Info: the border and the sound icon stay below the panel");
      expect(with_border == with_cover, "picture in picture under Info: so does a swap's cover");
      pip_rest();
    }
  }
  expect(overlaps > 0, "picture in picture under Info: the panel covers a part of the picture");
  put_pip_over_live(UI_PIP_TOP_RIGHT, 1, 1);
  raise_sample_notice(UI_NOTICE_REMINDER, "Starting", "Now", "Watch", "Not now");
  draw_once();
  lv_area_t picture;
  expect(ui_pip_video_area(&picture) && !ring_pixels_of(&picture, 1, COLOUR_PRIMARY),
    "picture in picture under a notice: its tint lies over the border");
  ui_hide_notice(UI_NOTICE_REMINDER);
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

static void choose_pip_focus_border(int border) {
  open_settings_group(SETTINGS_PICTURE_AND_SOUND);
  open_settings_row(ROW_PICTURE, "Picture");
  open_settings_row(ROW_PIP_FOCUS_BORDER, "Show picture in picture focus border");
  expect(ui_settings_row() == border,
    "picture in picture focus border: the page opens on the choice in use");
  press(border ? UI_KEY_UP : UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect_page_title("Picture");
  expect(pip_focus_border_saved == border, "picture in picture focus border: OK saves the choice");
}

static void check_pip_focus_border(lv_display_t *display, const char *directory) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  uint8_t *const usual_frame = preview_frame;
  uint8_t *const usual_window = pip_window_frame;
  preview_frame = NULL;
  pip_window_frame = NULL;
  ui_set_pip_handlers(&pip);
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_set_settings_handlers(&(struct ui_settings_handlers){
    .set_pip_focus_border = note_pip_focus_border});
  offer_subtitles_everywhere();
  ui_set_resolution(UI_RESOLUTION_AUTOMATIC, "1080p", "1080p");
  ui_set_pip_corner(UI_PIP_TOP_RIGHT);
  check_pip_panel();
  check_pip_focus_border_states(1);
  check_pip_focus_border_places();
  check_pip_focus_border_changes_while_open();
  ui_stop_live();
  choose_pip_focus_border(0);
  capture(display, directory, "pib-1-row-off");
  check_pip_focus_border_states(0);
  ui_stop_live();
  choose_pip_focus_border(1);
  capture(display, directory, "pib-2-row-on");
  press(UI_KEY_OK, 1);
  capture(display, directory, "pib-3-page");
  check_pip_focus_border_states(1);
  ui_stop_live();
  check_pip_under_info();
  ui_stop_live();
  preview_frame = usual_frame;
  pip_window_frame = usual_window;
  ui_set_pip_handlers(&(struct ui_pip_handlers){0});
  ui_set_settings_handlers(&(struct ui_settings_handlers){0});
  load_samples();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

static void capture_pip_focus_border_pictures(lv_display_t *display, const char *directory) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  char name[64];
  ui_set_pip_handlers(&pip);
  offer_subtitles_everywhere();
  open_pip_at_rest();
  for (int focused = 0; focused < 2; focused++) {
    for (int border = 1; border >= 0; border--) {
      ui_set_pip_focus_border(border);
      for (int dark = 0; dark < 2; dark++) {
        pip_pictures(dark);
        snprintf(name, sizeof name, "pib-%s-%s-%s", border ? "on" : "off",
          focused ? "small" : "big", dark ? "dark" : "bright");
        capture(display, directory, name);
      }
    }
    move_pip_focus();
  }
}

static void capture_waiting_pip(lv_display_t *display, const char *directory) {
  ui_set_pip_focus_border(1);
  open_waiting_pip();
  pip_pictures(0);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_FOCUS_BORDER_REST_MS);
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

static void film_pip_opening(lv_display_t *display, const char *directory) {
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  ui_watch_channel(PIP_WATCH_BIG);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(PIP_FOCUS_BORDER_REST_MS);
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

static int capture_pip_focus_border(lv_display_t *display, const char *directory) {
  load_samples();
  check_pip_focus_border(display, directory);
  if (pip_load_stills(getenv("FREETVBOX_PIP_FOCUS_BORDER"))) {
    capture_pip_focus_border_pictures(display, directory);
    capture_waiting_pip(display, directory);
    capture_pip_under_info(display, directory);
    film_pip_opening(display, directory);
  }
  return failures ? 1 : 0;
}

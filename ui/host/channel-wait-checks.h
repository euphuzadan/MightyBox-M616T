struct wait_step {
  const char *name;
  enum ui_channel_scan_stage stage;
  int checked;
  int checked_total;
  int scanned;
  int scanned_total;
  const char *words;
};

static const struct wait_step wait_steps[] = {
  {"started", UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 0, 0, 0, 0, "Checking frequencies"},
  {"checking", UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 9, 32, 0, 0, "Checking frequencies: 9 of 32"},
  {"checking-half", UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 16, 32, 0, 0,
    "Checking frequencies: 16 of 32"},
  {"checked", UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 32, 32, 0, 0, "Checking frequencies: 32 of 32"},
  {"scanning-start", UI_CHANNEL_SCAN_SCANNING, 32, 32, 0, 0, "Reading channels"},
  {"scanning", UI_CHANNEL_SCAN_SCANNING, 32, 32, 4, 5, "Reading channels: 4 of 5"},
  {"scanning-again", UI_CHANNEL_SCAN_SCANNING, 32, 32, 3, 5, "Reading channels: 3 of 5"},
  {"comparing", UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 1, 6, 5, 5, "Comparing signals: 1 of 6"},
  {"adding", UI_CHANNEL_SCAN_ADDING_CHANNELS, 6, 6, 5, 5, "Adding channels"},
};

#define WAIT_STEPS (sizeof wait_steps / sizeof wait_steps[0])
#define WAIT_PARTS 5
#define WAIT_STATUS 3

static struct ui_status waiting_status(const struct wait_step *step) {
  struct ui_status status = sample_status();
  status.no_tv_channels = 1;
  status.signal.count = 0;
  status.sensors.guide_days = -1;
  status.channel_scan.stage = step->stage;
  status.channel_scan.frequencies_checked = step->checked;
  status.channel_scan.frequencies_total = step->checked_total;
  status.channel_scan.muxes_scanned = step->scanned;
  status.channel_scan.muxes_total = step->scanned_total;
  return status;
}

static void find_wait_parts(lv_obj_t *parts[WAIT_PARTS]) {
  lv_obj_t *title = label_starting(lv_screen_active(), "Scanning for channels");
  for (int i = 0; i < WAIT_PARTS; i++) {
    parts[i] = title ? lv_obj_get_child(lv_obj_get_parent(title), i) : NULL;
  }
}

static void check_wait_place(const char *name, lv_point_t places[WAIT_PARTS], int first) {
  lv_obj_t *parts[WAIT_PARTS];
  find_wait_parts(parts);
  for (int i = 0; i < WAIT_PARTS; i++) {
    expect(parts[i] && lv_obj_is_visible(parts[i]), name);
    if (!parts[i]) continue;
    lv_area_t area;
    lv_obj_get_coords(parts[i], &area);
    if (first) places[i] = (lv_point_t){area.x1, area.y1};
    expect((i == WAIT_STATUS || places[i].x == area.x1) && places[i].y == area.y1,
      "channel scan: a part of the page moves when the numbers change");
    expect(area.x2 < WIDTH && area.y2 < HEIGHT, "channel scan: a part is outside the screen");
  }
}

static int wait_status_x(int checked) {
  const struct ui_status status = waiting_status(&(struct wait_step){
    .stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, .checked = checked, .checked_total = 32});
  ui_update(&status);
  lv_obj_t *parts[WAIT_PARTS];
  find_wait_parts(parts);
  if (!parts[WAIT_STATUS]) return -1;
  lv_obj_update_layout(parts[WAIT_STATUS]);
  return lv_obj_get_x(parts[WAIT_STATUS]);
}

static int wait_progress(void) {
  lv_obj_t *parts[WAIT_PARTS];
  find_wait_parts(parts);
  return parts[2] ? (int)lv_bar_get_value(parts[2]) : -1;
}

static void check_wait_steps(lv_display_t *display, const char *directory, const char *page,
  lv_point_t places[WAIT_PARTS], int first_page) {
  int before = -1;
  for (size_t i = 0; i < WAIT_STEPS; i++) {
    const struct ui_status status = waiting_status(&wait_steps[i]);
    ui_update(&status);
    char name[UI_TEXT];
    snprintf(name, sizeof name, "channel-wait-%s-%s", page, wait_steps[i].name);
    capture(display, directory, name);
    expect(text_starts_shown(lv_screen_active(), wait_steps[i].words), name);
    expect(text_starts_shown(lv_screen_active(), "About 5 minutes. You can use Games and Settings"), name);
    check_wait_place(name, places, first_page && !i);
    expect(wait_progress() >= before, "channel scan: the progress line goes back");
    before = wait_progress();
  }
  expect(before > 900 && before < 1000, "channel scan: the progress line is full too early");
}

static void check_scan_end(const char *title, const char *detail) {
  lv_obj_t *parts[WAIT_PARTS];
  find_wait_parts(parts);
  expect(!parts[0], "channel scan: the page still says that a scan runs after it ends");
  expect(text_starts_shown(lv_screen_active(), title), title);
  expect(text_starts_shown(lv_screen_active(), detail), detail);
}

static void check_scan_ends(lv_display_t *display, const char *directory, const char *page) {
  struct ui_status status = waiting_status(&wait_steps[WAIT_STEPS - 1]);
  char name[UI_TEXT];
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.no_signal = 1;
  ui_update(&status);
  snprintf(name, sizeof name, "channel-wait-%s-no-signal", page);
  capture(display, directory, name);
  check_scan_end("No TV signal found", "Check the aerial cable");
  status.channel_scan.no_signal = 0;
  status.channel_scan.weak_count = 3;
  ui_update(&status);
  status.channel_scan.stage = UI_CHANNEL_SCAN_FAILED;
  ui_update(&status);
  snprintf(name, sizeof name, "channel-wait-%s-stopped", page);
  capture(display, directory, name);
  check_scan_end("The scan did not finish", "Try");
  status.channel_scan.refusal = UI_CHANNEL_SCAN_RECORDING_SOON;
  status.channel_scan.stage = UI_CHANNEL_SCAN_IDLE;
  ui_update(&status);
  status.channel_scan.stage = UI_CHANNEL_SCAN_FAILED;
  ui_update(&status);
  snprintf(name, sizeof name, "channel-wait-%s-recording-soon", page);
  capture(display, directory, name);
  check_scan_end("A recording starts soon", "It starts before a scan could finish.");
  status.channel_scan.refusal = UI_CHANNEL_SCAN_ALLOWED;
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  ui_update(&status);
  snprintf(name, sizeof name, "channel-wait-%s-weak-only", page);
  capture(display, directory, name);
  check_scan_end("No TV channels found", "3 weak channel groups");
}

static int live_row_focused(const char *channel) {
  lv_obj_t *name = label_starting(lv_screen_active(), channel);
  return name && lv_color_eq(lv_obj_get_style_bg_color(lv_obj_get_parent(name), 0),
    lv_color_hex(COLOUR_PRIMARY));
}

#define GHOST_SLOTS 6
#define GHOST_PIECES 5

struct row_shape {
  lv_area_t row;
  lv_area_t pieces[GHOST_PIECES];
};

static lv_area_t area_of(lv_obj_t *object) {
  lv_area_t area;
  lv_obj_get_coords(object, &area);
  return area;
}

static lv_area_t ink_of(lv_obj_t *label) {
  lv_area_t area = area_of(label);
  const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
  lv_point_t size;
  lv_text_get_size(&size, lv_label_get_text(label), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  if (lv_obj_get_style_text_align(label, 0) == LV_TEXT_ALIGN_RIGHT) area.x1 = area.x2 - size.x + 1;
  else area.x2 = area.x1 + size.x - 1;
  area.y1 += ui_capital_top(font);
  area.y2 = area.y1 + ui_capital_height(font) - 1;
  return area;
}

static struct row_shape ghost_shape(lv_obj_t *row) {
  struct row_shape shape = {.row = area_of(row)};
  for (int i = 0; i < GHOST_PIECES; i++) shape.pieces[i] = area_of(lv_obj_get_child(row, i));
  return shape;
}

static struct row_shape real_shape(lv_obj_t *row, int with_logo) {
  struct row_shape shape = {.row = area_of(row)};
  lv_obj_t *badge = lv_obj_get_child(row, 0);
  shape.pieces[0] = with_logo ? area_of(badge) : ink_of(badge);
  for (int i = 1; i < 4; i++) shape.pieces[i] = ink_of(lv_obj_get_child(row, i));
  shape.pieces[4] = area_of(lv_obj_get_child(row, 4));
  return shape;
}

static int differs(const lv_area_t *a, const lv_area_t *b) {
  return a->x1 != b->x1 || a->y1 != b->y1 || a->x2 != b->x2 || a->y2 != b->y2;
}

static lv_obj_t *live_list(void) {
  lv_obj_t *empty = lv_obj_get_parent(lv_obj_get_parent(label_starting(lv_screen_active(),
    "Scanning for channels")));
  return lv_obj_get_parent(empty);
}

static void check_ghosts_match(lv_display_t *display, const char *directory, int with_logos) {
  static const struct ui_channel channels[] = {
    {2, "ABC TV", "Now: ABC News at Seven", "Next: Gardening Australia", "", UI_DEFINITION_SD,
      AIRING(12, 30)},
    {3, "SBS", "Now: SBS World News", "Next: Mastermind", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {7, "7 Sydney", "Now: Home and Away", "Next: The Chase Australia", "", UI_DEFINITION_SD,
      AIRING(12, 30)},
    {9, "9HD Sydney", "Now: A Current Affair", "Next: The Block", "", UI_DEFINITION_HD,
      AIRING(12, 30)},
    {10, "10 HD", "Now: Deal or No Deal", "Next: 10 News", "", UI_DEFINITION_HD, AIRING(12, 30)},
    {20, "ABC HD", "Now: ABC News at Seven", "Next: Gardening Australia", "", UI_DEFINITION_HD,
      AIRING(12, 30)},
    {22, "ABC Kids", "Now: Bluey", "Next: Peppa Pig", "", UI_DEFINITION_SD, AIRING(12, 30)},
  };
  static uint32_t pixels[256 * 256];
  static struct ui_channel_logo logos[7];
  for (int i = 0; i < 7; i++) {
    logos[i] = (struct ui_channel_logo){channels[i].number, pixels, pixels, pixels};
  }
  char name[UI_TEXT];
  go_to_rail(RAIL_LIVE);
  ui_set_channels(NULL, 0);
  ui_set_channel_logos(logos, with_logos ? 7 : 0);
  struct ui_status status = waiting_status(&(struct wait_step){.stage = UI_CHANNEL_SCAN_IDLE});
  ui_update(&status);
  status = waiting_status(&wait_steps[2]);
  ui_update(&status);
  snprintf(name, sizeof name, "channel-rows-ghosts%s", with_logos ? "-logos" : "");
  capture(display, directory, name);
  lv_obj_t *list = live_list();
  lv_obj_t *empty = lv_obj_get_child(list, 0);
  lv_obj_t *ghosts = lv_obj_get_child(empty, (int32_t)lv_obj_get_child_count(empty) - 1);
  struct row_shape before[GHOST_SLOTS];
  for (int slot = 0; slot < GHOST_SLOTS; slot++) {
    lv_obj_t *row = lv_obj_get_child(ghosts, slot);
    before[slot] = ghost_shape(row);
    expect(lv_obj_is_visible(row) == (slot >= 2), "ghost rows: they start at the third row");
  }
  lv_obj_t *parts[WAIT_PARTS];
  find_wait_parts(parts);
  for (int i = 0; i < WAIT_PARTS; i++) {
    expect(area_of(parts[i]).y2 < before[2].row.y1, "ghost rows: the heading ends above them");
  }
  status = waiting_status(&wait_steps[WAIT_STEPS - 1]);
  ui_update(&status);
  ui_set_channels(channels, 7);
  status.no_tv_channels = 0;
  ui_update(&status);
  snprintf(name, sizeof name, "channel-rows-real%s", with_logos ? "-logos" : "");
  capture(display, directory, name);
  for (int slot = 0; slot < GHOST_SLOTS; slot++) {
    const struct row_shape after = real_shape(lv_obj_get_child(list, slot + 1), with_logos);
    expect(!differs(&before[slot].row, &after.row), "ghost rows: a real row takes the same place");
    for (int i = 0; i < GHOST_PIECES; i++) {
      if (!differs(&before[slot].pieces[i], &after.pieces[i])) continue;
      const lv_area_t *a = &before[slot].pieces[i];
      const lv_area_t *b = &after.pieces[i];
      printf("ghost %d.%d: %d,%d-%d,%d real %d,%d-%d,%d\n", slot, i, (int)a->x1, (int)a->y1,
        (int)a->x2, (int)a->y2, (int)b->x1, (int)b->y1, (int)b->x2, (int)b->y2);
      expect(0, "ghost rows: a real part takes the same place");
    }
  }
  ui_set_channels(NULL, 0);
  ui_set_channel_logos(NULL, 0);
}

static void check_partial_rows(lv_display_t *display, const char *directory) {
  struct ui_status status = waiting_status(&wait_steps[WAIT_STEPS - 1]);
  const struct ui_channel three[] = {{2, "ABC TV", "", "", "", UI_DEFINITION_SD, NOT_AIRING},
    {3, "SBS", "", "", "", UI_DEFINITION_SD, NOT_AIRING},
    {7, "7 Sydney", "", "", "", UI_DEFINITION_SD, NOT_AIRING}};
  status.guide.updated_at = 0;
  ui_update(&status);
  ui_set_channels(three, 3);
  status.no_tv_channels = 0;
  ui_update(&status);
  capture(display, directory, "channel-rows-no-guide-yet");
  lv_obj_t *name = label_starting(lv_screen_active(), "ABC TV");
  const int top = area_of(name).y1;
  expect(!label_starting(lv_screen_active(), "No "), "ghost rows: no other words show under them");
  press(UI_KEY_RIGHT, 1);
  capture(display, directory, "channel-rows-no-guide-yet-focus");
  press(UI_KEY_LEFT, 1);
  struct ui_channel shows[3];
  memcpy(shows, three, sizeof shows);
  for (int i = 0; i < 3; i++) snprintf(shows[i].now, sizeof shows[i].now, "Now: News");
  ui_set_channels(shows, 3);
  settle(display);
  expect(area_of(label_starting(lv_screen_active(), "ABC TV")).y1 == top,
    "ghost rows: a name stays in place when its programme arrives");
  ui_set_channels(three, 3);
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.channels_after = 3;
  status.guide.updated_at = status.now;
  ui_update(&status);
  capture(display, directory, "channel-rows-guide-done");
  expect(area_of(label_starting(lv_screen_active(), "ABC TV")).y1 > top,
    "ghost rows: a channel with no programmes has its name in the middle after the guide");
  ui_set_channels(NULL, 0);
}

static void check_first_channels(lv_display_t *display, const char *directory) {
  static const struct ui_channel late_first[] = {
    {7, "7 Sydney", "Now: Home and Away", "Next: The Chase Australia", "", UI_DEFINITION_SD,
      AIRING(12, 30)},
    {9, "9HD Sydney", "Now: A Current Affair", "Next: The Block", "", UI_DEFINITION_HD,
      AIRING(12, 30)},
  };
  static const struct ui_channel all[] = {
    {2, "ABC TV", "Now: ABC News at Seven", "Next: Gardening Australia", "", UI_DEFINITION_SD,
      AIRING(12, 30)},
    {7, "7 Sydney", "Now: Home and Away", "Next: The Chase Australia", "", UI_DEFINITION_SD,
      AIRING(12, 30)},
    {9, "9HD Sydney", "Now: A Current Affair", "Next: The Block", "", UI_DEFINITION_HD,
      AIRING(12, 30)},
  };
  struct ui_status status = waiting_status(&wait_steps[WAIT_STEPS - 1]);
  go_to_rail(RAIL_LIVE);
  ui_update(&status);
  ui_set_channels(late_first, 2);
  status.no_tv_channels = 0;
  ui_update(&status);
  expect(text_starts_shown(lv_screen_active(), "7 Sydney"),
    "channel scan: Live TV lists the first channels before the scan ends");
  expect(!label_starting(lv_screen_active(), "Scanning for channels"),
    "channel scan: the list takes the place of the page");
  ui_set_channels(all, 3);
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.channels_after = 3;
  ui_update(&status);
  capture(display, directory, "channel-wait-live-found");
  press(UI_KEY_RIGHT, 1);
  capture(display, directory, "channel-wait-live-found-first");
  expect(live_row_focused("ABC TV"), "channel scan: the first channel is in focus");
  ui_set_channels(late_first, 2);
  expect(live_row_focused("7 Sydney"), "channel scan: a gone channel moves the focus");
  ui_set_channels(all, 3);
  expect(live_row_focused("7 Sydney"), "channel scan: a new channel does not move a person's focus");
  ui_set_channels(NULL, 0);
}

static int scan_starts;
static int scan_stops;

static void note_scan_start(void) {
  scan_starts++;
}

static void note_scan_stop(void) {
  scan_stops++;
}

static struct ui_status show_wait(enum ui_channel_scan_stage stage) {
  const struct ui_status status = waiting_status(&(struct wait_step){
    .stage = stage, .checked = 16, .checked_total = 32, .scanned = 1, .scanned_total = 5});
  ui_update(&status);
  return status;
}

static void expect_question(int open, const char *check) {
  expect(ui_confirm_open() == open, check);
}

static void check_scan_start_key(lv_display_t *display, const char *directory, const char *page) {
  static const enum ui_channel_scan_refusal refusals[] = {UI_CHANNEL_SCAN_RECORDING_NOW,
    UI_CHANNEL_SCAN_RECORDING_SOON};
  static const char *const reasons[] = {"A recording is in progress", "A recording starts soon"};
  struct ui_status status = show_wait(UI_CHANNEL_SCAN_IDLE);
  char name[UI_TEXT];
  snprintf(name, sizeof name, "channel-wait-%s-start", page);
  capture(display, directory, name);
  expect(text_starts_shown(lv_screen_active(), "Scan for channels"), name);
  scan_starts = 0;
  press(UI_KEY_OK, 1);
  expect(scan_starts == 1, "channel scan: OK on No TV channels starts the scan");
  show_wait(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES);
  expect(text_starts_shown(lv_screen_active(), "Scanning for channels"),
    "channel scan: the page changes in place");
  press(UI_KEY_OK, 2);
  expect(scan_starts == 1, "channel scan: a second OK does nothing");
  expect_question(0, "channel scan: a second OK asks nothing");
  for (int i = 0; i < 2; i++) {
    status.channel_scan.stage = UI_CHANNEL_SCAN_FAILED;
    status.channel_scan.refusal = refusals[i];
    show_wait(UI_CHANNEL_SCAN_IDLE);
    ui_update(&status);
    expect(text_starts_shown(lv_screen_active(), reasons[i]), reasons[i]);
    press(UI_KEY_OK, 1);
    expect(scan_starts == i + 2, "channel scan: OK scans again after a refusal");
  }
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.refusal = UI_CHANNEL_SCAN_ALLOWED;
  status.channel_scan.no_signal = 1;
  ui_update(&status);
  press(UI_KEY_OK, 1);
  expect(scan_starts == 4, "channel scan: OK scans again after no signal");
}

static void check_scan_stop_key(lv_display_t *display, const char *directory, const char *page) {
  static const enum ui_channel_scan_stage stages[] = {UI_CHANNEL_SCAN_CHECKING_FREQUENCIES,
    UI_CHANNEL_SCAN_SCANNING};
  char name[UI_TEXT];
  scan_stops = 0;
  for (int i = 0; i < 2; i++) {
    show_wait(stages[i]);
    expect(colour_hint_shown("Stop scanning"), "channel scan: the page has the Stop key");
    press(UI_KEY_RED, 1);
    expect_question(1, "channel scan: Red asks before it stops");
    expect(scan_stops == i, "channel scan: the scan goes on while the question is open");
    snprintf(name, sizeof name, "channel-wait-%s-stop-question-%d", page, i);
    capture(display, directory, name);
    press(UI_KEY_OK, 1);
    expect_question(0, "channel scan: OK keeps scanning");
    expect(scan_stops == i, "channel scan: Keep scanning is in focus first");
    press(UI_KEY_RED, 1);
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_BACK, 1);
    expect(!ui_confirm_open() && scan_stops == i, "channel scan: Back keeps scanning");
    press(UI_KEY_RED, 1);
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_OK, 2);
    expect(!ui_confirm_open() && scan_stops == i + 1, "channel scan: Stop scanning stops once");
  }
  static const enum ui_channel_scan_stage ends[] = {UI_CHANNEL_SCAN_ADDING_CHANNELS,
    UI_CHANNEL_SCAN_DONE, UI_CHANNEL_SCAN_FAILED, UI_CHANNEL_SCAN_IDLE};
  for (int i = 0; i < 4; i++) {
    show_wait(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES);
    press(UI_KEY_RED, 1);
    show_wait(ends[i]);
    expect_question(0, "channel scan: the question closes when the scan can no longer stop");
    expect(!colour_hint_shown("Stop scanning"), "channel scan: the Stop key goes with it");
    press(UI_KEY_RED, 1);
    expect_question(0, "channel scan: Red asks nothing after that");
  }
  struct ui_status status = show_wait(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES);
  status.channel_scan.stopping = 1;
  ui_update(&status);
  expect(text_starts_shown(lv_screen_active(), "Stopping the scan"),
    "channel scan: the page says that the scan stops");
  expect(!colour_hint_shown("Stop scanning"), "channel scan: a scan stops once");
  expect(scan_stops == 2, "channel scan: nothing else stops the scan");
}

static void check_scan_leaves(void) {
  show_wait(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES);
  scan_stops = 0;
  press(UI_KEY_BACK, 1);
  press(UI_KEY_MENU, 1);
  press(UI_KEY_STOP, 1);
  expect(!scan_stops && !ui_confirm_open(), "channel scan: Back, Menu and Stop leave it alone");
}

static void check_scan_lock(void) {
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  show_wait(UI_CHANNEL_SCAN_IDLE);
  scan_starts = 0;
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing() && !scan_starts, "channel scan: the Settings lock covers OK");
  press(UI_KEY_BACK, 1);
  expect(!ui_pin_showing() && !scan_starts, "channel scan: no PIN, no scan");
  press(UI_KEY_OK, 1);
  type_pin("1234");
  expect(scan_starts == 1, "channel scan: the PIN starts it");
  show_wait(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES);
  press(UI_KEY_RED, 1);
  expect(ui_pin_showing() && !ui_confirm_open(), "channel scan: the Settings lock covers Red");
  type_pin("1234");
  expect_question(1, "channel scan: the PIN leads to the question");
  press(UI_KEY_BACK, 1);
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
}

static void open_first_scan_page(struct ui_status *status) {
  status->no_tv_channels = 1;
  ui_set_games_menu(0);
  open_scan_with(status);
}

static void check_first_scan_page(lv_display_t *display, const char *directory) {
  struct ui_status status = waiting_status(&(struct wait_step){.stage = UI_CHANNEL_SCAN_IDLE});
  open_first_scan_page(&status);
  capture(display, directory, "channel-wait-page-arrival");
  expect(text_starts_shown(lv_screen_active(), "Connect an aerial first."),
    "scan page: with no channels it names the aerial");
  scan_starts = 0;
  press(UI_KEY_OK, 1);
  expect(scan_starts == 1 && ui_notice_shown() == UI_NOTICE_NONE,
    "scan page: with no channels OK starts at once, as on Live TV");
  int before = -1;
  for (size_t i = 0; i < WAIT_STEPS; i++) {
    status = waiting_status(&wait_steps[i]);
    ui_update(&status);
    char name[UI_TEXT];
    snprintf(name, sizeof name, "channel-wait-page-%s", wait_steps[i].name);
    capture(display, directory, name);
    expect(text_starts_shown(lv_screen_active(), wait_steps[i].words), name);
    expect(!text_starts_shown(lv_screen_active(), "Scan now"), "scan page: no row to press");
    expect(colour_hint_shown("Stop scanning") == (wait_steps[i].stage != UI_CHANNEL_SCAN_ADDING_CHANNELS),
      "scan page: the Stop key is there until the last step");
    expect(wait_progress() >= before, "scan page: the progress line goes back");
    before = wait_progress();
  }
  press(UI_KEY_OK, 1);
  expect(scan_starts == 1, "scan page: OK during a scan does nothing");
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.channels_after = 50;
  status.recordings_wait = 1;
  ui_update(&status);
  capture(display, directory, "channel-wait-page-found");
  expect(text_starts_shown(lv_screen_active(), "50 channels"), "scan page: the count");
  expect(text_starts_shown(lv_screen_active(), "Importing recordings is unavailable"),
    "scan page: it names the recordings on the drive");
  status.recordings_wait = 0;
  status.channel_scan.weak_count = 2;
  ui_update(&status);
  capture(display, directory, "channel-wait-page-weak");
  status.channel_scan.weak_count = 0;
  status.channel_scan.stage = UI_CHANNEL_SCAN_IDLE;
  ui_update(&status);
  go_to_rail(RAIL_LIVE);
}

static void check_scan_end_message(lv_display_t *display, const char *directory) {
  struct ui_status status = waiting_status(&wait_steps[WAIT_STEPS - 1]);
  go_to_rail(RAIL_LIVE);
  ui_update(&status);
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.channels_after = 50;
  status.recordings_wait = 1;
  ui_update(&status);
  capture(display, directory, "channel-wait-live-end-message");
  expect(text_starts_shown(lv_screen_active(), "50 channels found. Importing recordings is unavailable"),
    "channel scan: the end names the recordings on the drive");
  run_for(11000);
  ui_update(&status);
  expect(!text_starts_shown(lv_screen_active(), "50 channels found"),
    "channel scan: the message shows once");
  status.recordings_wait = 0;
  status.channel_scan.stage = UI_CHANNEL_SCAN_IDLE;
  ui_update(&status);
}

static void check_second_scan_progress(void) {
  struct ui_status status = sample_status();
  status.channel_scan.stage = UI_CHANNEL_SCAN_ADDING_CHANNELS;
  ui_set_games_menu(0);
  open_scan_with(&status);
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  go_to_rail(RAIL_LIVE);
  ui_update(&status);
  status.channel_scan.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  status.channel_scan.frequencies_checked = 8;
  status.channel_scan.frequencies_total = 32;
  open_scan_with(&status);
  run_for(1000);
  expect(wait_progress() == 200, "scan page: a second scan starts its progress line again");
  status.channel_scan.stage = UI_CHANNEL_SCAN_IDLE;
  ui_update(&status);
  go_to_rail(RAIL_LIVE);
}

static void check_scan_page_stop(lv_display_t *display, const char *directory) {
  struct ui_status status = sample_status();
  status.channel_scan.stage = UI_CHANNEL_SCAN_SCANNING;
  status.channel_scan.channels_before = 38;
  status.channel_scan.muxes_scanned = 3;
  status.channel_scan.muxes_total = 7;
  scan_stops = 0;
  ui_set_games_menu(0);
  open_scan_with(&status);
  capture(display, directory, "channel-wait-settings-scanning");
  expect(colour_hint_shown("Stop scanning"), "scan page: it has the Stop key");
  press(UI_KEY_RED, 1);
  expect(text_starts_shown(lv_screen_active(), "Your channels stay as they are"),
    "scan page: the question says that the channels stay");
  capture(display, directory, "channel-wait-settings-question");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(scan_stops == 1, "scan page: Stop scanning stops the scan");
  status.channel_scan = (struct ui_channel_scan_status){.stopped = 1};
  ui_update(&status);
  capture(display, directory, "channel-wait-settings-stopped");
  expect(text_starts_shown(lv_screen_active(), "Scan stopped"),
    "scan page: it says that the scan was stopped");
  expect(!colour_hint_shown("Stop scanning"), "scan page: the Stop key goes with the scan");
  status.channel_scan.stopped = 0;
  ui_update(&status);
}

static void check_channel_wait(lv_display_t *display, const char *directory) {
  ui_set_channel_scan_handlers(&(struct ui_channel_scan_handlers){note_scan_start,
    note_scan_stop});
  static const struct ui_guide empty_guide;
  lv_point_t places[WAIT_PARTS];
  lv_point_t guide_places[WAIT_PARTS];
  const struct ui_status idle = waiting_status(&(struct wait_step){.stage = UI_CHANNEL_SCAN_IDLE});
  ui_show_home();
  ui_set_games_menu(1);
  ui_set_channels(NULL, 0);
  ui_set_guide(&empty_guide);
  check_wait_steps(display, directory, "live", places, 1);
  const int status_x = wait_status_x(0);
  for (int checked = 1; checked <= 32; checked++) {
    expect(wait_status_x(checked) == status_x,
      "channel scan: the count moves sideways when it changes");
  }
  ui_set_games_menu(0);
  const struct ui_status no_games = waiting_status(&wait_steps[2]);
  ui_update(&no_games);
  capture(display, directory, "channel-wait-live-no-games");
  expect(text_starts_shown(lv_screen_active(), "About 5 minutes. You can use Settings"),
    "channel scan: the hint names Games only when Games is in the menu");
  ui_set_games_menu(1);
  check_scan_ends(display, directory, "live");
  check_scan_start_key(display, directory, "live");
  check_scan_stop_key(display, directory, "live");
  check_scan_lock();
  press(UI_KEY_DOWN, 1);
  ui_update(&idle);
  check_wait_steps(display, directory, "guide", guide_places, 1);
  check_scan_ends(display, directory, "guide");
  check_scan_start_key(display, directory, "guide");
  check_scan_stop_key(display, directory, "guide");
  check_scan_leaves();
  check_ghosts_match(display, directory, 0);
  check_ghosts_match(display, directory, 1);
  check_partial_rows(display, directory);
  check_first_channels(display, directory);
  check_scan_end_message(display, directory);
  ui_update(&idle);
  ui_show_home();
}

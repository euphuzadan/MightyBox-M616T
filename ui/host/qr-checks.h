#define QR_QUIET_MODULES 2
#define QR_CENTRE_SLACK 1
#define QR_YOUR_STREAMS_ROW 1

struct qr_margins {
  int left;
  int right;
  int top;
  int bottom;
};

static uint32_t qr_pixel(int x, int y) {
  return box_layer[(size_t)y * WIDTH + (size_t)x];
}

static int qr_is(int x, int y, uint32_t colour) {
  return x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT && qr_pixel(x, y) == (0xff000000U | colour);
}

static lv_obj_t *qr_shown_in(lv_obj_t *object) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
  if (lv_obj_check_type(object, &lv_qrcode_class)) return object;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = count; i > 0; i--) {
    lv_obj_t *found = qr_shown_in(lv_obj_get_child(object, (int32_t)i - 1));
    if (found) return found;
  }
  return NULL;
}

static lv_obj_t *qr_page_heading(lv_obj_t *object, const char *title) {
  if (!heading_shown(object, title)) return NULL;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *found = qr_page_heading(lv_obj_get_child(object, (int32_t)i), title);
    if (found) return found;
  }
  return object;
}

static lv_obj_t *qr_on_screen(void) {
  lv_obj_t *over = qr_shown_in(lv_layer_top());
  return over ? over : qr_shown_in(lv_screen_active());
}

static int qr_background_run(int x, int y, int step_x, int step_y) {
  int run = 0;
  while (qr_is(x + step_x * run, y + step_y * run, COLOUR_BG)) run++;
  return run;
}

static int qr_module_px(const lv_area_t *code) {
  int run = 0;
  while (qr_is(code->x1 + run, code->y1 + run, COLOUR_TEXT_1)) run++;
  return run;
}

static struct qr_margins qr_measure(const lv_area_t *code) {
  const int middle_x = (code->x1 + code->x2) / 2;
  const int middle_y = (code->y1 + code->y2) / 2;
  return (struct qr_margins){
    qr_background_run(code->x1 - 1, middle_y, -1, 0),
    qr_background_run(code->x2 + 1, middle_y, 1, 0),
    qr_background_run(middle_x, code->y1 - 1, 0, -1),
    qr_background_run(middle_x, code->y2 + 1, 0, 1),
  };
}

static int qr_corners_lit(const lv_area_t *code) {
  return qr_is(code->x1, code->y1, COLOUR_TEXT_1) && qr_is(code->x2, code->y1, COLOUR_TEXT_1) &&
    qr_is(code->x1, code->y2, COLOUR_TEXT_1);
}

static int qr_code_area(const char *name, lv_area_t *code) {
  lv_obj_t *shown = qr_on_screen();
  if (!shown) {
    fprintf(stderr, "FAIL: %s shows no QR code\n", name);
    failures++;
    return 0;
  }
  lv_obj_get_coords(shown, code);
  if (qr_corners_lit(code)) return 1;
  fprintf(stderr, "FAIL: %s: the QR code does not fill its own area\n", name);
  failures++;
  return 0;
}

static void capture_boxed_qr(lv_display_t *display, const char *directory, const char *name,
  const char *title) {
  capture(display, directory, name);
  lv_area_t code;
  if (!qr_code_area(name, &code)) return;
  lv_area_t text;
  lv_obj_get_coords(qr_page_heading(lv_screen_active(), title), &text);
  const struct qr_margins margin = qr_measure(&code);
  const int module = qr_module_px(&code);
  printf("QR BOX %s left=%d right=%d top=%d bottom=%d module=%d code_x=%d text_x=%d\n", name,
    margin.left, margin.right, margin.top, margin.bottom, module, code.x1, text.x1);
  expect(margin.left == margin.right && margin.left == margin.top &&
    margin.left == margin.bottom, "QR box: the margin is the same on all four sides");
  expect(margin.left >= QR_QUIET_MODULES * module, "QR box: the margin is a quiet zone");
  expect(code.x1 == text.x1, "QR box: the code starts at the left edge of the text");
}

static void check_open_qr(const char *name) {
  lv_area_t code;
  if (!qr_code_area(name, &code)) return;
  const struct qr_margins margin = qr_measure(&code);
  const int quiet = QR_QUIET_MODULES * qr_module_px(&code);
  expect(margin.left >= quiet && margin.right >= quiet && margin.top >= quiet &&
    margin.bottom >= quiet, "QR page: a quiet zone is round the code");
}

static void check_centred_qr(const char *name) {
  check_open_qr(name);
  lv_area_t code;
  if (!qr_code_area(name, &code)) return;
  expect(LV_ABS(code.x1 + code.x2 + 1 - WIDTH) <= QR_CENTRE_SLACK,
    "QR page: the code is in the centre");
}

static void watch_behind_menu(void) {
  ui_stop_live();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_OK, 1);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(300);
  press(UI_KEY_BACK, 1);
  expect(ui_live_behind_menu(), "QR box: live TV plays behind the menu");
}

static void capture_qr_boxes(lv_display_t *display, const char *directory) {
  watch_behind_menu();
  show_network(UI_NETWORK_ETHERNET, "192.168.1.51");
  open_settings_group(SETTINGS_NETWORK);
  open_settings_row(ROW_WEB_APP, "Web app");
  capture_boxed_qr(display, directory, "qr-1-web-app", "Web app");
  show_network(UI_NETWORK_WIFI, "192.168.100.200:8080");
  capture_boxed_qr(display, directory, "qr-1b-web-app-long", "Web app");
  show_network(UI_NETWORK_NONE, "");
  capture(display, directory, "qr-1c-web-app-no-network");
  show_network(UI_NETWORK_ETHERNET, "192.168.1.51");
  press(UI_KEY_BACK, 1);
  show_away(UI_AWAY_SIGN_IN, 0);
  open_settings_row(ROW_AWAY, "Away from home");
  press(UI_KEY_OK, 1);
  capture_boxed_qr(display, directory, "qr-2-away", "Sign in to Tailscale");
  show_away(UI_AWAY_OFF, 0);
  open_settings_group(SETTINGS_RECORDINGS);
  open_settings_row(ROW_SHARE_RECORDINGS, "Share recordings and live TV");
  open_settings_row(ROW_APP_LOGIN, "Let other apps use recordings");
  show_app_login(UI_APP_LOGIN_ON);
  capture_boxed_qr(display, directory, "qr-3-app-login", "Let other apps use recordings");
  show_app_login(UI_APP_LOGIN_OFF);
  ui_own_streams_set_totals(3, 2);
  open_settings_group(SETTINGS_CHANNELS);
  open_settings_row(ROW_ADD_CHANNELS, "Add channels");
  open_settings_row(QR_YOUR_STREAMS_ROW, "Your streams");
  capture_boxed_qr(display, directory, "qr-4-your-streams", "Your streams");
  open_settings_group(SETTINGS_SYSTEM);
  open_settings_row(ROW_ABOUT, "About");
  capture_boxed_qr(display, directory, "qr-5-about", "About");
  press(UI_KEY_BACK, 1);
  capture_pair(display, directory, "qr-6-pair");
  check_open_qr("qr-6-pair");
  ui_handle_key(UI_KEY_BACK);
  ui_own_streams_set_totals(0, 0);
  ui_stop_live();
  ui_show_home();
}

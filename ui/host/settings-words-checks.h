#define LONG_WIFI_NAME "The Restaurant at the End of Uni"

struct updates_row_case {
  const char *name;
  const char *words;
  struct ui_updates updates;
};

static lv_obj_t *words_label(lv_obj_t *object, const char *text) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
  if (lv_obj_check_type(object, &lv_label_class) && !strcmp(lv_label_get_text(object), text)) {
    return object;
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *found = words_label(lv_obj_get_child(object, i), text);
    if (found) return found;
  }
  return NULL;
}

static int64_t first_of_month(int months_ago) {
  const time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  struct tm first = {.tm_year = local.tm_year, .tm_mon = local.tm_mon - months_ago, .tm_mday = 1,
    .tm_isdst = -1};
  return (int64_t)mktime(&first);
}

static int64_t days_ago(int days) {
  return (int64_t)time(NULL) - days * 86400LL - 7200;
}

static void show_updates_case(const struct updates_row_case *shown) {
  struct ui_updates updates = shown->updates;
  snprintf(updates.current, sizeof updates.current, "0.31.0");
  ui_set_updates(&updates);
}

static void expect_updates_row(const struct updates_row_case *shown) {
  char what[160];
  snprintf(what, sizeof what, "updates row %s: shows %s", shown->name, shown->words);
  lv_obj_t *title = words_label(lv_screen_active(), "Updates");
  lv_obj_t *value = title ? lv_obj_get_child(lv_obj_get_parent(title), 1) : NULL;
  expect(value && !strcmp(lv_label_get_text(value), shown->words), what);
}

static void check_preview_updates(void) {
  struct ui_updates preview = {.preview = 1, .current = "1.0.15-mighty",
    .source = "example.org/old-source", .last_check = 1};
  ui_set_updates(&preview);
  press(UI_KEY_OK, 1);
  expect_page_title("Updates");
  lv_obj_t *screen = lv_screen_active();
  expect(text_starts_shown(screen, "Online updates are disabled for this MightyBox") &&
    words_label(screen, "Version 1.0.15-mighty"), "preview shows the local version and update policy");
  expect(!words_label(screen, "Automatic") && !words_label(screen, "Check now") &&
    !words_label(screen, "Install now") && !words_label(screen, "Restore previous version"),
    "preview has no online controls or restore action without a previous version");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_UP, 1);
  press(UI_KEY_OK, 1);
  expect(!ui_settings_updates()->automatic && !ui_update_prompt_showing(),
    "empty preview update list ignores navigation and OK");
  preview.state = UI_UPDATE_READY;
  ui_set_updates(&preview);
  expect(!words_label(screen, "Install now"), "a stale update cannot enable preview installation");
  preview.state = UI_UPDATE_IDLE;
  snprintf(preview.previous, sizeof preview.previous, "1.0.14-mighty");
  ui_set_updates(&preview);
  expect(words_label(screen, "Restore previous version") != NULL,
    "a local backup makes manual restore available");
  press(UI_KEY_OK, 1);
  expect(ui_update_prompt_showing() && ui_update_prompt_going_back(),
    "preview restore still requires confirmation");
  press(UI_KEY_BACK, 1);
  press(UI_KEY_BACK, 1);
  expect_page_title("System");
}

static void check_updates_row(lv_display_t *display, const char *directory) {
  const int64_t fresh = (int64_t)time(NULL) - 3600;
  const int64_t old = days_ago(5);
  const struct updates_row_case current = {"current", "Up to date", {.automatic = 1,
    .note = UI_UPDATE_NOTE_CURRENT, .last_check = fresh}};
  const struct updates_row_case cases[] = {
    {"preview", "Online updates off", {.preview = 1}},
    {"never-checked", "Not checked yet", {.automatic = 1}},
    {"checking", "Checking", {.automatic = 1, .state = UI_UPDATE_CHECKING, .last_check = fresh}},
    {"downloading", "Downloading", {.automatic = 1, .state = UI_UPDATE_DOWNLOADING,
      .available = "0.32.0"}},
    {"ready", "Update ready", {.automatic = 1, .state = UI_UPDATE_READY, .available = "0.32.0"}},
    {"installing", "Installing", {.automatic = 1, .state = UI_UPDATE_INSTALLING,
      .available = "0.32.0"}},
    {"restoring", "Restoring", {.automatic = 1, .state = UI_UPDATE_INSTALLING, .reverting = 1,
      .available = "0.30.1"}},
    current,
    {"current-old", "Checked 5 days ago", {.note = UI_UPDATE_NOTE_CURRENT, .last_check = old}},
    {"current-old-automatic", "Checked 5 days ago", {.automatic = 1, .note = UI_UPDATE_NOTE_CURRENT,
      .last_check = old}},
    {"one-day", "Checked 1 day ago", {.note = UI_UPDATE_NOTE_CURRENT, .last_check = days_ago(1)}},
    {"one-month", "Checked 1 month ago", {.note = UI_UPDATE_NOTE_CURRENT,
      .last_check = days_ago(45)}},
    {"four-months", "Checked 4 months ago", {.note = UI_UPDATE_NOTE_CURRENT,
      .last_check = first_of_month(4)}},
    {"one-year", "Checked 1 year ago", {.note = UI_UPDATE_NOTE_CURRENT,
      .last_check = first_of_month(12)}},
    {"two-years", "Checked 2 years ago", {.note = UI_UPDATE_NOTE_CURRENT,
      .last_check = first_of_month(24)}},
    {"future", "Not checked yet", {.note = UI_UPDATE_NOTE_CURRENT, .last_check = days_ago(-3)}},
    {"after-install", "Checked today", {.automatic = 1, .last_check = fresh}},
    {"newer-skipped", "Checked today", {.automatic = 1, .note = UI_UPDATE_NOTE_CURRENT,
      .failed = "0.32.0", .last_check = fresh}},
    {"unreachable", "Couldn't check", {.automatic = 1, .note = UI_UPDATE_NOTE_UNREACHABLE,
      .last_check = fresh}},
    {"no-clock", "Couldn't check", {.automatic = 1, .note = UI_UPDATE_NOTE_NO_CLOCK,
      .last_check = old}},
    {"no-key", "Not available", {.automatic = 1, .note = UI_UPDATE_NOTE_NO_KEY}},
    {"rejected", "Update failed", {.automatic = 1, .note = UI_UPDATE_NOTE_REJECTED,
      .last_check = fresh}},
    {"disk", "Update failed", {.automatic = 1, .note = UI_UPDATE_NOTE_DISK, .last_check = fresh}},
    {"install-failed", "Update failed", {.automatic = 1,
      .note = UI_UPDATE_NOTE_INSTALL_FAILED, .last_check = fresh}},
    {"rolled-back", "Update failed", {.automatic = 1, .rolled_back = 1, .last_check = fresh}},
  };
  open_settings_group(SETTINGS_SYSTEM);
  focus_settings_row(ROW_UPDATES);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    char name[64];
    show_updates_case(&cases[i]);
    expect_updates_row(&cases[i]);
    snprintf(name, sizeof name, "words-updates-%s", cases[i].name);
    capture(display, directory, name);
  }
  check_preview_updates();
  show_updates_case(&current);
}

static void show_wifi_link(enum ui_network_kind kind, const char *current, const char *saved,
  int bars) {
  struct ui_status status = sample_status();
  status.network.kind = kind;
  status.network.wifi_bars = bars;
  status.network.saved_secured = 1;
  snprintf(status.network.wifi_ssid, sizeof status.network.wifi_ssid, "%s", current);
  snprintf(status.network.saved_ssid, sizeof status.network.saved_ssid, "%s", saved);
  ui_update(&status);
}

static void show_scan(const char *known, int scanning) {
  struct ui_wifi_network found[4] = {
    {"Magrathea", "5GHz", 4, 1, 0}, {"Heart of Gold", "2.4GHz", 4, 1, 0},
    {"Milliways", "2.4GHz", 2, 0, 0},
  };
  int count = 3;
  if (known) {
    found[count] = (struct ui_wifi_network){.band = "5GHz", .bars = 3, .secured = 1, .saved = 1};
    snprintf(found[count++].ssid, sizeof found[0].ssid, "%s", known);
  }
  ui_set_wifi_networks(found, count, scanning);
}

static void show_empty_scan(int scanning) {
  static const struct ui_wifi_network none[1];
  ui_set_wifi_networks(none, 0, scanning);
}

static int first_row_y(const char *ssid) {
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t *name = words_label(lv_screen_active(), ssid);
  if (!name) return -1;
  lv_obj_t *row = lv_obj_get_parent(name);
  lv_area_t area;
  lv_obj_get_coords(row, &area);
  return lv_obj_get_index(row) == 0 ? area.y1 : -1;
}

static void open_wifi_before_scan(void) {
  show_empty_scan(0);
  open_settings_group(SETTINGS_NETWORK);
  open_settings_row(ROW_WIFI, "Wi-Fi");
}

static void capture_wifi(lv_display_t *display, const char *directory, const char *name,
  const char *stage) {
  char path[96];
  snprintf(path, sizeof path, "words-wifi-%s-%s", name, stage);
  capture(display, directory, path);
}

static void check_known_wifi(lv_display_t *display, const char *directory, const char *name,
  const char *ssid, int in_range, const char *state) {
  open_wifi_before_scan();
  const int y = first_row_y(ssid);
  expect(y > 0, "wifi page: the known network is the first row at once");
  expect(text_shown(lv_screen_active(), state), "wifi page: the known network has its mark");
  expect(text_shown(lv_screen_active(), "Scanning for networks"), "wifi page: the scan note shows");
  capture_wifi(display, directory, name, "before");
  show_empty_scan(1);
  expect(first_row_y(ssid) == y, "wifi page: an empty scan keeps the row");
  show_scan(in_range ? ssid : NULL, 0);
  expect(first_row_y(ssid) == y, "wifi page: the scan does not move the row");
  expect(ui_settings_row() == 0, "wifi page: the scan does not move the focus");
  expect(text_shown(lv_screen_active(), "Magrathea"), "wifi page: the scan adds the others");
  capture_wifi(display, directory, name, "after");
  press(UI_KEY_DOWN, 2);
  show_scan(in_range ? ssid : NULL, 1);
  expect(ui_settings_row() == 2, "wifi page: a new scan keeps a moved focus");
  press(UI_KEY_BACK, 1);
}

static void check_wifi_changes(void) {
  show_wifi_link(UI_NETWORK_WIFI, "Zaphod Beeblebrox", "Zaphod Beeblebrox", 3);
  open_wifi_before_scan();
  show_scan(NULL, 0);
  press(UI_KEY_DOWN, 1);
  show_wifi_link(UI_NETWORK_WIFI, "Magrathea", "Magrathea", 4);
  expect(!text_shown(lv_screen_active(), "Zaphod Beeblebrox"),
    "wifi page: the network left behind goes away");
  expect(first_row_y("Magrathea") > 0, "wifi page: the new network moves to the top");
  static struct ui_wifi_network many[UI_WIFI_LIMIT];
  for (int i = 0; i < UI_WIFI_LIMIT; i++) snprintf(many[i].ssid, sizeof many[i].ssid, "N%d", i);
  ui_set_wifi_networks(many, UI_WIFI_LIMIT, 0);
  expect(first_row_y("Magrathea") > 0, "wifi page: a full list keeps the present network");
  press(UI_KEY_BACK, 1);
}

static void check_wifi_nothing_known(lv_display_t *display, const char *directory) {
  show_wifi_link(UI_NETWORK_ETHERNET, "", "", 0);
  open_wifi_before_scan();
  capture_wifi(display, directory, "ethernet-only", "before");
  show_empty_scan(0);
  expect(text_shown(lv_screen_active(), "No networks found"), "wifi page: an empty scan says so");
  show_scan(NULL, 0);
  expect(ui_settings_row() == 0, "wifi page: the focus starts on the first network");
  capture_wifi(display, directory, "ethernet-only", "after");
  press(UI_KEY_BACK, 1);
}

static void check_wifi_page(lv_display_t *display, const char *directory) {
  const char *home = "Zaphod Beeblebrox";
  show_wifi_link(UI_NETWORK_WIFI, home, home, 3);
  check_known_wifi(display, directory, "in-range", home, 1, "Connected");
  check_known_wifi(display, directory, "out-of-range", home, 0, "Connected");
  show_wifi_link(UI_NETWORK_ETHERNET, home, home, 3);
  check_known_wifi(display, directory, "with-ethernet", home, 1, "Connected");
  show_wifi_link(UI_NETWORK_WIFI, LONG_WIFI_NAME, LONG_WIFI_NAME, 2);
  check_known_wifi(display, directory, "long-name", LONG_WIFI_NAME, 1, "Connected");
  show_wifi_link(UI_NETWORK_NONE, "", home, 0);
  check_known_wifi(display, directory, "saved", home, 1, "Saved");
  check_known_wifi(display, directory, "saved-out-of-range", home, 0, "Saved");
  check_wifi_nothing_known(display, directory);
  check_wifi_changes();
}

static int check_settings_words(lv_display_t *display, const char *directory) {
  const int failures_before = failures;
  ui_show_home();
  check_updates_row(display, directory);
  check_wifi_page(display, directory);
  struct ui_status status = sample_status();
  ui_update(&status);
  ui_show_home();
  return failures - failures_before;
}

#define RHYTHM_ROW_LEAST ui_px(200)
#define RHYTHM_ROW_SHORTEST ui_px(36)
#define RHYTHM_ROW_TALLEST ui_px(100)
#define RHYTHM_SETTLE_MS 300

struct rhythm_screen {
  const char *name;
  int first_place;
  int rows;
};

struct rhythm_exception {
  const char *name;
  const char *reason;
};

struct rhythm_count {
  int rows;
  int first_y;
};

static const struct rhythm_screen rhythm_screens[] = {
  {"08c-settings-top", 0, 8}, {"58a-settings-games-with-files", 1, 6}, {"08q-clock", 1, 2},
  {"70d-blocked-channels", 2, 5}, {"fav-08-settings-favourites", 2, 10},
  {"70b-parental-controls", 1, 4}, {"09-status", 1, 6}, {"09w-status-wrap-last", 1, 6},
  {"08rc-resolution-page-no-choice", 1, 5}, {"08bz-bluetooth-forget", 2, 2}, {"ip-02-page", 2, 4},
  {"t5-mcp-on", 1, 4}, {"58b-settings-your-games", 1, 3}, {"58c-settings-play-a-game-tabs", 2, 5},
  {"08caz-paired-computers", 1, 2}, {"08cazc-paired-computers-full-first", 1, 6},
  {"08caza-remove-computer", 2, 2}, {"svb-reset-first", 3, 2}, {"svd-reset-second", 2, 2}, {"kids-s4-channels", 2, 5}, {"kids-s9-bedtime", 1, 4},
  {"no-channels-3-scan-no-signal", 1, 1}, {"no-channels-4-scan-channels-stay", 1, 1},
  {"no-channels-5-status", 1, 6}, {"no-channels-6-signal", 1, 1},
};
static const struct rhythm_exception rhythm_exceptions[] = {
  {"09b-about", "credits that take no focus: seven of them, and six rows fit under a title"},
  {"qr-5-about", "credits that take no focus: seven of them, and six rows fit under a title"},
};
#define RHYTHM_SCREENS (sizeof rhythm_screens / sizeof rhythm_screens[0])
static struct rhythm_count rhythm_count;
static int rhythm_seen[RHYTHM_SCREENS];

static int rhythm_opaque(lv_obj_t *object) {
  return lv_obj_get_style_bg_opa(object, 0) == LV_OPA_COVER;
}

static lv_obj_t *rhythm_card_of(lv_obj_t *object) {
  for (lv_obj_t *up = lv_obj_get_parent(object); up; up = lv_obj_get_parent(up)) {
    if (rhythm_opaque(up) && lv_obj_get_style_radius(up, 0) == CARD_RADIUS) return up;
  }
  return NULL;
}

static int rhythm_in_view(lv_obj_t *object) {
  lv_area_t area;
  lv_obj_get_coords(object, &area);
  for (lv_obj_t *up = lv_obj_get_parent(object); up; up = lv_obj_get_parent(up)) {
    lv_area_t clip;
    lv_obj_get_coords(up, &clip);
    if (area.y2 < clip.y1 || area.y1 > clip.y2) return 0;
  }
  return 1;
}

static int rhythm_twins(lv_obj_t *one, lv_obj_t *other) {
  return lv_obj_get_x(one) == lv_obj_get_x(other) && lv_obj_get_y(one) != lv_obj_get_y(other) &&
    lv_obj_get_width(one) == lv_obj_get_width(other) &&
    lv_obj_get_height(one) == lv_obj_get_height(other);
}

static int rhythm_beside(lv_obj_t *one, lv_obj_t *other) {
  return lv_obj_get_y(one) == lv_obj_get_y(other) && lv_obj_get_x(one) != lv_obj_get_x(other) &&
    lv_obj_get_height(one) == lv_obj_get_height(other);
}

static int rhythm_siblings(lv_obj_t *object, int (*match)(lv_obj_t *, lv_obj_t *)) {
  lv_obj_t *parent = lv_obj_get_parent(object);
  int found = 0;
  for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
    lv_obj_t *other = lv_obj_get_child(parent, (int32_t)i);
    if (other == object || lv_obj_has_flag(other, LV_OBJ_FLAG_HIDDEN)) continue;
    found += match(object, other);
  }
  return found;
}

static int rhythm_holds_cells(lv_obj_t *object) {
  for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) {
    lv_obj_t *child = lv_obj_get_child(object, (int32_t)i);
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || !rhythm_opaque(child)) continue;
    if (rhythm_siblings(child, rhythm_beside)) return 1;
  }
  return 0;
}

static int rhythm_row_like(lv_obj_t *object) {
  const int width = lv_obj_get_width(object);
  const int height = lv_obj_get_height(object);
  const int shaped = width >= RHYTHM_ROW_LEAST && height >= RHYTHM_ROW_SHORTEST &&
    height <= RHYTHM_ROW_TALLEST;
  if (!shaped || lv_obj_check_type(object, &lv_label_class)) return 0;
  if (rhythm_siblings(object, rhythm_beside) || rhythm_holds_cells(object)) return 0;
  if (lv_obj_get_style_flex_flow(object, 0) == LV_FLEX_FLOW_ROW_WRAP) return 0;
  const int in_list = rhythm_siblings(object, rhythm_twins) > 0;
  return in_list || (rhythm_opaque(object) && width == ROW_SPAN);
}

static void rhythm_fail(const char *name, const char *what, int y, int height) {
  fprintf(stderr, "FAIL: %s has %s at y %d, %d px high, off the row rhythm of Settings\n", name,
    what, y, height);
  failures++;
}

static void rhythm_check_row(const char *name, lv_obj_t *object) {
  lv_area_t area;
  lv_obj_get_coords(object, &area);
  const int height = lv_area_get_height(&area);
  const int off_step = (area.y1 - CONTENT_Y) % LIST_ROW_STEP;
  if (off_step || height != LIST_ROW_HEIGHT) rhythm_fail(name, "a row", area.y1, height);
  if (!rhythm_count.rows || area.y1 < rhythm_count.first_y) rhythm_count.first_y = area.y1;
  rhythm_count.rows++;
}

static void rhythm_check_card(const char *name, lv_obj_t *card) {
  lv_area_t area;
  lv_obj_get_coords(card, &area);
  if ((area.y1 - CONTENT_Y) % LIST_ROW_STEP == 0) return;
  rhythm_fail(name, "a card of lines", area.y1, lv_area_get_height(&area));
}

static void rhythm_walk(const char *name, lv_obj_t *object) {
  if (lv_obj_has_flag_any(object, LV_OBJ_FLAG_HIDDEN | UI_KEYBOARD_FLAG)) return;
  if (rhythm_row_like(object) && rhythm_in_view(object)) {
    lv_obj_t *card = rhythm_card_of(object);
    if (card) rhythm_check_card(name, card);
    else rhythm_check_row(name, object);
    return;
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) rhythm_walk(name, lv_obj_get_child(object, (int32_t)i));
}

static int rhythm_excepted(const char *name) {
  for (size_t i = 0; i < sizeof rhythm_exceptions / sizeof rhythm_exceptions[0]; i++) {
    if (!strcmp(name, rhythm_exceptions[i].name)) return 1;
  }
  return 0;
}

static void check_row_rhythm(const char *name) {
  if (rhythm_excepted(name)) return;
  rhythm_count = (struct rhythm_count){0, 0};
  if (lv_obj_is_visible(ui_settings_panel())) rhythm_walk(name, ui_settings_panel());
  for (size_t i = 0; i < RHYTHM_SCREENS; i++) {
    const struct rhythm_screen *screen = &rhythm_screens[i];
    if (strcmp(name, screen->name)) continue;
    rhythm_seen[i] = 1;
    const int first_y = CONTENT_Y + screen->first_place * LIST_ROW_STEP;
    if (rhythm_count.rows == screen->rows && rhythm_count.first_y == first_y) continue;
    fprintf(stderr, "FAIL: %s has %d rows from y %d, not %d rows from y %d\n", name,
      rhythm_count.rows, rhythm_count.first_y, screen->rows, first_y);
    failures++;
  }
}

static int check_rhythm_screens_seen(void) {
  int missing = 0;
  for (size_t i = 0; i < RHYTHM_SCREENS; i++) {
    if (rhythm_seen[i]) continue;
    fprintf(stderr, "FAIL: the row rhythm of %s was not measured\n", rhythm_screens[i].name);
    missing++;
  }
  failures += missing;
  return missing;
}

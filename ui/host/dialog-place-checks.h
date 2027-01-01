static int dialogs_seen;

static int dialog_shown(lv_obj_t *object) {
  return object && !lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) && lv_obj_is_visible(object);
}

static int dialog_tint(lv_obj_t *object) {
  return lv_obj_get_style_bg_opa(object, 0) == MODAL_TINT_OPA &&
    lv_obj_get_width(object) == SCREEN_WIDTH && lv_obj_get_height(object) == SCREEN_HEIGHT;
}

static lv_obj_t *dialog_on(lv_obj_t *tint) {
  for (uint32_t i = 0; i < lv_obj_get_child_count(tint); i++) {
    lv_obj_t *card = lv_obj_get_child(tint, (int32_t)i);
    if (dialog_shown(card)) return card;
  }
  lv_obj_t *beside = lv_obj_get_sibling(tint, 1);
  return dialog_shown(beside) ? beside : NULL;
}

static void check_dialog_place(const char *name, lv_obj_t *card) {
  lv_area_t area;
  lv_obj_get_coords(card, &area);
  const int left = area.x1;
  const int right = SCREEN_WIDTH - 1 - area.x2;
  const int above = area.y1;
  const int below = SCREEN_HEIGHT - 1 - area.y2;
  const int across = left == right;
  const int down = above == below || above == below + 1 || LV_ABS(below - SCREEN_PAD) <= 1;
  dialogs_seen++;
  if (across && down) return;
  fprintf(stderr, "FAIL: %s has a dialog off the middle of the dimmed screen: "
    "left %d, right %d, above %d, below %d\n", name, left, right, above, below);
  failures++;
}

static void walk_dialogs(const char *name, lv_obj_t *object) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return;
  if (dialog_tint(object)) {
    lv_obj_t *card = dialog_on(object);
    if (card) check_dialog_place(name, card);
    return;
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) walk_dialogs(name, lv_obj_get_child(object, (int32_t)i));
}

static void check_dialog_places(const char *name) {
  walk_dialogs(name, lv_screen_active());
  walk_dialogs(name, lv_layer_top());
}

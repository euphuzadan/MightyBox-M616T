static const char *const boxed_sentences[] = {
  "USB stick: copy the files to a folder called `Games` on a FAT32 or exFAT stick, then plug it "
    "into the box.",
  "Web app: on a phone or computer, open {address}, choose Games, then Add games.",
  "Use these details in a TVHeadend app, such as Freetvarr or Kodi.\n"
    "They work on your home network only.\nMore: `furey.github.io/freetvbox/freetvarr`",
  "Use a computer and the recovery instructions saved with this `MightyBox` build. "
    "If you don't have them, stop here.",
  "This `MightyBox` preview has no PIN reset tool. Keep your PIN safe.",
  "The computer at `192.168.1.31 (Sarah-MacBook-Air)` gets full control of the box.",
  "Two names (`Games` and `Music`), and no address.",
};

static int is_text_box(lv_obj_t *object) {
  return lv_obj_get_style_bg_opa(object, 0) == LV_OPA_COVER &&
    lv_obj_get_style_radius(object, 0) > 0 && lv_obj_get_child_count(object) == 1 &&
    lv_obj_check_type(lv_obj_get_child(object, 0), &lv_label_class);
}

static lv_obj_t *find_text_box(lv_obj_t *object, const char *text) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
  if (is_text_box(object) && !strcmp(lv_label_get_text(lv_obj_get_child(object, 0)), text)) {
    return object;
  }
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *found = find_text_box(lv_obj_get_child(object, i), text);
    if (found) return found;
  }
  return NULL;
}

static void expect_text_box(lv_obj_t *root, const char *text) {
  char check[128];
  snprintf(check, sizeof check, "boxed text: %s has its box", text);
  expect(find_text_box(root, text) != NULL, check);
}

static int words_in_row(lv_obj_t *row) {
  int words = 1;
  for (uint32_t i = 1; i < lv_obj_get_child_count(row); i++) {
    words += lv_obj_get_style_margin_left(lv_obj_get_child(row, i), 0) > 0;
  }
  return words;
}

static int baseline_on_screen(lv_obj_t *part) {
  lv_obj_t *label = is_text_box(part) ? lv_obj_get_child(part, 0) : part;
  const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
  lv_area_t area;
  lv_obj_get_coords(label, &area);
  return area.y1 + lv_font_get_line_height(font) - font->base_line;
}

static int shares_baseline(lv_obj_t *row) {
  const int first = baseline_on_screen(lv_obj_get_child(row, 0));
  for (uint32_t i = 1; i < lv_obj_get_child_count(row); i++) {
    if (baseline_on_screen(lv_obj_get_child(row, i)) != first) return 0;
  }
  return 1;
}

static void check_flow_lines(lv_obj_t *flow, int width, const char *sentence) {
  char check[256];
  snprintf(check, sizeof check, "boxed text at %d: %.60s", width, sentence);
  const int line = lv_font_get_line_height(ui_fonts.body);
  lv_obj_update_layout(flow);
  expect(lv_obj_get_height(flow) % line == 0, check);
  int last_y = -1;
  int words = 0;
  const uint32_t count = lv_obj_get_child_count(flow);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *row = lv_obj_get_child(flow, i);
    const int y = lv_obj_get_y(row);
    if (y != last_y) words = 0;
    last_y = y;
    words += words_in_row(row);
    expect(y % line == 0 && lv_obj_get_height(row) == line, check);
    expect(shares_baseline(row), check);
    expect(lv_obj_get_x(row) >= 0 && lv_obj_get_x(row) + lv_obj_get_width(row) <= width, check);
  }
  expect(words > 1, check);
}

static void check_boxed_sentences(void) {
  const int sentences = (int)(sizeof boxed_sentences / sizeof boxed_sentences[0]);
  for (int i = 0; i < sentences; i++) {
    for (int width = 560; width <= 900; width += 20) {
      lv_obj_t *flow = ui_web_text_create(lv_layer_top(), ui_fonts.body, COLOUR_TEXT_1,
        ui_px(width));
      ui_web_text_set(flow, boxed_sentences[i]);
      check_flow_lines(flow, ui_px(width), boxed_sentences[i]);
      lv_obj_delete(flow);
    }
  }
}

static void check_unboxed_sentence(void) {
  static const char sentence[] = "The games then show under Your games.";
  lv_obj_t *flow = ui_web_text_create(lv_layer_top(), ui_fonts.body, COLOUR_TEXT_1, ui_px(700));
  ui_web_text_set(flow, sentence);
  expect(lv_obj_get_child_count(flow) == 1, "boxed text: a sentence with no box is one label");
  ui_web_text_set(flow, "Two names (`Games` and `Music`), and no address.");
  expect(find_text_box(flow, "Games") && find_text_box(flow, "Music"),
    "boxed text: one sentence can hold two boxes");
  expect(text_shown(flow, "(") && text_shown(flow, "),"),
    "boxed text: punctuation stays next to a box");
  ui_web_text_set(flow, "");
  lv_obj_update_layout(flow);
  expect(lv_obj_get_height(flow) == 0, "boxed text: no text takes no room");
  lv_obj_delete(flow);
}

static void check_web_text(void) {
  check_boxed_sentences();
  check_unboxed_sentence();
}

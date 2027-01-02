#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fonts.h"
#include "ui_internal.h"

#define NO_BREAK_SPACE "\xC2\xA0"
#define PAIR_TEXT_MAX 256
#define HINT_BAR_FLAG LV_OBJ_FLAG_USER_2
#define HINT_HEIGHT ui_px(26)
#define HINT_GAP ui_px(24)
#define HINT_PART_GAP ui_px(8)
#define HINT_DOT_SIZE ui_px(12)
#define RECORD_HINT_SIZE ui_px(18)
#define KEY_DOT_RATIO 0.62f
#define KEY_WORD_GAP ui_px(6)
#define CAPITAL_HEIGHT_PER_LINE 0.583f
#define HINT_GLYPH_SIZE ui_px(14)
#define HINT_CHIP_HEIGHT ui_px(24)
#define HINT_CHIP_RADIUS ui_px(6)
#define HINT_CHIP_PAD ui_px(8)
#define HINT_CHIP_GLYPH_GAP ui_px(4)
#define SPINNER_SIZE ui_px(22)
#define SPINNER_LINE ui_px(3)
#define SPINNER_MS 1000
#define SPINNER_ARC 200
#define MENU_FRAME_WIDTH ui_px(2)

enum hint_place {
  HINT_PLACE_NONE, HINT_OK, HINT_BACK, HINT_EXIT, HINT_RED, HINT_GREEN, HINT_YELLOW, HINT_OTHER,
  HINT_PAGE,
};

static int line_width(const char *text, const lv_font_t *font);
static void style_focus_descendants(lv_obj_t *parent, int focused, int inside_fill);
static int has_primary_colour(lv_obj_t *object, lv_style_prop_t property, lv_part_t part);
static void add_marked_span(lv_obj_t *group, const char *text, size_t length, int bold);
static char *copy_paragraph(char *out, const char *paragraph, size_t length, lv_obj_t *label);
static const char *last_word_gap(const char *paragraph, size_t length, const char **pair_start);
static const char *space_before(const char *start, const char *end);
static int pair_fits(lv_obj_t *label, const char *pair, size_t length);
static int32_t wrap_width(lv_obj_t *label);
static size_t count_lines(const char *text);
static lv_obj_t *build_flex_row(lv_obj_t *parent, int gap);
static enum hint_place place_of_key(const char *key);
static enum hint_place place_of_colour(uint32_t colour);
static enum hint_place place_of(lv_obj_t *hint);
static void order_hint(lv_obj_t *hint, enum hint_place place);
static lv_obj_t *build_hint_chip(lv_obj_t *hint);
static lv_obj_t *finish_hint(lv_obj_t *hint, const char *text);
static int ascent_of(const lv_font_t *font);
static void centre_on_capitals(lv_obj_t *dot, const lv_font_t *font);

int ui_object_area(lv_obj_t *object, lv_area_t *area) {
  if (!object || !lv_obj_is_visible(object)) return 0;
  lv_obj_update_layout(object);
  lv_obj_get_coords(object, area);
  return 1;
}

lv_obj_t *ui_card(lv_obj_t *parent, int width, int height) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, width, height);
  lv_obj_set_style_bg_color(box, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, CARD_RADIUS, 0);
  lv_obj_set_style_border_color(box, lv_color_hex(COLOUR_HAIRLINE), 0);
  lv_obj_set_style_border_width(box, ui_px(1), 0);
  lv_obj_set_style_pad_all(box, ui_px(20), 0);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  return box;
}

lv_obj_t *ui_modal_tint(lv_obj_t *parent) {
  lv_obj_t *tint = lv_obj_create(parent);
  lv_obj_remove_style_all(tint);
  lv_obj_set_size(tint, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(tint, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(tint, MODAL_TINT_OPA, 0);
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN | UI_MODAL_FLAG);
  return tint;
}

lv_obj_t *ui_menu_frame(lv_obj_t *parent, int height) {
  lv_obj_t *frame = lv_obj_create(parent);
  lv_obj_remove_style_all(frame);
  lv_obj_set_size(frame, MENU_PANEL_WIDTH, height);
  lv_obj_set_style_radius(frame, MENU_PANEL_CORNER, 0);
  lv_obj_set_style_border_width(frame, MENU_FRAME_WIDTH, 0);
  lv_obj_set_style_border_color(frame, lv_color_hex(COLOUR_MENU_FRAME), 0);
  return frame;
}

lv_obj_t *ui_empty_text_create(lv_obj_t *parent) {
  lv_obj_t *empty = lv_obj_create(parent);
  lv_obj_remove_style_all(empty);
  lv_obj_set_size(empty, CONTENT_WIDTH, LV_SIZE_CONTENT);
  lv_obj_remove_flag(empty, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *title = ui_text(empty, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_obj_set_pos(title, ui_px(8), ui_px(8));
  lv_obj_t *detail = ui_text(empty, ui_fonts.body, COLOUR_TEXT_3, "");
  lv_obj_set_pos(detail, ui_px(8), ui_px(46));
  return empty;
}

void ui_empty_text_set(lv_obj_t *empty, const char *title, const char *detail) {
  ui_channel_wait_hide(empty);
  const char *const texts[] = {title, detail};
  const int width = CONTENT_WIDTH - 2 * ui_px(8);
  for (int i = 0; i < 2; i++) {
    lv_obj_t *label = lv_obj_get_child(empty, i);
    if (!strcmp(lv_label_get_text(label), texts[i])) continue;
    const int fits = line_width(texts[i], lv_obj_get_style_text_font(label, 0)) <= width;
    lv_obj_set_style_max_width(label, LV_COORD_MAX, 0);
    if (fits) lv_label_set_text(label, texts[i]);
    else ui_set_balanced_text(label, texts[i], width);
  }
}

lv_obj_t *ui_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, const char *value) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
  lv_label_set_text(label, value);
  return label;
}

#define ELLIPSIS "\xe2\x80\xa6"

static int wrapped_lines(const char *text, const lv_font_t *font, int width) {
  lv_point_t size;
  lv_text_get_size(&size, text, font, 0, 0, width, LV_TEXT_FLAG_NONE);
  const int line_height = lv_font_get_line_height(font);
  return (size.y + line_height - 1) / line_height;
}

static int line_width(const char *text, const lv_font_t *font) {
  lv_point_t size;
  lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x;
}

static size_t trimmed_length(const char *text, size_t length) {
  while (length > 0 && text[length - 1] == ' ') length--;
  return length;
}

static size_t previous_cut(const char *text, size_t cut, int by_word) {
  while (cut > 0) {
    cut--;
    const unsigned char byte = (unsigned char)text[cut];
    if (by_word ? byte == ' ' : (byte & 0xC0) != 0x80) return cut;
  }
  return 0;
}

static int ends_alone(char *candidate, const lv_font_t *font, int width) {
  const char *last_space = strrchr(candidate, ' ');
  if (!last_space) return 0;
  char *end = candidate + trimmed_length(candidate, (size_t)(last_space - candidate));
  const int whole = wrapped_lines(candidate, font, width);
  const char saved = *end;
  *end = 0;
  const int shorter = wrapped_lines(candidate, font, width);
  *end = saved;
  return shorter < whole;
}

void ui_text_fit(char *out, size_t size, const lv_obj_t *label, const char *text, int width,
  int max_lines) {
  const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
  snprintf(out, size, "%s", text);
  if (wrapped_lines(out, font, max_lines == 1 ? LV_COORD_MAX : width) <= max_lines &&
    (max_lines > 1 || line_width(out, font) <= width)) return;
  const int by_word = max_lines > 1;
  const int wrap_width = by_word ? width : LV_COORD_MAX;
  size_t cut = strlen(text);
  while (cut > 0) {
    cut = previous_cut(text, cut, by_word);
    const size_t length = trimmed_length(text, cut);
    snprintf(out, size, "%.*s" ELLIPSIS, (int)length, text);
    const int fits = by_word
      ? wrapped_lines(out, font, wrap_width) <= max_lines
      : line_width(out, font) <= width;
    const int runt = by_word && max_lines > 1 && ends_alone(out, font, width);
    if (fits && !runt) return;
  }
  snprintf(out, size, ELLIPSIS);
}

void ui_set_wrapped_text(lv_obj_t *label, const char *text) {
  char *joined = lv_malloc(strlen(text) + count_lines(text) + 1);
  if (!joined) {
    lv_label_set_text(label, text);
    return;
  }
  char *out = joined;
  const char *paragraph = text;
  for (;;) {
    const size_t length = strcspn(paragraph, "\n");
    out = copy_paragraph(out, paragraph, length, label);
    if (!paragraph[length]) break;
    *out++ = '\n';
    paragraph += length + 1;
  }
  *out = 0;
  lv_label_set_text(label, joined);
  lv_free(joined);
}

int ui_longest_word(const lv_font_t *font, const char *text) {
  int longest = 0;
  while (*text) {
    const size_t length = strcspn(text, " \n");
    char word[UI_LONG_TEXT];
    snprintf(word, sizeof word, "%.*s", (int)length, text);
    longest = LV_MAX(longest, line_width(word, font));
    text += length;
    text += strspn(text, " \n");
  }
  return longest;
}

void ui_set_balanced_text(lv_obj_t *label, const char *text, int max_width) {
  lv_obj_set_style_max_width(label, max_width, 0);
  ui_set_wrapped_text(label, text);
  const char *shown = lv_label_get_text(label);
  const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
  const int lines = wrapped_lines(shown, font, max_width);
  int narrow = LV_MAX(max_width / 2, ui_longest_word(font, shown) - 1);
  int wide = max_width;
  while (lines > 1 && wide - narrow > 1) {
    const int middle = (narrow + wide) / 2;
    if (wrapped_lines(shown, font, middle) > lines) narrow = middle;
    else wide = middle;
  }
  const int trailing_space = lv_font_get_glyph_width(font, ' ', 0);
  lv_obj_set_style_max_width(label, LV_MIN(wide + trailing_space, max_width), 0);
}

lv_obj_t *ui_hint_bar(lv_obj_t *parent, int width, int y) {
  lv_obj_t *bar = build_flex_row(parent, HINT_GAP);
  lv_obj_add_flag(bar, HINT_BAR_FLAG);
  lv_obj_set_size(bar, width, HINT_HEIGHT);
  lv_obj_set_pos(bar, ui_px(8), y);
  return bar;
}

void ui_wayfinding_hints(lv_obj_t *bar, const char *parent_name, int exit_leaves_menu) {
  lv_obj_clean(bar);
  ui_key_hint(bar, "Back", parent_name);
  if (exit_leaves_menu) ui_key_hint(bar, "Exit", "Watch TV");
}

lv_obj_t *ui_colour_hint(lv_obj_t *bar, uint32_t colour, const char *text) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  lv_obj_t *dot = lv_obj_create(hint);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, HINT_DOT_SIZE, HINT_DOT_SIZE);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(colour), 0);
  centre_on_capitals(dot, ui_fonts.meta);
  order_hint(hint, place_of_colour(colour));
  return finish_hint(hint, text);
}

lv_obj_t *ui_record_hint(lv_obj_t *bar, const char *text) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  lv_obj_t *button = lv_obj_create(hint);
  lv_obj_remove_style_all(button);
  lv_obj_set_size(button, RECORD_HINT_SIZE, RECORD_HINT_SIZE);
  lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(button, lv_color_hex(COLOUR_RECORD), 0);
  lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *letter = ui_text(button, ui_fonts.meta, COLOUR_BG, "R");
  lv_obj_center(letter);
  order_hint(hint, HINT_RED);
  return finish_hint(hint, text);
}

lv_obj_t *ui_record_dot(lv_obj_t *parent) {
  lv_obj_t *dot = lv_obj_create(parent);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, RECORD_DOT_SIZE, RECORD_DOT_SIZE);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_RECORD), 0);
  return dot;
}

lv_obj_t *ui_colour_key_line(const struct ui_colour_key_text *line) {
  lv_obj_t *row = build_flex_row(line->parent, KEY_WORD_GAP);
  ui_text(row, line->font, line->text_colour, line->before);
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  const int size = (int)((float)ascent_of(line->font) * KEY_DOT_RATIO + 0.5f);
  lv_obj_set_size(dot, size, size);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(line->key_colour), 0);
  ui_text(row, line->font, line->text_colour, line->after);
  return row;
}

lv_obj_t *ui_key_hint(lv_obj_t *bar, const char *key, const char *text) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  lv_obj_t *chip = build_hint_chip(hint);
  ui_text(chip, ui_fonts.meta, COLOUR_TEXT_1, key);
  order_hint(hint, place_of_key(key));
  return finish_hint(hint, text);
}

lv_obj_t *ui_inline_chip(lv_obj_t *parent, const char *text) {
  lv_obj_t *chip = build_hint_chip(parent);
  ui_text(chip, ui_fonts.meta, COLOUR_TEXT_1, text);
  return chip;
}

lv_obj_t *ui_glyph_chip(lv_obj_t *parent, enum ui_glyph kind) {
  lv_obj_t *chip = build_hint_chip(parent);
  ui_glyph_set(ui_glyph_create(chip, HINT_GLYPH_SIZE), kind, 0);
  return chip;
}

lv_obj_t *ui_glyph_hint(lv_obj_t *bar, enum ui_glyph first, enum ui_glyph second,
  const char *text) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  lv_obj_t *chip = build_hint_chip(hint);
  lv_obj_set_style_pad_column(chip, HINT_CHIP_GLYPH_GAP, 0);
  const enum ui_glyph kinds[] = {first, second};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *glyph = ui_glyph_create(chip, HINT_GLYPH_SIZE);
    lv_obj_set_style_text_color(glyph, lv_color_hex(COLOUR_TEXT_1), 0);
    ui_glyph_set(glyph, kinds[i], 0);
  }
  order_hint(hint, HINT_OTHER);
  return finish_hint(hint, text);
}

static lv_obj_t *build_page_hint(lv_obj_t *bar) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  lv_obj_t *chip = build_hint_chip(hint);
  lv_obj_set_style_pad_column(chip, HINT_CHIP_GLYPH_GAP, 0);
  const enum ui_glyph kinds[] = {UI_GLYPH_REWIND, UI_GLYPH_FAST_FORWARD};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *glyph = ui_glyph_create(chip, HINT_GLYPH_SIZE);
    lv_obj_set_style_text_color(glyph, lv_color_hex(COLOUR_TEXT_1), 0);
    ui_glyph_set(glyph, kinds[i], 0);
  }
  order_hint(hint, HINT_PAGE);
  return finish_hint(hint, "Page");
}

lv_obj_t *ui_channel_page_hint(lv_obj_t *bar) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  ui_text(build_hint_chip(hint), ui_fonts.meta, COLOUR_TEXT_1, "Ch +");
  ui_text(build_hint_chip(hint), ui_fonts.meta, COLOUR_TEXT_1, "Ch \xe2\x88\x92");
  order_hint(hint, HINT_PAGE);
  return finish_hint(hint, "Page");
}

lv_obj_t *ui_channel_change_hint(lv_obj_t *bar) {
  lv_obj_t *hint = build_flex_row(bar, HINT_PART_GAP);
  ui_text(build_hint_chip(hint), ui_fonts.meta, COLOUR_TEXT_1, "Ch +");
  ui_text(build_hint_chip(hint), ui_fonts.meta, COLOUR_TEXT_1, "Ch \xe2\x88\x92");
  order_hint(hint, HINT_OTHER);
  return finish_hint(hint, "Change channel");
}

lv_obj_t *ui_page_hint(lv_obj_t *bar, int row_count, int rows_per_page) {
  if (row_count <= rows_per_page) return NULL;
  return build_page_hint(bar);
}

lv_obj_t *ui_page_hint_slot(lv_obj_t *bar) {
  lv_obj_t *hint = build_page_hint(bar);
  lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
  return hint;
}

void ui_page_hint_fit(lv_obj_t *hint, int row_count, int rows_per_page) {
  if (row_count > rows_per_page) lv_obj_remove_flag(hint, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *ui_spinner(lv_obj_t *parent) {
  lv_obj_t *spinner = lv_spinner_create(parent);
  lv_obj_remove_style_all(spinner);
  lv_obj_set_size(spinner, SPINNER_SIZE, SPINNER_SIZE);
  lv_obj_set_style_arc_width(spinner, SPINNER_LINE, LV_PART_MAIN);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_arc_width(spinner, SPINNER_LINE, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(spinner, 1, LV_PART_INDICATOR);
  lv_obj_add_flag(spinner, LV_OBJ_FLAG_HIDDEN);
  lv_anim_delete(spinner, NULL);
  return spinner;
}

void ui_spinner_show(lv_obj_t *spinner, int visible) {
  const int shown = !lv_obj_has_flag(spinner, LV_OBJ_FLAG_HIDDEN);
  if (visible == shown) return;
  if (visible) {
    lv_obj_remove_flag(spinner, LV_OBJ_FLAG_HIDDEN);
    lv_spinner_set_anim_params(spinner, SPINNER_MS, SPINNER_ARC);
    return;
  }
  lv_obj_add_flag(spinner, LV_OBJ_FLAG_HIDDEN);
  lv_anim_delete(spinner, NULL);
}

lv_obj_t *ui_panel(lv_obj_t *screen) {
  lv_obj_t *panel = lv_obj_create(screen);
  lv_obj_remove_style_all(panel);
  lv_obj_set_pos(panel, CONTENT_X, CONTENT_Y);
  lv_obj_set_size(panel, CONTENT_WIDTH, CONTENT_HEIGHT);
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  return panel;
}

void ui_widen_for_rings(lv_obj_t *panel) {
  lv_obj_set_style_pad_hor(panel, RING_ROOM, 0);
  lv_obj_set_x(panel, lv_obj_get_style_x(panel, 0) - RING_ROOM);
  lv_obj_set_width(panel, CONTENT_WIDTH + 2 * RING_ROOM);
}

int ui_capital_top(const lv_font_t *font) {
  lv_font_glyph_dsc_t capital;
  if (!lv_font_get_glyph_dsc(font, &capital, 'H', 0)) return 0;
  return ascent_of(font) - capital.box_h;
}

int ui_capital_height(const lv_font_t *font) {
  return ascent_of(font) - ui_capital_top(font);
}

int ui_tab_label_pad_top(void) {
  return RECORDINGS_RAISE - TAB_BAR_TOP - ui_capital_top(ui_fonts.section);
}

lv_obj_t *ui_tab_track(lv_obj_t *parent, int count, lv_obj_t **boxes, lv_obj_t **labels) {
  lv_obj_t *track = lv_obj_create(parent);
  lv_obj_remove_style_all(track);
  lv_obj_remove_flag(track, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(track, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(track, TAB_GAP, 0);
  lv_obj_set_size(track, LV_SIZE_CONTENT, TAB_HEIGHT);
  lv_obj_set_pos(track, ui_px(4), TAB_BAR_TOP);
  for (int i = 0; i < count; i++) {
    boxes[i] = lv_obj_create(track);
    lv_obj_remove_style_all(boxes[i]);
    lv_obj_remove_flag(boxes[i], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(boxes[i], LV_SIZE_CONTENT, TAB_HEIGHT);
    lv_obj_set_style_radius(boxes[i], TAB_RADIUS, 0);
    lv_obj_set_style_bg_color(boxes[i], lv_color_hex(COLOUR_PRIMARY), 0);
    lv_obj_set_style_pad_hor(boxes[i], TAB_PAD, 0);
    lv_obj_set_style_pad_top(boxes[i], ui_tab_label_pad_top(), 0);
    labels[i] = ui_text(boxes[i], ui_fonts.section, COLOUR_TEXT_1, "");
  }
  return track;
}

void ui_tab_style(lv_obj_t *box, lv_obj_t *label, int active, int lit) {
  const uint32_t text = lit ? COLOUR_ON_PRIMARY : active ? COLOUR_TEXT_1 : COLOUR_TAB_INACTIVE;
  lv_obj_set_style_bg_opa(box, lit ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(text), 0);
}

int ui_top_on_baseline(const lv_font_t *font, const lv_font_t *reference, int reference_top) {
  return reference_top + ascent_of(reference) - ascent_of(font);
}

void ui_style_row(lv_obj_t *row, int focused) {
  lv_obj_set_style_bg_color(row, lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_1), 0);
  lv_obj_set_style_outline_width(row, 0, 0);
  style_focus_descendants(row, focused, 0);
}

static void style_focus_descendants(lv_obj_t *parent, int focused, int inside_fill) {
  const uint32_t count = lv_obj_get_child_count(parent);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
    const int filled = has_primary_colour(child, LV_STYLE_BG_COLOR, LV_PART_MAIN);
    if (lv_obj_check_type(child, &lv_label_class)) {
      lv_obj_set_style_text_color(child,
        lv_color_hex(inside_fill ? COLOUR_PRIMARY : COLOUR_ON_PRIMARY), LV_STATE_USER_1);
    }
    if (filled) {
      lv_obj_set_style_bg_color(child, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
    }
    if (has_primary_colour(child, LV_STYLE_BG_COLOR, LV_PART_INDICATOR)) {
      lv_obj_set_style_bg_color(child, lv_color_hex(COLOUR_ON_PRIMARY),
        LV_PART_INDICATOR | LV_STATE_USER_1);
    }
    if (focused) lv_obj_add_state(child, LV_STATE_USER_1);
    else lv_obj_remove_state(child, LV_STATE_USER_1);
    style_focus_descendants(child, focused, filled);
  }
}

static int has_primary_colour(lv_obj_t *object, lv_style_prop_t property, lv_part_t part) {
  lv_style_value_t value;
  if (lv_obj_get_local_style_prop(object, property, &value, part) != LV_STYLE_RES_FOUND) return 0;
  return lv_color_to_u32(value.color) == lv_color_to_u32(lv_color_hex(COLOUR_PRIMARY));
}

static char *copy_paragraph(char *out, const char *paragraph, size_t length, lv_obj_t *label) {
  const char *pair_start = NULL;
  const char *gap = last_word_gap(paragraph, length, &pair_start);
  if (!gap || !pair_fits(label, pair_start, (size_t)(paragraph + length - pair_start))) {
    memcpy(out, paragraph, length);
    return out + length;
  }
  const size_t before = (size_t)(gap - paragraph);
  memcpy(out, paragraph, before);
  memcpy(out + before, NO_BREAK_SPACE, 2);
  memcpy(out + before + 2, gap + 1, length - before - 1);
  return out + length + 1;
}

static const char *last_word_gap(const char *paragraph, size_t length, const char **pair_start) {
  const char *end = paragraph + length;
  while (end > paragraph && end[-1] == ' ') end--;
  const char *gap = space_before(paragraph, end);
  if (!gap || gap == paragraph) return NULL;
  const char *earlier = space_before(paragraph, gap);
  if (!earlier || earlier == paragraph) return NULL;
  *pair_start = earlier + 1;
  return gap;
}

static const char *space_before(const char *start, const char *end) {
  for (const char *cursor = end; cursor > start; cursor--) {
    if (cursor[-1] == ' ') return cursor - 1;
  }
  return NULL;
}

static int pair_fits(lv_obj_t *label, const char *pair, size_t length) {
  const int32_t width = wrap_width(label);
  if (width <= 0) return 1;
  if (length >= PAIR_TEXT_MAX) return 0;
  char text[PAIR_TEXT_MAX];
  memcpy(text, pair, length);
  text[length] = 0;
  lv_point_t size;
  lv_text_get_size(&size, text, lv_obj_get_style_text_font(label, LV_PART_MAIN),
    lv_obj_get_style_text_letter_space(label, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x <= width;
}

static int32_t wrap_width(lv_obj_t *label) {
  const int32_t padding = lv_obj_get_style_pad_left(label, LV_PART_MAIN) +
    lv_obj_get_style_pad_right(label, LV_PART_MAIN);
  const int32_t width = lv_obj_get_style_width(label, LV_PART_MAIN);
  if (LV_COORD_IS_PX(width)) return width - padding;
  const int32_t max_width = lv_obj_get_style_max_width(label, LV_PART_MAIN);
  return LV_COORD_IS_PX(max_width) ? max_width - padding : 0;
}

static size_t count_lines(const char *text) {
  size_t lines = 1;
  for (const char *cursor = text; *cursor; cursor++) lines += *cursor == '\n';
  return lines;
}

static lv_obj_t *build_flex_row(lv_obj_t *parent, int gap) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, gap, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  return row;
}

static enum hint_place place_of_key(const char *key) {
  if (!strncmp(key, "OK", 2)) return HINT_OK;
  if (!strcmp(key, "Back")) return HINT_BACK;
  return strcmp(key, "Exit") ? HINT_OTHER : HINT_EXIT;
}

static enum hint_place place_of_colour(uint32_t colour) {
  if (colour == COLOUR_RECORD || colour == COLOUR_KEY_RED) return HINT_RED;
  if (colour == COLOUR_KEY_GREEN) return HINT_GREEN;
  return colour == COLOUR_KEY_YELLOW ? HINT_YELLOW : HINT_OTHER;
}

static enum hint_place place_of(lv_obj_t *hint) {
  return (enum hint_place)(intptr_t)lv_obj_get_user_data(hint);
}

static void order_hint(lv_obj_t *hint, enum hint_place place) {
  lv_obj_t *bar = lv_obj_get_parent(hint);
  lv_obj_set_user_data(hint, (void *)(intptr_t)place);
  if (!lv_obj_has_flag(bar, HINT_BAR_FLAG)) return;
  const int32_t last = lv_obj_get_index(hint);
  int32_t index = last;
  while (index > 0 && place_of(lv_obj_get_child(bar, index - 1)) > place) index--;
  if (index < last) lv_obj_move_to_index(hint, index);
}

static lv_obj_t *build_hint_chip(lv_obj_t *hint) {
  lv_obj_t *chip = build_flex_row(hint, 0);
  lv_obj_set_height(chip, HINT_CHIP_HEIGHT);
  lv_obj_set_style_min_width(chip, HINT_CHIP_HEIGHT, 0);
  lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_hor(chip, HINT_CHIP_PAD, 0);
  lv_obj_set_style_radius(chip, HINT_CHIP_RADIUS, 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(chip, lv_color_hex(COLOUR_SURFACE_3), 0);
  return chip;
}

static lv_obj_t *finish_hint(lv_obj_t *hint, const char *text) {
  ui_text(hint, ui_fonts.meta, COLOUR_TEXT_2, text);
  return hint;
}

static void centre_on_capitals(lv_obj_t *dot, const lv_font_t *font) {
  lv_obj_set_style_translate_y(dot, ui_capital_centre_offset(font), 0);
}

int ui_capital_centre_offset(const lv_font_t *font) {
  const float capital_top = (float)ui_capital_top(font);
  const float capital_height = (float)font->line_height * CAPITAL_HEIGHT_PER_LINE;
  return (int)lroundf(capital_top + capital_height / 2 - (float)font->line_height / 2);
}

static int ascent_of(const lv_font_t *font) {
  return font->line_height - font->base_line;
}

lv_obj_t *ui_marked_text(lv_obj_t *parent, uint32_t colour, const char *text, int width) {
  lv_obj_t *group = lv_spangroup_create(parent);
  lv_obj_set_width(group, width);
  lv_spangroup_set_mode(group, LV_SPAN_MODE_BREAK);
  lv_obj_set_style_text_font(group, ui_fonts.body, 0);
  lv_obj_set_style_text_color(group, lv_color_hex(colour), 0);
  int bold = 0;
  const char *from = text;
  while (*from) {
    const char *mark = strstr(from, "**");
    const size_t length = mark ? (size_t)(mark - from) : strlen(from);
    if (length) add_marked_span(group, from, length, bold);
    if (!mark) break;
    bold = !bold;
    from = mark + 2;
  }
  lv_spangroup_refresh(group);
  return group;
}

static void add_marked_span(lv_obj_t *group, const char *text, size_t length, int bold) {
  char part[PAIR_TEXT_MAX];
  snprintf(part, sizeof part, "%.*s", (int)length, text);
  lv_span_t *span = lv_spangroup_add_span(group);
  lv_span_set_text(span, part);
  if (bold) lv_style_set_text_font(lv_span_get_style(span), ui_body_bold_font());
}

const lv_font_t *ui_body_bold_font(void) {
  static lv_font_t *font;
  if (!font) font = lv_tiny_ttf_create_data(figtree_bold, figtree_bold_size, ui_px(22));
  return font;
}

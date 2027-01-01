#include "ui_media_internal.h"

#define SHEET_WIDTH MENU_DIALOG_WIDTH
#define SHEET_PAD ui_px(24)
#define SHEET_LINE (SHEET_WIDTH - 2 * SHEET_PAD)
#define ROW_HEIGHT ui_px(52)
#define VALUE_GAP ui_px(10)

struct sheet_row {
  lv_obj_t *box;
  lv_obj_t *label;
  lv_obj_t *value;
};

static lv_obj_t *tint;
static lv_obj_t *card;
static lv_obj_t *title_label;
static lv_obj_t *detail_label;
static lv_obj_t *bar;
static struct sheet_row rows[UI_MEDIA_SHEET_ROWS];
static int row_count;
static int selected;

static lv_obj_t *build_line(const lv_font_t *font, uint32_t colour);
static void build_bar(void);
static void build_row(struct sheet_row *row);
static void fill_row(struct sheet_row *row, const char *text, const char *value);
static void style_rows(void);
static void show(lv_obj_t *object, int shown);

void ui_media_sheet_create(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  card = ui_card(tint, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, SHEET_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(6), 0);
  lv_obj_center(card);
  title_label = build_line(ui_fonts.section, COLOUR_TEXT_1);
  detail_label = build_line(ui_fonts.meta, COLOUR_TEXT_2);
  lv_obj_set_style_pad_bottom(detail_label, ui_px(10), 0);
  build_bar();
  for (int i = 0; i < UI_MEDIA_SHEET_ROWS; i++) build_row(&rows[i]);
}

void ui_media_sheet_show(const struct ui_media_sheet *sheet, int row) {
  ui_set_wrapped_text(title_label, sheet->title);
  ui_set_wrapped_text(detail_label, sheet->detail);
  show(detail_label, sheet->detail[0] != 0);
  show(bar, sheet->percent >= 0);
  lv_bar_set_value(bar, sheet->percent, LV_ANIM_OFF);
  row_count = sheet->count;
  selected = row < row_count ? row : row_count - 1;
  for (int i = 0; i < UI_MEDIA_SHEET_ROWS; i++) {
    show(rows[i].box, i < row_count);
    if (i < row_count) fill_row(&rows[i], sheet->rows[i], sheet->values[i]);
  }
  style_rows();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
}

void ui_media_sheet_hide(void) {
  if (tint) lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_media_sheet_open(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_media_sheet_row(void) {
  return selected;
}

void ui_media_sheet_step(int delta) {
  selected = ui_step_row(selected, row_count, delta);
  style_rows();
}

static lv_obj_t *build_line(const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(card, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, SHEET_LINE);
  return label;
}

static void build_bar(void) {
  bar = lv_bar_create(card);
  lv_obj_set_size(bar, SHEET_LINE, ui_px(4));
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_margin_bottom(bar, ui_px(12), 0);
}

static void build_row(struct sheet_row *row) {
  row->box = lv_obj_create(card);
  lv_obj_remove_style_all(row->box);
  lv_obj_set_size(row->box, SHEET_LINE, ROW_HEIGHT);
  lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row->box, ui_px(18), 0);
  lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
  row->label = ui_text(row->box, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_obj_align(row->label, LV_ALIGN_LEFT_MID, 0, 0);
  row->value = lv_obj_create(row->box);
  lv_obj_remove_style_all(row->value);
  lv_obj_set_size(row->value, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_remove_flag(row->value, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(row->value, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row->value, VALUE_GAP, 0);
  ui_text(row->value, ui_fonts.body, COLOUR_TEXT_1, "‹");
  ui_text(row->value, ui_fonts.body, COLOUR_TEXT_1, "");
  ui_text(row->value, ui_fonts.body, COLOUR_TEXT_1, "›");
  lv_obj_align(row->value, LV_ALIGN_RIGHT_MID, 0, 0);
}

static void fill_row(struct sheet_row *row, const char *text, const char *value) {
  lv_label_set_text(row->label, text);
  show(row->value, value != NULL);
  if (value) lv_label_set_text(lv_obj_get_child(row->value, 1), value);
}

static void style_rows(void) {
  for (int i = 0; i < row_count; i++) {
    const int focused = i == selected;
    const lv_color_t text = lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1);
    lv_obj_set_style_bg_color(rows[i].box,
      lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
    lv_obj_set_style_text_color(rows[i].label, text, 0);
    for (int part = 0; part < 3; part++) {
      lv_obj_set_style_text_color(lv_obj_get_child(rows[i].value, part), text, 0);
    }
  }
}

static void show(lv_obj_t *object, int shown) {
  if (shown) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

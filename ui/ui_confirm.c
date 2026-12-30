#include "ui_internal.h"

#define CARD_WIDTH ui_px(560)
#define CARD_PAD ui_px(24)
#define INNER_WIDTH (CARD_WIDTH - 2 * CARD_PAD)
#define ROW_HEIGHT ui_px(52)
#define ROW_COUNT 2
#define ACTION_ROW 1

static lv_obj_t *tint;
static lv_obj_t *card;
static lv_obj_t *title_label;
static lv_obj_t *detail_label;
static lv_obj_t *rows[ROW_COUNT];
static lv_obj_t *row_labels[ROW_COUNT];
static int selected;
static void (*confirmed)(void);

static lv_obj_t *build_line(const lv_font_t *font, uint32_t colour);
static void build_row(int index);
static void style_rows(void);

void ui_confirm_create(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  card = ui_card(tint, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, CARD_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(6), 0);
  title_label = build_line(ui_fonts.section, COLOUR_TEXT_1);
  detail_label = build_line(ui_fonts.meta, COLOUR_TEXT_2);
  lv_obj_set_style_pad_bottom(detail_label, ui_px(10), 0);
  for (int i = 0; i < ROW_COUNT; i++) build_row(i);
}

void ui_confirm_show(const struct ui_confirm *question) {
  confirmed = question->confirmed;
  selected = 0;
  ui_set_wrapped_text(title_label, question->title);
  ui_set_wrapped_text(detail_label, question->detail);
  lv_label_set_text(row_labels[0], question->keep ? question->keep : "Cancel");
  lv_label_set_text(row_labels[ACTION_ROW], question->action);
  style_rows();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
  lv_obj_update_layout(card);
  lv_obj_set_pos(card, CONTENT_X + (CONTENT_WIDTH - CARD_WIDTH) / 2,
    CONTENT_Y + (CONTENT_HEIGHT - RECORDINGS_RAISE - lv_obj_get_height(card)) / 2);
}

int ui_confirm_open(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

void ui_confirm_hide(void) {
  if (tint) lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_confirm_handle_key(enum ui_key key) {
  if (!ui_confirm_open()) return 0;
  if (key == UI_KEY_UP) selected = ui_step_row(selected, ROW_COUNT, -1);
  if (key == UI_KEY_DOWN) selected = ui_step_row(selected, ROW_COUNT, 1);
  style_rows();
  const int closes = key == UI_KEY_BACK || key == UI_KEY_LEFT || key == UI_KEY_EXIT ||
    key == UI_KEY_MENU || key == UI_KEY_OK;
  if (closes) ui_confirm_hide();
  if (key == UI_KEY_OK && selected == ACTION_ROW) confirmed();
  return key != UI_KEY_MENU;
}

static lv_obj_t *build_line(const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(card, font, colour, "");
  lv_obj_set_width(label, INNER_WIDTH);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  return label;
}

static void build_row(int index) {
  lv_obj_t *row = lv_obj_create(card);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, INNER_WIDTH, ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(18), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  row_labels[index] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_obj_align(row_labels[index], LV_ALIGN_LEFT_MID, 0, 0);
  rows[index] = row;
}

static void style_rows(void) {
  for (int i = 0; i < ROW_COUNT; i++) {
    const int focused = i == selected;
    const uint32_t resting = i == ACTION_ROW ? COLOUR_RECORD : COLOUR_TEXT_1;
    lv_obj_set_style_bg_color(rows[i], lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2),
      0);
    lv_obj_set_style_text_color(row_labels[i], lv_color_hex(focused ? COLOUR_ON_PRIMARY : resting),
      0);
  }
}

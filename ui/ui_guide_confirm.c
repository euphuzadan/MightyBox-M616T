#include "ui_guide_internal.h"

#define CONFIRM_WIDTH MENU_DIALOG_WIDTH
#define CONFIRM_PAD ui_px(24)
#define CONFIRM_ROW_HEIGHT ui_px(52)
#define CONFIRM_ROWS 2
#define KEEP_ROW 0
#define STOP_ROW 1

static const char *const row_names[CONFIRM_ROWS] = {"Keep recording", "End recording"};

static lv_obj_t *backdrop;
static lv_obj_t *card;
static lv_obj_t *programme_label;
static lv_obj_t *rows[CONFIRM_ROWS];
static lv_obj_t *labels[CONFIRM_ROWS];
static int selected;

static lv_obj_t *full_width_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour,
  const char *value);
static void build_row(lv_obj_t *parent, int index);
static void style_rows(void);

void ui_guide_confirm_create(lv_obj_t *parent) {
  backdrop = ui_modal_tint(parent);
  card = ui_card(backdrop, CONFIRM_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, CONFIRM_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(6), 0);
  lv_obj_center(card);
  full_width_text(card, ui_fonts.section, COLOUR_TEXT_1, "End recording?");
  programme_label = full_width_text(card, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_label_set_long_mode(programme_label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(programme_label, lv_font_get_line_height(ui_fonts.meta));
  lv_obj_t *kept = full_width_text(card, ui_fonts.meta, COLOUR_TEXT_2,
    "The part already recorded is kept");
  lv_obj_set_style_pad_bottom(kept, ui_px(10), 0);
  for (int i = 0; i < CONFIRM_ROWS; i++) build_row(card, i);
}

void ui_guide_confirm_show(const char *programme) {
  lv_label_set_text(programme_label, programme);
  selected = KEEP_ROW;
  style_rows();
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(backdrop);
}

void ui_guide_confirm_hide(void) {
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_guide_confirm_open(void) {
  return !lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

enum ui_guide_confirm_answer ui_guide_confirm_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) return UI_GUIDE_CONFIRM_KEEP;
  if (key == UI_KEY_UP) selected = ui_step_row(selected, CONFIRM_ROWS, -1);
  if (key == UI_KEY_DOWN) selected = ui_step_row(selected, CONFIRM_ROWS, 1);
  style_rows();
  if (key != UI_KEY_OK) return UI_GUIDE_CONFIRM_PENDING;
  return selected == STOP_ROW ? UI_GUIDE_CONFIRM_STOP : UI_GUIDE_CONFIRM_KEEP;
}

static lv_obj_t *full_width_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour,
  const char *value) {
  lv_obj_t *label = ui_text(parent, font, colour, value);
  lv_obj_set_width(label, CONFIRM_WIDTH - 2 * CONFIRM_PAD);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  ui_set_wrapped_text(label, value);
  return label;
}

static void build_row(lv_obj_t *parent, int index) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, CONFIRM_WIDTH - 2 * CONFIRM_PAD, CONFIRM_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(18), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  labels[index] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, row_names[index]);
  lv_obj_align(labels[index], LV_ALIGN_LEFT_MID, 0, 0);
  rows[index] = row;
}

static void style_rows(void) {
  for (int i = 0; i < CONFIRM_ROWS; i++) {
    const int focused = i == selected;
    const uint32_t resting = i == STOP_ROW ? COLOUR_RECORD : COLOUR_TEXT_1;
    lv_obj_set_style_bg_color(rows[i], lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2),
      0);
    lv_obj_set_style_text_color(labels[i], lv_color_hex(focused ? COLOUR_ON_PRIMARY : resting), 0);
  }
}

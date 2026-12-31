#include <stdio.h>
#include "ui_settings_rows.h"

#define ABOUT_X ui_px(4)
#define LINE_GAP ui_px(8)
#define BLOCK_GAP ui_px(28)
#define QR_SIZE ui_px(144)
#define QUIET_MODULES 3
#define QR_TEXT_GAP ui_px(12)
#define CREDITS_X ui_px(480)
#define CREDITS_WIDTH (CONTENT_WIDTH - CREDITS_X - ROW_INSET)
#define CREDIT_ROW_HEIGHT ui_px(48)
#define CREDIT_ROW_GAP LIST_ROW_GAP
#define CREDIT_PAD ui_px(20)
#define REPO_ADDRESS "https://github.com/furey/freetvbox"

struct credit {
  const char *name;
  const char *licence;
};

static const struct credit credits[] = {
  {"LVGL", "MIT"},
  {"cJSON", "MIT"},
  {"lodepng", "zlib"},
  {"Figtree font", "SIL OFL"},
  {"TVHeadend", "GPL-3.0"},
  {"Freeview", "Programme data and images"},
  {"Game art", "Made with Google Gemini"},
};

static lv_obj_t *version_label;

static int build_product(lv_obj_t *page, int y);
static int build_repo(lv_obj_t *page, int y);
static lv_obj_t *build_code(lv_obj_t *page, int y);
static void build_credits(lv_obj_t *page, int y);
static void build_credit(lv_obj_t *list, const struct credit *credit);
static lv_obj_t *place_text(lv_obj_t *page, const lv_font_t *font, uint32_t colour,
  const char *text, int x, int y);
static int next_line(const lv_font_t *font, int y);

void ui_about_create(lv_obj_t *page, int top) {
  int y = build_product(page, top);
  y = build_repo(page, y + BLOCK_GAP);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "Free and open source under GPL-3.0.", ABOUT_X,
    y + BLOCK_GAP);
  build_credits(page, top);
}

void ui_about_set_version(const char *version) {
  lv_label_set_text_fmt(version_label, "Version %s (RC3)", version);
}

static int build_product(lv_obj_t *page, int y) {
  place_text(page, ui_fonts.section, COLOUR_TEXT_1, "MightyBox", ABOUT_X, y);
  y = next_line(ui_fonts.section, y);
  version_label = place_text(page, ui_fonts.body, COLOUR_TEXT_2, "", ABOUT_X, y);
  y = next_line(ui_fonts.body, y) + BLOCK_GAP - LINE_GAP;
  place_text(page, ui_fonts.body, COLOUR_TEXT_1, "Fork by @euphuzadan", ABOUT_X, y);
  y = next_line(ui_fonts.body, y);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "Based on Freetvbox", ABOUT_X, y);
  y = next_line(ui_fonts.body, y);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "by James Furey", ABOUT_X, y);
  return next_line(ui_fonts.body, y) - LINE_GAP;
}

static int build_repo(lv_obj_t *page, int y) {
  lv_obj_t *box = build_code(page, y);
  const int box_height = lv_obj_get_height(box);
  const int text_x = lv_obj_get_x(box) + lv_obj_get_width(box) + QR_TEXT_GAP;
  const int text_height = next_line(ui_fonts.section, 0) + lv_font_get_line_height(ui_fonts.body);
  const int text_y = y + (box_height - text_height) / 2;
  place_text(page, ui_fonts.section, COLOUR_TEXT_1, "Original project", text_x, text_y);
  place_text(page, ui_fonts.body, COLOUR_TEXT_2, "github.com/furey/freetvbox", text_x,
    next_line(ui_fonts.section, text_y));
  return y + box_height;
}

static lv_obj_t *build_code(lv_obj_t *page, int y) {
  lv_obj_t *box = ui_qr_create(page);
  const struct ui_qr_size size = {QR_SIZE, QUIET_MODULES};
  lv_obj_set_pos(box, ABOUT_X - ui_qr_set(box, REPO_ADDRESS, &size), y);
  lv_obj_update_layout(box);
  return box;
}

static void build_credits(lv_obj_t *page, int y) {
  place_text(page, ui_fonts.meta, COLOUR_TEXT_3, "Credits", CREDITS_X + CREDIT_PAD,
    ui_settings_heading_line(ui_fonts.meta));
  lv_obj_t *list = lv_obj_create(page);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, CREDITS_X, y);
  lv_obj_set_size(list, CREDITS_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, CREDIT_ROW_GAP, 0);
  lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  const int count = (int)(sizeof credits / sizeof credits[0]);
  for (int i = 0; i < count; i++) build_credit(list, &credits[i]);
}

static void build_credit(lv_obj_t *list, const struct credit *credit) {
  lv_obj_t *row = lv_obj_create(list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, CREDITS_WIDTH, CREDIT_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_color(row, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, CREDIT_PAD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *name = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, credit->name);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, ui_px(-1));
  lv_obj_t *licence = ui_text(row, ui_fonts.body, COLOUR_TEXT_2, credit->licence);
  lv_obj_align(licence, LV_ALIGN_RIGHT_MID, 0, ui_px(-1));
}

static lv_obj_t *place_text(lv_obj_t *page, const lv_font_t *font, uint32_t colour,
  const char *text, int x, int y) {
  lv_obj_t *label = ui_text(page, font, colour, text);
  lv_obj_set_pos(label, x, y);
  return label;
}

static int next_line(const lv_font_t *font, int y) {
  return y + lv_font_get_line_height(font) + LINE_GAP;
}

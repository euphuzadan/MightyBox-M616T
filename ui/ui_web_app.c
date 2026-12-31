#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define WEB_APP_X ui_px(4)
#define INTRO_GAP ui_px(24)
#define TILE_SIZE ui_px(248)
#define QUIET_MODULES 3
#define COLUMN_GAP ui_px(40)
#define COLUMN_WIDTH (CONTENT_WIDTH - WEB_APP_X - TILE_SIZE - COLUMN_GAP - ROW_INSET)
#define COLUMN_LINE_GAP ui_px(4)
#define USES_GAP ui_px(20)
#define USE_GAP ui_px(6)
#define DOT_SIZE ui_px(8)
#define DOT_GAP ui_px(14)
#define TIPS_GAP ui_px(28)
#define TIP_WIDTH (CONTENT_WIDTH - 2 * WEB_APP_X)
#define LINK_TEXT (UI_TEXT + 16)

static const char *const uses[] = {
  "Use your phone as a remote",
  "See the TV guide and set recordings",
  "Download recordings to a computer",
};

static lv_obj_t *tile;
static lv_obj_t *tile_note;
static lv_obj_t *column;
static lv_obj_t *prompt;
static lv_obj_t *address_label;
static lv_obj_t *fix;
static char shown_address[UI_TEXT];

static int build_intro(lv_obj_t *page, int y);
static void build_tile(lv_obj_t *page, int y);
static void build_column(lv_obj_t *page);
static void build_use(lv_obj_t *list, const char *text);
static void build_tips(lv_obj_t *page, int y);
static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static void show_connected(const char *address);
static void show_offline(void);
static void show_tile(uint32_t colour, int with_code);
static void place_column(void);
static void set_hidden(lv_obj_t *object, int hidden);

void ui_web_app_create(lv_obj_t *page, int top) {
  const int tile_y = build_intro(page, top) + INTRO_GAP;
  build_tile(page, tile_y);
  build_column(page);
  build_tips(page, tile_y + TILE_SIZE + TIPS_GAP);
  show_offline();
}

void ui_web_app_set_address(const char *address) {
  if (!strcmp(shown_address, address)) return;
  snprintf(shown_address, sizeof shown_address, "%s", address);
  if (shown_address[0]) show_connected(shown_address);
  else show_offline();
  ui_web_text_refresh();
}

static int build_intro(lv_obj_t *page, int y) {
  lv_obj_t *intro = build_line(page, ui_fonts.body, COLOUR_TEXT_2, TIP_WIDTH);
  ui_set_wrapped_text(intro,
    "Use MightyBox from a phone, tablet or computer on the same home network.");
  lv_obj_set_pos(intro, WEB_APP_X, y);
  lv_obj_update_layout(intro);
  return y + lv_obj_get_height(intro);
}

static void build_tile(lv_obj_t *page, int y) {
  tile = ui_qr_create(page);
  lv_obj_set_y(tile, y);
  tile_note = ui_text(tile, ui_fonts.body, COLOUR_TEXT_3, "No network");
  lv_obj_center(tile_note);
}

static void build_column(lv_obj_t *page) {
  column = lv_obj_create(page);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, COLUMN_LINE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  prompt = build_line(column, ui_fonts.body, COLOUR_TEXT_2, COLUMN_WIDTH);
  address_label = build_line(column, ui_fonts.section, COLOUR_TEXT_1, COLUMN_WIDTH);
  fix = build_line(column, ui_fonts.body, COLOUR_TEXT_2, COLUMN_WIDTH);
  lv_obj_t *list = lv_obj_create(column);
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, USE_GAP, 0);
  lv_obj_set_style_margin_top(list, USES_GAP, 0);
  lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  const int count = (int)(sizeof uses / sizeof uses[0]);
  for (int i = 0; i < count; i++) build_use(list, uses[i]);
}

static void build_use(lv_obj_t *list, const char *text) {
  lv_obj_t *row = lv_obj_create(list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, DOT_GAP, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  ui_text(row, ui_fonts.body, COLOUR_TEXT_1, text);
}

static void build_tips(lv_obj_t *page, int y) {
  lv_obj_t *tips = build_line(page, ui_fonts.body, COLOUR_TEXT_2, TIP_WIDTH);
  ui_set_wrapped_text(tips, "Add it to your phone's home screen to open it in one tap.\n"
    "The first time, pair your phone with a code shown on the TV.");
  lv_obj_set_style_text_line_space(tips, ui_px(8), 0);
  lv_obj_set_pos(tips, WEB_APP_X, y);
}

static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, width);
  return label;
}

static void show_connected(const char *address) {
  char link[LINK_TEXT];
  snprintf(link, sizeof link, "http://%s", address);
  const struct ui_qr_size size = {TILE_SIZE, QUIET_MODULES};
  lv_obj_set_x(tile, WEB_APP_X - ui_qr_set(tile, link, &size));
  show_tile(COLOUR_BG, 1);
  ui_set_wrapped_text(prompt, "Scan the code, or type this address in a browser:");
  set_hidden(prompt, 0);
  lv_label_set_text(address_label, address);
  lv_obj_set_style_text_color(address_label, lv_color_hex(COLOUR_TEXT_1), 0);
  set_hidden(fix, 1);
  place_column();
}

static void show_offline(void) {
  lv_obj_set_size(tile, TILE_SIZE, TILE_SIZE);
  lv_obj_set_x(tile, WEB_APP_X);
  show_tile(COLOUR_SURFACE_1, 0);
  set_hidden(prompt, 1);
  lv_label_set_text(address_label, "Not connected");
  lv_obj_set_style_text_color(address_label, lv_color_hex(COLOUR_TEXT_2), 0);
  ui_set_wrapped_text(fix, "Plug in Ethernet, or choose Wi-Fi in Settings › Network.");
  set_hidden(fix, 0);
  place_column();
}

const char *ui_web_app_address(void) {
  return shown_address;
}

static void show_tile(uint32_t colour, int with_code) {
  lv_obj_set_style_bg_color(tile, lv_color_hex(colour), 0);
  set_hidden(ui_qr_code(tile), !with_code);
  set_hidden(tile_note, with_code);
}

static void place_column(void) {
  lv_obj_update_layout(column);
  lv_obj_align_to(column, tile, LV_ALIGN_OUT_RIGHT_MID, COLUMN_GAP, 0);
}

static void set_hidden(lv_obj_t *object, int hidden) {
  if (hidden) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
}

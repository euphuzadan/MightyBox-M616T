#include "fonts.h"
#include "ui_disk_screen.h"
#include "ui_internal.h"

#define DESIGN_HEIGHT 720
#define TITLE_PX 44
#define BODY_PX 28
#define TEXT_WIDTH 1040
#define TITLE_GAP 28
#define LINE_GAP 12
#define HELP_GAP 32
#define CODE_SIZE 198
#define CODE_GAP 28
#define BACKGROUND 0x0b1117
#define TITLE_COLOUR 0xf2f5f7
#define BODY_COLOUR 0xa9b4be
#define HELP_ADDRESS "furey.github.io/freetvbox/hard-drive"
#define HELP_LINK "https://" HELP_ADDRESS

static lv_obj_t *heading_label;
static lv_obj_t *body_label;
static lv_obj_t *help;

static lv_obj_t *add_column(lv_obj_t *parent, int height);
static lv_obj_t *add_label(lv_obj_t *column, const char *text, lv_font_t *font, uint32_t colour,
  int width);
static void add_code(lv_obj_t *column, int height);
static int scaled(int value, int height);

void ui_disk_screen_create(lv_obj_t *screen, int height) {
  lv_obj_set_style_bg_color(screen, lv_color_hex(BACKGROUND), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_t *column = add_column(screen, height);
  lv_obj_center(column);
  lv_font_t *title = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size,
    scaled(TITLE_PX, height));
  lv_font_t *body = lv_tiny_ttf_create_data(figtree_medium, figtree_medium_size,
    scaled(BODY_PX, height));
  const int width = scaled(TEXT_WIDTH, height);
  heading_label = add_label(column, "The hard drive isn't working", title, TITLE_COLOUR, width);
  lv_obj_set_style_margin_bottom(heading_label, scaled(TITLE_GAP - LINE_GAP, height), 0);
  body_label = add_label(column, "Switch the box off at the wall,\nwait a minute and switch it on again.",
    body, BODY_COLOUR, width);
  help = add_column(column, height);
  lv_obj_set_style_margin_top(help, scaled(HELP_GAP - LINE_GAP, height), 0);
  add_label(help, "If this message comes back, scan the code or go to", body, BODY_COLOUR, width);
  add_code(help, height);
  add_label(help, HELP_ADDRESS, body, TITLE_COLOUR, width);
}

void ui_disk_screen_set_text(const char *title, const char *body) {
  lv_label_set_text(heading_label, title);
  lv_label_set_text(body_label, body);
  lv_obj_add_flag(help, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *add_column(lv_obj_t *parent, int height) {
  lv_obj_t *column = lv_obj_create(parent);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(column, scaled(LINE_GAP, height), 0);
  return column;
}

static lv_obj_t *add_label(lv_obj_t *column, const char *text, lv_font_t *font, uint32_t colour,
  int width) {
  lv_obj_t *label = lv_label_create(column);
  lv_label_set_text(label, text);
  lv_obj_set_width(label, width);
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
  return label;
}

static void add_code(lv_obj_t *column, int height) {
  lv_obj_t *code = ui_qr_create(column);
  ui_qr_set(code, HELP_LINK, &(struct ui_qr_size){.largest_box = scaled(CODE_SIZE, height)});
  lv_obj_set_style_margin_ver(code, scaled(CODE_GAP - LINE_GAP, height), 0);
}

static int scaled(int value, int height) {
  return value * height / DESIGN_HEIGHT;
}

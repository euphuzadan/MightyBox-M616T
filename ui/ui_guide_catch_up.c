#include <stdio.h>
#include <string.h>
#include "ui_catch_up_rules.h"
#include "ui_guide_internal.h"

#define TITLE_WIDTH (SCREEN_WIDTH - 2 * ui_px(120))
#define TITLE_LINES 2
#define COLUMN_Y ui_px(118)
#define TEXT_GAP ui_px(12)
#define CODE_GAP ui_px(36)
#define CODE_SIZE ui_px(248)
#define HINT_BOTTOM ui_px(40)

static lv_obj_t *page;
static lv_obj_t *title_label;
static lv_obj_t *code;
static lv_obj_t *hint_bar;

static void build_page(lv_obj_t *screen);
static void set_title(const char *programme, const char *service);
static int title_fits(const char *title);
static lv_obj_t *centred_text(lv_obj_t *column, const lv_font_t *font, uint32_t colour);

void ui_guide_catch_up_show(lv_obj_t *screen, const char *channel_name, const char *programme) {
  char address[UI_CATCH_UP_ADDRESS_LIMIT];
  if (!ui_catch_up_address(channel_name, programme, address, sizeof address)) return;
  if (!page) build_page(screen);
  set_title(programme, ui_catch_up_name(channel_name));
  ui_qr_set(code, address, &(struct ui_qr_size){.largest_box = CODE_SIZE});
  ui_wayfinding_hints(hint_bar, "Close", ui_exit_leaves_menu());
  lv_obj_remove_flag(page, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(page);
}

void ui_guide_catch_up_hide(void) {
  if (page) lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
}

int ui_guide_catch_up_showing(void) {
  return page && !lv_obj_has_flag(page, LV_OBJ_FLAG_HIDDEN);
}

static void build_page(lv_obj_t *screen) {
  page = ui_modal_tint(screen);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
  lv_obj_t *column = lv_obj_create(page);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, SCREEN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_y(column, COLUMN_Y);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(column, TEXT_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  title_label = centred_text(column, ui_fonts.display, COLOUR_TEXT_1);
  lv_obj_t *lead = centred_text(column, ui_fonts.body, COLOUR_TEXT_2);
  ui_set_wrapped_text(lead, "Scan the code with a phone camera. Needs the internet.");
  code = ui_qr_create(column);
  lv_obj_set_style_margin_top(code, CODE_GAP - TEXT_GAP, 0);
  hint_bar = ui_hint_bar(page, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(hint_bar, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -HINT_BOTTOM);
}

static void set_title(const char *programme, const char *service) {
  char title[UI_LONG_TEXT * 3];
  snprintf(title, sizeof title, "Find %s on %s", programme, service);
  for (size_t kept = strlen(programme); kept && !title_fits(title);) {
    while (kept && programme[--kept] != ' ') continue;
    snprintf(title, sizeof title, "Find %.*s… on %s", (int)kept, programme, service);
  }
  ui_set_wrapped_text(title_label, title);
}

static int title_fits(const char *title) {
  lv_point_t size;
  lv_text_get_size(&size, title, ui_fonts.display, 0, 0, TITLE_WIDTH, LV_TEXT_FLAG_NONE);
  return size.y <= TITLE_LINES * lv_font_get_line_height(ui_fonts.display);
}

static lv_obj_t *centred_text(lv_obj_t *column, const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(column, font, colour, "");
  lv_obj_set_width(label, TITLE_WIDTH);
  lv_obj_set_style_max_height(label, TITLE_LINES * lv_font_get_line_height(font), 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  return label;
}

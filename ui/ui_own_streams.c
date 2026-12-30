#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define SILENT_GLOBE_SIZE ui_px(64)
#define SILENT_TEXT_WIDTH ui_px(1000)
#define SILENT_HINT_BOTTOM ui_px(40)
#define SILENT_GAP ui_px(18)
#define PAGE_X ui_px(4)
#define PAGE_WIDTH (CONTENT_WIDTH - 2 * PAGE_X)
#define LEAD_GAP ui_px(24)
#define CODE_SIZE ui_px(248)
#define QUIET_MODULES 3
#define COLUMN_GAP ui_px(40)
#define COLUMN_WIDTH (PAGE_WIDTH - CODE_SIZE - COLUMN_GAP)
#define COLUMN_LINE_GAP ui_px(4)
#define STEPS_GAP ui_px(20)
#define COUNT_GAP ui_px(28)
#define COUNT_GLOBE_SIZE ui_px(20)
#define LINK_ENDING "/#settings/streams"
#define LINK_TEXT (UI_TEXT + 32)

static lv_obj_t *silent_layer;
static lv_obj_t *silent_name;
static lv_obj_t *silent_check;
static lv_obj_t *silent_lines;
static lv_obj_t *silent_hints;
static lv_obj_t *code;
static lv_obj_t *column;
static lv_obj_t *prompt;
static lv_obj_t *address_label;
static lv_obj_t *steps;
static lv_obj_t *count_label;
static lv_obj_t *count_globe;
static char shown_address[UI_TEXT];
static int radio_total;
static int tv_total;

static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static void show_link(void);
static void show_count(void);
static void place_globe_after_text(void);
static void set_hidden(lv_obj_t *object, int hidden);

void ui_stream_silent_build(lv_obj_t *screen) {
  silent_layer = lv_obj_create(screen);
  lv_obj_remove_style_all(silent_layer);
  lv_obj_set_size(silent_layer, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(silent_layer, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(silent_layer, LV_OPA_COVER, 0);
  lv_obj_remove_flag(silent_layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *lines = lv_obj_create(silent_layer);
  silent_lines = lines;
  lv_obj_remove_style_all(lines);
  lv_obj_set_size(lines, SCREEN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(lines, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(lines, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(lines, SILENT_GAP, 0);
  lv_obj_remove_flag(lines, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_center(lines);
  ui_glyph_set(ui_glyph_create(lines, SILENT_GLOBE_SIZE), UI_GLYPH_GLOBE, 0);
  silent_name = ui_text(lines, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_label_set_long_mode(silent_name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_max_width(silent_name, SILENT_TEXT_WIDTH, 0);
  ui_text(lines, ui_fonts.body, COLOUR_TEXT_2, UI_CHANNEL_SILENT_TEXT);
  silent_check = ui_text(lines, ui_fonts.meta, COLOUR_TEXT_3, UI_STREAM_CHECK_TEXT);
  silent_hints = ui_hint_bar(silent_layer, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(silent_hints, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -SILENT_HINT_BOTTOM);
  ui_channel_change_hint(silent_hints);
  lv_obj_add_flag(silent_layer, LV_OBJ_FLAG_HIDDEN);
}

void ui_stream_silent_show(const char *name, const char *check, int details) {
  if (!name) {
    set_hidden(silent_layer, 1);
    return;
  }
  char fitted[UI_LONG_TEXT * 2];
  ui_text_fit(fitted, sizeof fitted, silent_name, name, SILENT_TEXT_WIDTH, 1);
  if (strcmp(lv_label_get_text(silent_name), fitted)) lv_label_set_text(silent_name, fitted);
  if (strcmp(lv_label_get_text(silent_check), check)) lv_label_set_text(silent_check, check);
  lv_obj_move_background(silent_layer);
  set_hidden(silent_lines, !details);
  set_hidden(silent_hints, !details);
  set_hidden(silent_layer, 0);
}

int ui_stream_silent_showing(void) {
  return silent_layer && !lv_obj_has_flag(silent_layer, LV_OBJ_FLAG_HIDDEN);
}

void ui_own_streams_create(lv_obj_t *page, int top) {
  lv_obj_t *lead = build_line(page, ui_fonts.body, COLOUR_TEXT_2, PAGE_WIDTH);
  ui_set_wrapped_text(lead, "Add internet radio and TV streams from a phone or computer.");
  lv_obj_set_pos(lead, PAGE_X, top);
  lv_obj_update_layout(lead);
  const int code_y = top + lv_obj_get_height(lead) + LEAD_GAP;
  code = ui_qr_create(page);
  lv_obj_set_size(code, CODE_SIZE, CODE_SIZE);
  lv_obj_set_pos(code, PAGE_X, code_y);
  column = lv_obj_create(page);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, COLUMN_LINE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  prompt = build_line(column, ui_fonts.body, COLOUR_TEXT_2, COLUMN_WIDTH);
  address_label = build_line(column, ui_fonts.body, COLOUR_TEXT_1, COLUMN_WIDTH);
  steps = build_line(column, ui_fonts.body, COLOUR_TEXT_2, COLUMN_WIDTH);
  lv_obj_set_style_margin_top(steps, STEPS_GAP, 0);
  count_label = build_line(page, ui_fonts.body, COLOUR_TEXT_2, PAGE_WIDTH);
  lv_obj_set_pos(count_label, PAGE_X, code_y + CODE_SIZE + COUNT_GAP);
  count_globe = ui_glyph_create(page, COUNT_GLOBE_SIZE);
  ui_glyph_set(count_globe, UI_GLYPH_GLOBE, 0);
  show_link();
  show_count();
}

void ui_own_streams_set_address(const char *address) {
  if (!strcmp(shown_address, address)) return;
  snprintf(shown_address, sizeof shown_address, "%s", address);
  if (code) show_link();
}

void ui_own_streams_set_totals(int radio, int tv) {
  if (radio == radio_total && tv == tv_total) return;
  radio_total = radio;
  tv_total = tv;
  if (count_label) show_count();
}

const char *ui_own_streams_group_summary(void) {
  static char text[UI_TEXT];
  const int total = radio_total + tv_total;
  if (!total) return "";
  snprintf(text, sizeof text, "%d of your own", total);
  return text;
}

const char *ui_own_streams_summary(void) {
  static char text[UI_TEXT];
  if (!radio_total && !tv_total) return "None";
  if (!tv_total) snprintf(text, sizeof text, "%d radio", radio_total);
  else if (!radio_total) snprintf(text, sizeof text, "%d TV", tv_total);
  else snprintf(text, sizeof text, "%d radio, %d TV", radio_total, tv_total);
  return text;
}

static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, width);
  return label;
}

static void show_link(void) {
  const int connected = shown_address[0] != 0;
  if (connected) {
    char link[LINK_TEXT];
    snprintf(link, sizeof link, "http://%s" LINK_ENDING, shown_address);
    const struct ui_qr_size size = {CODE_SIZE, QUIET_MODULES};
    lv_obj_set_x(code, PAGE_X - ui_qr_set(code, link, &size));
    ui_set_wrapped_text(prompt, "Scan the code, or type this address in a browser:");
    ui_set_wrapped_text(steps, "Then open Settings › Channels › Your streams.");
  } else {
    ui_set_wrapped_text(steps, "Plug in Ethernet, or choose a network in Settings › Network › Wi-Fi.");
  }
  lv_label_set_text(address_label, connected ? shown_address : "Not connected");
  set_hidden(code, !connected);
  set_hidden(prompt, !connected);
  lv_obj_update_layout(column);
  lv_obj_align_to(column, code, LV_ALIGN_OUT_RIGHT_MID, COLUMN_GAP, 0);
}

static void show_count(void) {
  const int total = radio_total + tv_total;
  set_hidden(count_label, !total);
  set_hidden(count_globe, !total);
  if (!total) return;
  char radio[UI_TEXT] = "";
  char tv[UI_TEXT] = "";
  if (radio_total) {
    snprintf(radio, sizeof radio, "%d radio station%s", radio_total, radio_total == 1 ? "" : "s");
  }
  if (tv_total) snprintf(tv, sizeof tv, "%d TV channel%s", tv_total, tv_total == 1 ? "" : "s");
  char text[UI_LONG_TEXT * 3];
  snprintf(text, sizeof text, "%s%s%s added. In Radio and Live TV,\nyour streams have this mark:",
    radio, radio_total && tv_total ? " and " : "", tv);
  lv_label_set_text(count_label, text);
  place_globe_after_text();
}

static void place_globe_after_text(void) {
  lv_obj_update_layout(count_label);
  const char *text = lv_label_get_text(count_label);
  const char *last = strrchr(text, '\n');
  const int line = lv_font_get_line_height(ui_fonts.body);
  lv_point_t size;
  lv_text_get_size(&size, last ? last + 1 : text, ui_fonts.body, 0, 0, LV_COORD_MAX,
    LV_TEXT_FLAG_NONE);
  const int bottom = lv_obj_get_y(count_label) + lv_obj_get_height(count_label);
  const int centre = bottom - line + ui_capital_centre_offset(ui_fonts.body) + line / 2;
  lv_obj_set_pos(count_globe, PAGE_X + size.x + lv_font_get_glyph_width(ui_fonts.body, ' ', 0),
    centre - COUNT_GLOBE_SIZE / 2);
}

static void set_hidden(lv_obj_t *object, int hidden) {
  if (!object) return;
  if (hidden) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
}

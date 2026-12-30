#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define TEXT_X ui_px(4)
#define TEXT_WIDTH ui_px(720)
#define LINE_GAP ui_px(10)
#define BAR_WIDTH ui_px(600)
#define BAR_HEIGHT ui_px(8)
#define TILE_SIZE ui_px(280)
#define QUIET_MODULES 3
#define COLUMN_GAP ui_px(40)
#define COLUMN_WIDTH (CONTENT_WIDTH - TEXT_X - TILE_SIZE - COLUMN_GAP)
#define LINK_LIMIT 256
#define ADDRESS_TEXT (UI_TEXT + 16)

static const char *const off_note = "Use the web app on your phone when you are out, on mobile "
  "data or another Wi-Fi network. You need a free Tailscale account, and the Tailscale app on "
  "each phone.";

static lv_obj_t *column;
static lv_obj_t *note;
static lv_obj_t *bar;
static lv_obj_t *address;
static lv_obj_t *account;
static lv_obj_t *tile;
static lv_obj_t *sign_in_text;
static char shown_link[LINK_LIMIT];

static void build_away_column(lv_obj_t *page, int y);
static void build_sign_in(lv_obj_t *page, int top);
static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static void show_note(const char *text);
static void show_progress(int percent);
static void show_on(const struct ui_away *away);
static void show_code(const char *link);
static void set_hidden(lv_obj_t *object, int hidden);

void ui_away_create(lv_obj_t *away_page, int note_y, lv_obj_t *sign_in_page, int top) {
  build_away_column(away_page, note_y);
  build_sign_in(sign_in_page, top);
  const struct ui_away off = {0};
  ui_away_show(&off);
}

void ui_away_show(const struct ui_away *away) {
  set_hidden(bar, away->state != UI_AWAY_SETTING_UP);
  set_hidden(address, away->state != UI_AWAY_ON);
  set_hidden(account, away->state != UI_AWAY_ON || !away->account[0]);
  if (away->state == UI_AWAY_OFF) show_note(off_note);
  else if (away->state == UI_AWAY_SETTING_UP) show_progress(away->percent);
  else if (away->state == UI_AWAY_SETUP_FAILED) {
    show_note("Setup did not finish. Check the internet connection, then choose On again.");
  } else if (away->state == UI_AWAY_STARTING) show_note("Connecting to Tailscale\xe2\x80\xa6");
  else if (away->state == UI_AWAY_SIGN_IN) {
    show_note("Sign in to Tailscale to finish. Choose On to show the code again.");
  } else show_on(away);
  if (away->state == UI_AWAY_SIGN_IN) show_code(away->sign_in_link);
}

const char *ui_away_summary(const struct ui_away *away) {
  static const char *const summaries[] = {"Off", "Setting up", "Not set up", "Starting",
    "Sign in", "On"};
  return summaries[away->state];
}

static void build_away_column(lv_obj_t *page, int y) {
  column = lv_obj_create(page);
  lv_obj_remove_style_all(column);
  lv_obj_set_pos(column, TEXT_X, y);
  lv_obj_set_size(column, CONTENT_WIDTH - 2 * TEXT_X, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, LINE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  note = build_line(column, ui_fonts.body, COLOUR_TEXT_2, TEXT_WIDTH);
  bar = lv_bar_create(column);
  lv_obj_set_size(bar, BAR_WIDTH, BAR_HEIGHT);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  address = build_line(column, ui_fonts.section, COLOUR_TEXT_1, TEXT_WIDTH);
  account = build_line(column, ui_fonts.body, COLOUR_TEXT_2, TEXT_WIDTH);
}

static void build_sign_in(lv_obj_t *page, int top) {
  tile = ui_qr_create(page);
  lv_obj_set_y(tile, top);
  lv_obj_t *text = lv_obj_create(page);
  lv_obj_remove_style_all(text);
  lv_obj_set_size(text, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(text, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(text, LINE_GAP, 0);
  lv_obj_remove_flag(text, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *scan = build_line(text, ui_fonts.section, COLOUR_TEXT_1, COLUMN_WIDTH);
  ui_set_wrapped_text(scan, "Scan the code with your phone.");
  lv_obj_t *detail = build_line(text, ui_fonts.body, COLOUR_TEXT_2, COLUMN_WIDTH);
  ui_set_wrapped_text(detail, "Sign in with the Tailscale account you use on your phone, "
    "then choose Connect.");
  sign_in_text = text;
}

static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, width);
  return label;
}

static void show_note(const char *text) {
  lv_obj_set_style_text_color(note, lv_color_hex(COLOUR_TEXT_2), 0);
  ui_set_wrapped_text(note, text);
}

static void show_progress(int percent) {
  char text[UI_TEXT];
  snprintf(text, sizeof text, "Setting up Away from home. %d%%", percent);
  show_note(text);
  lv_bar_set_value(bar, percent, LV_ANIM_OFF);
}

static void show_on(const struct ui_away *away) {
  show_note("On a phone with the Tailscale app on, open this address:");
  char link[ADDRESS_TEXT];
  snprintf(link, sizeof link, "http://%s", away->name[0] ? away->name : "freetvbox");
  lv_label_set_text(address, link);
  char line[sizeof away->account + 32];
  snprintf(line, sizeof line, "Tailscale account: %s", away->account);
  lv_label_set_text(account, line);
}

static void show_code(const char *link) {
  if (!link[0] || !strcmp(shown_link, link)) return;
  snprintf(shown_link, sizeof shown_link, "%s", link);
  const struct ui_qr_size size = {TILE_SIZE, QUIET_MODULES};
  lv_obj_set_x(tile, TEXT_X - ui_qr_set(tile, link, &size));
  lv_obj_update_layout(sign_in_text);
  lv_obj_align_to(sign_in_text, tile, LV_ALIGN_OUT_RIGHT_MID, COLUMN_GAP, 0);
}

static void set_hidden(lv_obj_t *object, int hidden) {
  if (hidden) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
}

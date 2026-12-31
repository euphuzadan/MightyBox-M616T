#include <stdio.h>
#include "ui_internal.h"

#define SHEET_WIDTH ui_px(480)
#define SHEET_ROW_HEIGHT ui_px(52)
#define SHEET_ROW_WIDTH (SHEET_WIDTH - ui_px(40))
#define SHEET_GAP ui_px(6)
#define DOT_SIZE ui_px(12)

static lv_obj_t *tint;
static lv_obj_t *sheet;
static lv_obj_t *sheet_note;
static lv_obj_t *rows[UI_SLEEP_CHOICE_COUNT];
static int sheet_open;
static int focus;
static int chosen_minutes;
static int left_minutes;
static char summary[UI_TEXT];
static ui_sleep_fn sleep_handler;

static lv_obj_t *build_row(int index);
static void refresh(void);
static void describe_left(char *out, size_t size);
static int minutes_of(int index);
static int index_of(int minutes);

lv_obj_t *ui_sleep_create(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  sheet = ui_card(tint, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(sheet, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet, SHEET_GAP, 0);
  lv_obj_align(sheet, LV_ALIGN_BOTTOM_MID, 0, -SCREEN_PAD);
  lv_obj_t *title = ui_text(sheet, ui_fonts.section, COLOUR_TEXT_1, "Sleep timer");
  lv_obj_set_style_pad_left(title, ui_px(16), 0);
  sheet_note = ui_text(sheet, ui_fonts.meta, COLOUR_TEXT_3, "");
  lv_obj_set_style_pad_left(sheet_note, ui_px(16), 0);
  lv_obj_set_style_margin_bottom(sheet_note, ui_px(8), 0);
  for (int i = 0; i < UI_SLEEP_CHOICE_COUNT; i++) rows[i] = build_row(i);
  return tint;
}

void ui_set_sleep_handler(ui_sleep_fn handler) {
  sleep_handler = handler;
}

void ui_set_sleep_timer(int minutes, int minutes_left) {
  if (minutes == chosen_minutes && minutes_left == left_minutes) return;
  chosen_minutes = minutes;
  left_minutes = minutes_left;
  refresh();
  ui_settings_show_sleep_timer();
}

void ui_open_sleep_timer(void) {
  focus = index_of(chosen_minutes);
  sheet_open = 1;
  refresh();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(tint);
}

void ui_sleep_close(void) {
  sheet_open = 0;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_sleep_sheet_open(void) {
  return sheet_open;
}

int ui_sleep_handle_key(enum ui_key key) {
  if (!sheet_open) return 0;
  if (key == UI_KEY_UP) focus = ui_step_row(focus, UI_SLEEP_CHOICE_COUNT, -1);
  else if (key == UI_KEY_DOWN) focus = ui_step_row(focus, UI_SLEEP_CHOICE_COUNT, 1);
  else if (key == UI_KEY_OK) {
    ui_sleep_choose(minutes_of(focus));
    ui_sleep_close();
    return 1;
  }
  else if (key != UI_KEY_UP && key != UI_KEY_DOWN) ui_sleep_close();
  refresh();
  return 1;
}

void ui_sleep_choose(int minutes) {
  if (sleep_handler) sleep_handler(minutes);
  char message[UI_TEXT];
  if (minutes) snprintf(message, sizeof message, "Standby in %d minutes", minutes);
  else snprintf(message, sizeof message, "Sleep timer off");
  ui_show_message(message);
}

int ui_sleep_minutes(void) {
  return chosen_minutes;
}

const char *ui_sleep_summary(void) {
  if (!chosen_minutes) return "Off";
  describe_left(summary, sizeof summary);
  return summary;
}

const char *ui_sleep_choice_title(int index) {
  static char title[UI_TEXT];
  if (index == 0) return "Off";
  snprintf(title, sizeof title, "%d minutes", minutes_of(index));
  return title;
}

int ui_sleep_choice_minutes(int index) {
  return minutes_of(index);
}

static lv_obj_t *build_row(int index) {
  lv_obj_t *row = lv_obj_create(sheet);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, SHEET_ROW_WIDTH, SHEET_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(16), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *name = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, ui_sleep_choice_title(index));
  lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
  lv_obj_align(dot, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_PRIMARY), 0);
  ui_style_row(row, 0);
  return row;
}

static void refresh(void) {
  const int chosen = index_of(chosen_minutes);
  for (int i = 0; i < UI_SLEEP_CHOICE_COUNT; i++) {
    ui_style_row(rows[i], sheet_open && i == focus);
    lv_obj_t *dot = lv_obj_get_child(rows[i], 1);
    if (i == chosen) lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
  }
  char note[UI_TEXT];
  if (chosen_minutes) describe_left(note, sizeof note);
  else snprintf(note, sizeof note, "%s", ui_settings_tv_control()
    ? "The TV and MightyBox go to standby at the end" : "MightyBox goes to standby at the end");
  lv_label_set_text(sheet_note, note);
}

static void describe_left(char *out, size_t size) {
  const int left = left_minutes > 0 ? left_minutes : chosen_minutes;
  snprintf(out, size, "Standby in %d minute%s", left, left == 1 ? "" : "s");
}

static int minutes_of(int index) {
  return index * UI_SLEEP_STEP_MINUTES;
}

static int index_of(int minutes) {
  const int index = minutes / UI_SLEEP_STEP_MINUTES;
  return index >= 0 && index < UI_SLEEP_CHOICE_COUNT ? index : 0;
}

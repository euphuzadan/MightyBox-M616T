#include <stdio.h>
#include "ui_settings_rows.h"

static const char *const rate_names[UI_PICTURE_RATE_COUNT] = {"50 Hz", "60 Hz"};

static lv_obj_t *rate_rows[UI_PICTURE_RATE_COUNT];
static enum ui_picture_rate chosen = UI_PICTURE_RATE_50;
static char summary[16] = "50 Hz";
static void (*choose_rate)(enum ui_picture_rate rate);

void ui_picture_rate_create(lv_obj_t *page) {
  lv_obj_t *list = ui_settings_list(page, UI_PICTURE_RATE_COUNT);
  for (int i = 0; i < UI_PICTURE_RATE_COUNT; i++) {
    rate_rows[i] = ui_settings_choice_create(list, rate_names[i]);
  }
  lv_obj_t *note = ui_settings_note_create(page, UI_PICTURE_RATE_COUNT);
  lv_obj_set_width(note, CONTENT_WIDTH - ui_px(8));
  ui_set_wrapped_text(note, "Australian TV is 50 Hz. At 60 Hz, moving pictures jerk. "
    "Choose 60 Hz only if the TV shows no picture at 50 Hz.");
}

void ui_picture_rate_refresh(int focused_row) {
  for (int i = 0; i < UI_PICTURE_RATE_COUNT; i++) {
    ui_settings_row_mark_chosen(rate_rows[i], i == (int)chosen);
    ui_settings_row_focus(rate_rows[i], i == focused_row);
  }
}

void ui_picture_rate_choose(int row) {
  if (row == (int)chosen || row < 0 || row >= UI_PICTURE_RATE_COUNT) return;
  if (choose_rate) choose_rate((enum ui_picture_rate)row);
}

int ui_picture_rate_row(void) {
  return chosen < UI_PICTURE_RATE_COUNT ? (int)chosen : 0;
}

const char *ui_picture_rate_summary(void) {
  return summary;
}

const char *ui_picture_rate_name(enum ui_picture_rate rate) {
  return rate_names[rate == UI_PICTURE_RATE_60 ? UI_PICTURE_RATE_60 : UI_PICTURE_RATE_50];
}

void ui_set_picture_rate(int hertz) {
  snprintf(summary, sizeof summary, "%d Hz", hertz);
  chosen = hertz == 60 ? UI_PICTURE_RATE_60 : hertz == 50 ? UI_PICTURE_RATE_50
    : UI_PICTURE_RATE_COUNT;
  ui_settings_refresh_status();
}

void ui_set_picture_rate_handler(void (*choose)(enum ui_picture_rate rate)) {
  choose_rate = choose;
}

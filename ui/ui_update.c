#include <stdio.h>
#include "ui_internal.h"

#define PROMPT_WIDTH ui_px(620)
#define PROMPT_PAD ui_px(32)
#define PROMPT_TEXT_WIDTH (PROMPT_WIDTH - 2 * PROMPT_PAD)
#define BUTTON_GAP ui_px(16)
#define BUTTON_HEIGHT ui_px(56)
#define BUTTON_WIDTH ((PROMPT_TEXT_WIDTH - BUTTON_GAP) / 2)
#define PROMPT_BUTTONS 2
#define INSTALL_BUTTON 0
#define LATER_BUTTON 1

static const char *const install_buttons[PROMPT_BUTTONS] = {"Install now", "Tomorrow"};
static const char *const go_back_buttons[PROMPT_BUTTONS] = {"Restore", "Cancel"};

static lv_obj_t *prompt;
static lv_obj_t *prompt_title;
static lv_obj_t *prompt_detail;
static int going_back;
static lv_obj_t *buttons[PROMPT_BUTTONS];
static lv_obj_t *button_labels[PROMPT_BUTTONS];
static lv_obj_t *updating;
static lv_obj_t *updating_text;
static int selected;
static uint32_t shown_at;

static lv_obj_t *build_backdrop(lv_obj_t *screen, lv_opa_t opacity);
static lv_obj_t *prompt_text(lv_obj_t *card, const lv_font_t *font, uint32_t colour,
  const char *value);
static void build_buttons(lv_obj_t *card);
static void show_page(const char *text);
static void style_buttons(void);
static void show_prompt(const char *title, const char *detail, const char *const names[]);

void ui_update_create(lv_obj_t *screen) {
  prompt = build_backdrop(screen, MODAL_TINT_OPA);
  lv_obj_t *card = ui_card(prompt, PROMPT_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, PROMPT_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(12), 0);
  lv_obj_center(card);
  prompt_title = prompt_text(card, ui_fonts.title, COLOUR_TEXT_1, "");
  prompt_detail = prompt_text(card, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_set_style_pad_bottom(prompt_detail, ui_px(12), 0);
  build_buttons(card);
  updating = build_backdrop(screen, LV_OPA_COVER);
  updating_text = ui_text(updating, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_obj_set_width(updating_text, SCREEN_WIDTH - 2 * SCREEN_PAD);
  lv_obj_set_style_text_align(updating_text, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(updating_text, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_center(updating_text);
}

void ui_update_prompt_show(void) {
  if (!ui_update_prompt_showing() || going_back) shown_at = lv_tick_get();
  going_back = 0;
  show_prompt("Update ready", "Installing restarts MightyBox.", install_buttons);
}

void ui_update_confirm_go_back(const char *version) {
  char title[64];
  snprintf(title, sizeof title, "Restore version %s?", version);
  going_back = 1;
  show_prompt(title, ui_settings_updates()->preview
    ? "Restoring restarts MightyBox. Recovery is unverified for this preview. Check your backup first."
    : "Restoring restarts MightyBox. Recordings and settings stay.", go_back_buttons);
}

int ui_update_prompt_holds_keys(void) {
  return ui_update_prompt_showing() && !going_back && ui_key_guard_running(shown_at);
}

int ui_update_prompt_going_back(void) {
  return going_back;
}

static void show_prompt(const char *title, const char *detail, const char *const names[]) {
  ui_set_wrapped_text(prompt_title, title);
  ui_set_wrapped_text(prompt_detail, detail);
  for (int i = 0; i < PROMPT_BUTTONS; i++) lv_label_set_text(button_labels[i], names[i]);
  selected = INSTALL_BUTTON;
  style_buttons();
  lv_obj_remove_flag(prompt, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(prompt);
}

int ui_update_prompt_showing(void) {
  return !lv_obj_has_flag(prompt, LV_OBJ_FLAG_HIDDEN);
}

enum ui_update_answer ui_update_prompt_handle_key(enum ui_key key) {
  if (key == UI_KEY_LEFT) selected = INSTALL_BUTTON;
  if (key == UI_KEY_RIGHT) selected = LATER_BUTTON;
  style_buttons();
  if (key == UI_KEY_BACK) selected = LATER_BUTTON;
  if (key != UI_KEY_OK && key != UI_KEY_BACK) return UI_UPDATE_ANSWER_PENDING;
  lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);
  return selected == INSTALL_BUTTON ? UI_UPDATE_ANSWER_INSTALL : UI_UPDATE_ANSWER_LATER;
}

void ui_updating_show(void) {
  show_page("Updating MightyBox. Don't switch off or unplug the box.");
}

void ui_restarting_show(void) {
  show_page("Restarting MightyBox. This takes about a minute.");
}

void ui_updating_hide(void) {
  lv_obj_add_flag(updating, LV_OBJ_FLAG_HIDDEN);
}

static void show_page(const char *text) {
  ui_set_wrapped_text(updating_text, text);
  lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(updating, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(updating);
}

int ui_updating_showing(void) {
  return !lv_obj_has_flag(updating, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *build_backdrop(lv_obj_t *screen, lv_opa_t opacity) {
  lv_obj_t *backdrop = lv_obj_create(screen);
  lv_obj_remove_style_all(backdrop);
  lv_obj_set_size(backdrop, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(backdrop, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(backdrop, opacity, 0);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  return backdrop;
}

static lv_obj_t *prompt_text(lv_obj_t *card, const lv_font_t *font, uint32_t colour,
  const char *value) {
  lv_obj_t *label = ui_text(card, font, colour, "");
  lv_obj_set_width(label, PROMPT_TEXT_WIDTH);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  ui_set_wrapped_text(label, value);
  return label;
}

static void build_buttons(lv_obj_t *card) {
  lv_obj_t *row = lv_obj_create(card);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, PROMPT_TEXT_WIDTH, BUTTON_HEIGHT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, BUTTON_GAP, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < PROMPT_BUTTONS; i++) {
    lv_obj_t *button = lv_obj_create(row);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, BUTTON_WIDTH, BUTTON_HEIGHT);
    lv_obj_set_style_radius(button, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    button_labels[i] = ui_text(button, ui_fonts.section, COLOUR_TEXT_1, install_buttons[i]);
    lv_obj_center(button_labels[i]);
    buttons[i] = button;
  }
}

static void style_buttons(void) {
  for (int i = 0; i < PROMPT_BUTTONS; i++) {
    const int focused = i == selected;
    lv_obj_set_style_bg_color(buttons[i],
      lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_3), 0);
    lv_obj_set_style_text_color(button_labels[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
  }
}

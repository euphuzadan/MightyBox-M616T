#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "fonts.h"

#define PAIR_SHOW_MS (2 * 60 * 1000)
#define PAIR_TICK_MS 1000
#define PAIR_PIN_DIGITS 6
#define PAIR_GROUP_DIGITS 3
#define PAGE_TEXT_GAP ui_px(12)
#define PAGE_PIN_GAP ui_px(56)
#define PAGE_HINT_BOTTOM ui_px(40)
#define TILE_WIDTH ui_px(104)
#define TILE_HEIGHT ui_px(136)
#define TILE_GAP ui_px(14)
#define GROUP_GAP ui_px(44)
#define PIN_FONT_PX ui_px(92)
#define QR_TILE ui_px(248)
#define QR_GAP ui_px(72)
#define LINK_TEXT 96
#define WHO_TEXT 96

static pthread_mutex_t request_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned request_generation;
static char requested_pin[PAIR_PIN_DIGITS + 1];
static char requested_who[WHO_TEXT];
static char shown_who[WHO_TEXT];
static int requested_confirm;
static int confirming;
static int confirm_on_screen;
static int computer_code_on_screen;
static unsigned pin_prompt_generation;
static void (*confirm_handler)(int accepted);
static lv_obj_t *title_label;
static lv_obj_t *pin_row;
static unsigned applied_generation;
static char shown_pin[PAIR_PIN_DIGITS + 1];
static uint32_t expires_at;
static uint32_t shown_at;
static lv_font_t *pin_font;
static lv_obj_t *backdrop;
static lv_obj_t *digit_labels[PAIR_PIN_DIGITS];
static lv_obj_t *countdown_label;
static lv_obj_t *lead_label;
static lv_obj_t *qr_tile;
static lv_obj_t *hint_bar;
static lv_timer_t *tick_timer;

static void show_pin(const char *pin);
static void answer_confirm(int accepted);
static int pairing_pin_showing(void);
static int needs_settings_pin(void);
static void reveal_after_settings_pin(int passed);
static void reveal(void);
static void hide_pair(void);
static void build_page(void);
static lv_obj_t *build_column(lv_obj_t *parent, int width, int gap);
static void build_pin_tiles(lv_obj_t *parent);
static void build_qr_tile(lv_obj_t *parent);
static void fill_qr(void);
static void build_tile_group(lv_obj_t *parent, int first);
static void fill_pin(void);
static void fill_hints(void);
static void tick(lv_timer_t *timer);
static void show_countdown(void);

void ui_pair_request(const char *pin) {
  ui_pair_request_computer(pin, NULL);
}

void ui_pair_request_computer(const char *pin, const char *who) {
  pthread_mutex_lock(&request_lock);
  snprintf(requested_pin, sizeof requested_pin, "%s", pin ? pin : "");
  snprintf(requested_who, sizeof requested_who, "%s", who ? who : "");
  requested_confirm = 0;
  request_generation++;
  pthread_mutex_unlock(&request_lock);
}

void ui_pair_request_confirm(const char *who) {
  pthread_mutex_lock(&request_lock);
  snprintf(requested_pin, sizeof requested_pin, "%s", "000000");
  snprintf(requested_who, sizeof requested_who, "%s", who ? who : "");
  requested_confirm = 1;
  request_generation++;
  pthread_mutex_unlock(&request_lock);
}

void ui_pair_set_confirm_handler(void (*handler)(int accepted)) {
  confirm_handler = handler;
}

void ui_pair_apply(void) {
  char pin[PAIR_PIN_DIGITS + 1];
  pthread_mutex_lock(&request_lock);
  const unsigned generation = request_generation;
  memcpy(pin, requested_pin, sizeof pin);
  memcpy(shown_who, requested_who, sizeof shown_who);
  const int wants_confirm = requested_confirm;
  pthread_mutex_unlock(&request_lock);
  if (confirming && !wants_confirm) answer_confirm(0);
  confirming = wants_confirm && pin[0];
  if (generation == applied_generation) return;
  applied_generation = generation;
  if (pin[0]) show_pin(pin);
  else hide_pair();
}

int ui_pair_showing(void) {
  return backdrop && !lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_pair_holds_keys(void) {
  return ui_pair_showing() && ui_key_guard_running(shown_at);
}

int ui_pair_handle_key(enum ui_key key) {
  if (!ui_pair_showing()) return 0;
  if (confirm_on_screen && key == UI_KEY_OK) {
    answer_confirm(1);
    hide_pair();
    return 1;
  }
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) {
    answer_confirm(0);
    hide_pair();
  }
  return key != UI_KEY_EXIT;
}

static void answer_confirm(int accepted) {
  if (!confirming) return;
  confirming = 0;
  if (confirm_handler) confirm_handler(accepted);
}

static void show_pin(const char *pin) {
  if (ui_pin_showing() && !pairing_pin_showing()) {
    answer_confirm(0);
    return;
  }
  const int asks_for_pin = needs_settings_pin();
  ui_screensaver_stop();
  ui_game_interrupt();
  snprintf(shown_pin, sizeof shown_pin, "%s", pin);
  expires_at = lv_tick_get() + PAIR_SHOW_MS;
  confirm_on_screen = 0;
  computer_code_on_screen = 0;
  if (backdrop) lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  if (asks_for_pin) {
    ui_pin_open(shown_who[0] ? UI_PIN_PAIR_COMPUTER : UI_PIN_SHOW_PAIRING_CODE,
      reveal_after_settings_pin);
    pin_prompt_generation = applied_generation;
  } else {
    reveal();
  }
  if (!tick_timer) tick_timer = lv_timer_create(tick, PAIR_TICK_MS, NULL);
}

static int pairing_pin_showing(void) {
  return ui_pin_asking_for(UI_PIN_SHOW_PAIRING_CODE) || ui_pin_asking_for(UI_PIN_PAIR_COMPUTER);
}

static int needs_settings_pin(void) {
  if (!ui_settings_lock_on()) return 0;
  return !(confirming && computer_code_on_screen && ui_pair_showing());
}

static void reveal_after_settings_pin(int passed) {
  if (pin_prompt_generation != applied_generation) return;
  const int expired = (int32_t)(expires_at - lv_tick_get()) <= 0;
  if (passed && !expired) {
    reveal();
    return;
  }
  answer_confirm(0);
  hide_pair();
}

static void reveal(void) {
  if (!backdrop) build_page();
  confirm_on_screen = confirming;
  computer_code_on_screen = !confirming && shown_who[0];
  fill_pin();
  fill_qr();
  fill_hints();
  show_countdown();
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(backdrop);
  shown_at = lv_tick_get();
}

static void hide_pair(void) {
  const int showed = ui_pair_showing();
  confirm_on_screen = 0;
  computer_code_on_screen = 0;
  if (pairing_pin_showing()) ui_pin_cancel();
  if (tick_timer) lv_timer_delete(tick_timer);
  tick_timer = NULL;
  if (backdrop) lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  if (showed && ui_game_playing()) lv_refr_now(NULL);
}

static void build_page(void) {
  backdrop = ui_modal_tint(lv_layer_top());
  lv_obj_set_style_bg_opa(backdrop, LV_OPA_COVER, 0);
  lv_obj_t *column = build_column(backdrop, SCREEN_WIDTH, PAGE_TEXT_GAP);
  lv_obj_center(column);
  title_label = ui_text(column, ui_fonts.display, COLOUR_TEXT_1, "");
  lead_label = ui_web_text_create(column, ui_fonts.body, COLOUR_TEXT_2,
    SCREEN_WIDTH - 2 * SCREEN_PAD);
  lv_obj_set_style_text_align(lead_label, LV_TEXT_ALIGN_CENTER, 0);
  build_pin_tiles(column);
  countdown_label = ui_text(column, ui_fonts.body, COLOUR_TEXT_3, "");
  lv_obj_set_style_margin_top(countdown_label, PAGE_PIN_GAP - PAGE_TEXT_GAP, 0);
  hint_bar = ui_hint_bar(backdrop, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(hint_bar, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -PAGE_HINT_BOTTOM);
}

static lv_obj_t *build_column(lv_obj_t *parent, int width, int gap) {
  lv_obj_t *column = lv_obj_create(parent);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, width, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(column, gap, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  return column;
}

static void build_pin_tiles(lv_obj_t *parent) {
  if (!pin_font) {
    pin_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, PIN_FONT_PX);
  }
  lv_obj_t *row = lv_obj_create(parent);
  pin_row = row;
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, TILE_HEIGHT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, GROUP_GAP, 0);
  lv_obj_set_style_margin_top(row, PAGE_PIN_GAP - PAGE_TEXT_GAP, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  build_qr_tile(row);
  build_tile_group(row, 0);
  build_tile_group(row, PAIR_GROUP_DIGITS);
}

static void build_qr_tile(lv_obj_t *parent) {
  qr_tile = ui_qr_create(parent);
  lv_obj_set_style_margin_right(qr_tile, QR_GAP - GROUP_GAP, 0);
}

static void fill_qr(void) {
  const int computer = shown_who[0] != 0;
  if (confirm_on_screen) lv_obj_add_flag(pin_row, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(pin_row, LV_OBJ_FLAG_HIDDEN);
  if (confirm_on_screen) lv_obj_add_flag(countdown_label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(countdown_label, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(title_label, confirm_on_screen
    ? "Add this computer?"
    : computer ? "Pair a computer" : "Pair a device");
  if (computer) {
    lv_obj_add_flag(qr_tile, LV_OBJ_FLAG_HIDDEN);
    char lead[WHO_TEXT + 128];
    if (confirm_on_screen) {
      snprintf(lead, sizeof lead, "The computer at `%s` gets full control of the box.", shown_who);
    } else {
      snprintf(lead, sizeof lead, "Type this code in the Freetvbox installer on the computer at "
        "`%s`.\nThat computer gets full control of the box.", shown_who);
    }
    ui_web_text_set(lead_label, lead);
    return;
  }
  const char *address = ui_web_app_address();
  const int with_code = address[0] != 0;
  if (with_code) lv_obj_remove_flag(qr_tile, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(qr_tile, LV_OBJ_FLAG_HIDDEN);
  ui_web_text_set(lead_label, with_code
    ? "Scan the code with a phone camera, or type the six digits in the Freetvbox web app"
    : "Type this code in the Freetvbox web app on your phone or computer");
  if (!with_code) return;
  char link[LINK_TEXT];
  snprintf(link, sizeof link, "http://%s/#pair=%s", address, shown_pin);
  ui_qr_set(qr_tile, link, &(struct ui_qr_size){.largest_box = QR_TILE});
}

static void build_tile_group(lv_obj_t *parent, int first) {
  lv_obj_t *group = lv_obj_create(parent);
  lv_obj_remove_style_all(group);
  lv_obj_set_size(group, LV_SIZE_CONTENT, TILE_HEIGHT);
  lv_obj_set_flex_flow(group, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(group, TILE_GAP, 0);
  lv_obj_remove_flag(group, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = first; i < first + PAIR_GROUP_DIGITS; i++) {
    lv_obj_t *tile = ui_card(group, TILE_WIDTH, TILE_HEIGHT);
    lv_obj_set_style_pad_all(tile, 0, 0);
    digit_labels[i] = ui_text(tile, pin_font, COLOUR_PRIMARY, "");
    lv_obj_center(digit_labels[i]);
  }
}

static void fill_pin(void) {
  for (int i = 0; i < PAIR_PIN_DIGITS; i++) {
    const char digit[2] = {shown_pin[i], 0};
    lv_label_set_text(digit_labels[i], digit);
  }
}

static void fill_hints(void) {
  lv_obj_clean(hint_bar);
  if (confirm_on_screen) {
    ui_key_hint(hint_bar, "OK", "Add");
    ui_key_hint(hint_bar, "Back", "Cancel");
    return;
  }
  ui_key_hint(hint_bar, "Back", "Close");
  ui_key_hint(hint_bar, "Exit", "Watch TV");
}

static void tick(lv_timer_t *timer) {
  (void)timer;
  if ((int32_t)(expires_at - lv_tick_get()) <= 0) {
    answer_confirm(0);
    hide_pair();
    return;
  }
  if (ui_pair_showing()) show_countdown();
}

static void show_countdown(void) {
  const int32_t left_ms = (int32_t)(expires_at - lv_tick_get());
  const int seconds = left_ms > 0 ? (left_ms + PAIR_TICK_MS - 1) / PAIR_TICK_MS : 0;
  char text[48];
  snprintf(text, sizeof text, "Code expires in %d:%02d", seconds / 60, seconds % 60);
  lv_label_set_text(countdown_label, text);
}

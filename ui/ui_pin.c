#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "ui_kids.h"

#define PIN_DIGITS 4
#define KEY_COUNT 10
#define PIN_TICK_MS 1000
#define COLUMN_GAP ui_px(14)
#define BOX_WIDTH ui_px(84)
#define BOX_HEIGHT ui_px(100)
#define BOX_GAP ui_px(18)
#define BOX_DOT ui_px(22)
#define BOX_RING ui_px(3)
#define BOXES_MARGIN ui_px(30)
#define KEY_SIZE ui_px(64)
#define KEY_GAP ui_px(10)
#define KEYS_MARGIN ui_px(22)
#define LEAD_WIDTH ui_px(960)
#define NOTE_WIDTH ui_px(820)
#define HINT_BOTTOM ui_px(40)
#define KIDS_IDLE_MS 15000

#define INSTALLER_NAME_BYTES 48

enum pin_stage { STAGE_ENTER, STAGE_CHOOSE, STAGE_CONFIRM };

static const char key_digits[KEY_COUNT] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '0'};
static const char choose_note[] =
  "The same PIN unlocks Settings and programmes blocked by parental controls.";

static struct ui_settings_lock_handlers handlers;
static int lock_on;
static enum ui_pin_purpose purpose;
static enum pin_stage stage;
static ui_pin_done_fn done_fn;
static char typed[PIN_DIGITS + 1];
static char chosen[PIN_DIGITS + 1];
static int key_focus;
static char message[UI_LONG_TEXT];
static char installer_computer[INSTALLER_NAME_BYTES];
static char watch_lead[UI_LONG_TEXT * 2];
static int waiting_seconds;
static uint32_t used_at;
static lv_obj_t *backdrop;
static lv_obj_t *title_label;
static lv_obj_t *lead_label;
static lv_obj_t *boxes[PIN_DIGITS];
static lv_obj_t *box_dots[PIN_DIGITS];
static lv_obj_t *keys[KEY_COUNT];
static lv_obj_t *note_label;
static lv_obj_t *hint_bar;
static lv_timer_t *tick_timer;
static lv_timer_t *check_timer;
static enum ui_pin_answer checked_answer;
static int checked_wait;
static lv_obj_t *spinner;

static void build(void);
static lv_obj_t *build_column(lv_obj_t *parent);
static lv_obj_t *build_row(lv_obj_t *parent, int gap);
static void build_boxes(lv_obj_t *parent);
static void build_keys(lv_obj_t *parent);
static void start(enum pin_stage next);
static void type_digit(char digit);
static void delete_digit(void);
static void submit(void);
static void submit_entry(void);
static void end_check(lv_timer_t *timer);
static void stop_check(void);
static void submit_choice(void);
static void submit_confirmation(void);
static void finish(int passed);
static void show_wrong(int wait_seconds);
static void show_wait(int wait_seconds);
static void tick(lv_timer_t *timer);
static int digit_of(enum ui_key key);
static void render(void);
static void render_text(void);
static void render_boxes(void);
static void render_keys(void);
static void render_hints(void);
static const char *title_text(void);
static const char *lead_text(void);

void ui_set_settings_lock_handlers(const struct ui_settings_lock_handlers *lock_handlers) {
  handlers = *lock_handlers;
}

void ui_set_settings_lock(int on) {
  const int turned_off = lock_on && !on;
  lock_on = on != 0;
  ui_settings_refresh_lock();
  ui_parental_changed();
  ui_kids_rules_changed();
  if (!ui_pin_showing() || stage != STAGE_ENTER) return;
  if (turned_off) {
    const int deletes = purpose == UI_PIN_DELETE_FOR_GOOD || purpose == UI_PIN_DELETE_RECORDINGS;
    finish(!deletes);
    return;
  }
  stop_check();
  typed[0] = 0;
  message[0] = 0;
  waiting_seconds = handlers.wait_seconds ? handlers.wait_seconds() : 0;
  if (waiting_seconds) show_wait(waiting_seconds);
  render();
}

int ui_settings_lock_on(void) {
  return lock_on;
}

int ui_settings_lock_turn_off(void) {
  const int failed = handlers.clear ? handlers.clear() : 0;
  if (!failed) lock_on = 0;
  return failed;
}

void ui_pin_open(enum ui_pin_purpose wanted, ui_pin_done_fn done) {
  if (ui_pin_showing()) ui_pin_cancel();
  if (!backdrop) build();
  ui_screensaver_stop();
  ui_game_interrupt();
  purpose = wanted;
  done_fn = done;
  key_focus = 0;
  used_at = lv_tick_get();
  start(wanted == UI_PIN_CHOOSE ? STAGE_CHOOSE : STAGE_ENTER);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(backdrop);
  if (!tick_timer) tick_timer = lv_timer_create(tick, PIN_TICK_MS, NULL);
}

void ui_pin_set_watch_lead(const char *lead) {
  snprintf(watch_lead, sizeof watch_lead, "%s", lead);
}

int ui_pin_showing(void) {
  return backdrop && !lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_pin_asking_for(enum ui_pin_purpose wanted) {
  return ui_pin_showing() && purpose == wanted;
}

void ui_pin_cancel(void) {
  if (ui_pin_showing()) finish(0);
}

void ui_pin_drop(enum ui_pin_purpose wanted) {
  if (!ui_pin_asking_for(wanted)) return;
  done_fn = NULL;
  finish(0);
}

int ui_pin_checking(void) {
  return check_timer != NULL;
}

int ui_pin_focused_key(void) {
  return key_focus;
}

int ui_pin_handle_key(enum ui_key key) {
  if (!ui_pin_showing()) return 0;
  used_at = lv_tick_get();
  const int keeps_game = purpose == UI_PIN_WATCH && ui_game_playing();
  if (check_timer) {
    const int leaves = key == UI_KEY_EXIT || key == UI_KEY_MENU;
    if (leaves || key == UI_KEY_BACK) finish(0);
    return !leaves || keeps_game;
  }
  const int digit = digit_of(key);
  if (digit >= 0) type_digit((char)('0' + digit));
  else if (key == UI_KEY_LEFT) key_focus = ui_wrap_row(key_focus, KEY_COUNT, -1);
  else if (key == UI_KEY_RIGHT) key_focus = ui_wrap_row(key_focus, KEY_COUNT, 1);
  else if (key == UI_KEY_OK) type_digit(key_digits[key_focus]);
  else if (key == UI_KEY_BACK) delete_digit();
  else if (key == UI_KEY_RED || key == UI_KEY_CLEAR) typed[0] = 0;
  else if (key == UI_KEY_EXIT || key == UI_KEY_MENU) {
    finish(0);
    return keeps_game;
  }
  if (ui_pin_showing()) render();
  return 1;
}

static void start(enum pin_stage next) {
  stage = next;
  typed[0] = 0;
  message[0] = 0;
  waiting_seconds = 0;
  if (next == STAGE_CHOOSE) chosen[0] = 0;
  const int wait = next == STAGE_ENTER && handlers.wait_seconds ? handlers.wait_seconds() : 0;
  if (wait) show_wait(wait);
  render();
}

static void type_digit(char digit) {
  if (waiting_seconds) return;
  const size_t length = strlen(typed);
  if (length >= PIN_DIGITS) return;
  typed[length] = digit;
  typed[length + 1] = 0;
  if (length + 1 == PIN_DIGITS) submit();
}

static void delete_digit(void) {
  const size_t length = strlen(typed);
  if (!length) {
    finish(0);
    return;
  }
  typed[length - 1] = 0;
}

static void submit(void) {
  if (stage == STAGE_ENTER) submit_entry();
  else if (stage == STAGE_CHOOSE) submit_choice();
  else submit_confirmation();
}

static void submit_entry(void) {
  checked_wait = 0;
  checked_answer = handlers.check ? handlers.check(typed, &checked_wait) : UI_PIN_RIGHT;
  memset(typed, '*', PIN_DIGITS);
  message[0] = 0;
  check_timer = lv_timer_create(end_check, UI_PIN_CHECK_MS, NULL);
}

static void end_check(lv_timer_t *timer) {
  (void)timer;
  stop_check();
  memset(typed, 0, sizeof typed);
  if (checked_answer == UI_PIN_RIGHT) {
    finish(1);
    return;
  }
  const int wait = checked_wait && handlers.wait_seconds ? handlers.wait_seconds() : checked_wait;
  if (checked_answer == UI_PIN_WAIT) show_wait(wait);
  else show_wrong(wait);
  render();
}

static void stop_check(void) {
  if (check_timer) lv_timer_delete(check_timer);
  check_timer = NULL;
}

static void submit_choice(void) {
  memcpy(chosen, typed, sizeof chosen);
  start(STAGE_CONFIRM);
}

static void submit_confirmation(void) {
  const int matched = !strcmp(chosen, typed);
  const int saved = matched && handlers.set && handlers.set(chosen) == 0;
  memset(chosen, 0, sizeof chosen);
  memset(typed, 0, sizeof typed);
  if (saved) {
    lock_on = 1;
    finish(1);
    return;
  }
  start(STAGE_CHOOSE);
  snprintf(message, sizeof message, "%s", matched
    ? "The PIN could not be saved. Try again."
    : "The PINs did not match. Choose a PIN again.");
  ui_play_menu_sound("error");
  render();
}

static void finish(int passed) {
  stop_check();
  ui_spinner_show(spinner, 0);
  memset(typed, 0, sizeof typed);
  memset(chosen, 0, sizeof chosen);
  if (tick_timer) lv_timer_delete(tick_timer);
  tick_timer = NULL;
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  const ui_pin_done_fn done = done_fn;
  done_fn = NULL;
  if (done) done(passed);
}

static void show_wrong(int wait_seconds) {
  ui_play_menu_sound("error");
  if (wait_seconds) show_wait(wait_seconds);
  else snprintf(message, sizeof message, "Wrong PIN. Try again.");
}

static void show_wait(int wait_seconds) {
  waiting_seconds = wait_seconds;
  snprintf(message, sizeof message, "Too many wrong PINs. Try again in %d:%02d",
    wait_seconds / 60, wait_seconds % 60);
}

static void tick(lv_timer_t *timer) {
  (void)timer;
  if (purpose == UI_PIN_LEAVE_KIDS && lv_tick_elaps(used_at) >= KIDS_IDLE_MS) {
    finish(0);
    return;
  }
  if (!waiting_seconds) return;
  const int wait = handlers.wait_seconds ? handlers.wait_seconds() : 0;
  if (wait) show_wait(wait);
  else {
    waiting_seconds = 0;
    message[0] = 0;
  }
  render();
}

static int digit_of(enum ui_key key) {
  return key >= UI_KEY_DIGIT_0 && key <= UI_KEY_DIGIT_9 ? (int)(key - UI_KEY_DIGIT_0) : -1;
}

static void build(void) {
  backdrop = ui_modal_tint(lv_layer_top());
  lv_obj_set_style_bg_opa(backdrop, LV_OPA_COVER, 0);
  lv_obj_t *column = build_column(backdrop);
  lv_obj_center(column);
  title_label = ui_text(column, ui_fonts.display, COLOUR_TEXT_1, "");
  lead_label = ui_text(column, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_label_set_long_mode(lead_label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(lead_label, LEAD_WIDTH);
  lv_obj_set_style_text_align(lead_label, LV_TEXT_ALIGN_CENTER, 0);
  build_boxes(column);
  build_keys(column);
  note_label = ui_web_text_create(column, ui_fonts.body, COLOUR_TEXT_3, NOTE_WIDTH);
  lv_obj_set_style_text_align(note_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_margin_top(note_label, KEYS_MARGIN - COLUMN_GAP, 0);
  spinner = ui_spinner(backdrop);
  hint_bar = ui_hint_bar(backdrop, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_align(hint_bar, LV_ALIGN_BOTTOM_LEFT, SCREEN_PAD, -HINT_BOTTOM);
}

static lv_obj_t *build_column(lv_obj_t *parent) {
  lv_obj_t *column = lv_obj_create(parent);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, SCREEN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(column, COLUMN_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  return column;
}

static lv_obj_t *build_row(lv_obj_t *parent, int gap) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, gap, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  return row;
}

static void build_boxes(lv_obj_t *parent) {
  lv_obj_t *row = build_row(parent, BOX_GAP);
  lv_obj_set_style_margin_top(row, BOXES_MARGIN - COLUMN_GAP, 0);
  for (int i = 0; i < PIN_DIGITS; i++) {
    boxes[i] = ui_card(row, BOX_WIDTH, BOX_HEIGHT);
    lv_obj_set_style_pad_all(boxes[i], 0, 0);
    box_dots[i] = lv_obj_create(boxes[i]);
    lv_obj_remove_style_all(box_dots[i]);
    lv_obj_set_size(box_dots[i], BOX_DOT, BOX_DOT);
    lv_obj_set_style_radius(box_dots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(box_dots[i], LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(box_dots[i], lv_color_hex(COLOUR_TEXT_1), 0);
    lv_obj_center(box_dots[i]);
  }
}

static void build_keys(lv_obj_t *parent) {
  lv_obj_t *row = build_row(parent, KEY_GAP);
  lv_obj_set_style_margin_top(row, KEYS_MARGIN - COLUMN_GAP, 0);
  for (int i = 0; i < KEY_COUNT; i++) {
    keys[i] = lv_obj_create(row);
    lv_obj_remove_style_all(keys[i]);
    lv_obj_set_size(keys[i], KEY_SIZE, KEY_SIZE);
    lv_obj_set_style_radius(keys[i], ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(keys[i], LV_OPA_COVER, 0);
    lv_obj_remove_flag(keys[i], LV_OBJ_FLAG_SCROLLABLE);
    const char digit[2] = {key_digits[i], 0};
    lv_obj_center(ui_text(keys[i], ui_fonts.title, COLOUR_TEXT_1, digit));
  }
}

static void render(void) {
  render_text();
  render_boxes();
  render_keys();
  render_hints();
}

static void render_text(void) {
  lv_label_set_text(title_label, title_text());
  ui_set_wrapped_text(lead_label, lead_text());
  const int warning = message[0] != 0;
  char forgot_note[UI_FORGOT_PIN_BYTES];
  ui_forgot_pin_words(forgot_note, sizeof forgot_note);
  const char *note = warning ? message : stage == STAGE_ENTER ? forgot_note : choose_note;
  ui_web_text_set(note_label, note);
  lv_obj_set_style_opa(note_label, check_timer ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  if (check_timer) lv_obj_align_to(spinner, note_label, LV_ALIGN_CENTER, 0, 0);
  ui_spinner_show(spinner, check_timer != NULL);
  lv_obj_set_style_text_color(note_label, lv_color_hex(warning ? COLOUR_WARNING : COLOUR_TEXT_3),
    0);
}

void ui_set_installer_computer(const char *name) {
  snprintf(installer_computer, sizeof installer_computer, "%s", name);
}

void ui_forgot_pin_words(char *words, size_t size) {
  if (!installer_computer[0]) {
    snprintf(words, size, "This `MightyBox` preview has no PIN reset tool. Keep your PIN safe.");
    return;
  }
  snprintf(words, size, "This `MightyBox` preview has no PIN reset tool. Keep the saved login "
    "on `%s`.", installer_computer);
}

static void render_boxes(void) {
  const int length = (int)strlen(typed);
  for (int i = 0; i < PIN_DIGITS; i++) {
    const int next = i == length && !waiting_seconds && !check_timer;
    lv_obj_set_style_border_width(boxes[i], next ? BOX_RING : ui_px(1), 0);
    lv_obj_set_style_border_color(boxes[i],
      lv_color_hex(next ? COLOUR_PRIMARY : COLOUR_HAIRLINE), 0);
    if (i < length) lv_obj_remove_flag(box_dots[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(box_dots[i], LV_OBJ_FLAG_HIDDEN);
  }
}

static void render_keys(void) {
  for (int i = 0; i < KEY_COUNT; i++) {
    const int lit = i == key_focus && !waiting_seconds && !check_timer;
    lv_obj_set_style_bg_color(keys[i], lv_color_hex(lit ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
    lv_obj_set_style_opa(keys[i], waiting_seconds || check_timer ? LV_OPA_40 : LV_OPA_COVER, 0);
    lv_obj_t *digit = lv_obj_get_child(keys[i], 0);
    lv_obj_set_style_text_color(digit, lv_color_hex(lit ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
  }
}

static void render_hints(void) {
  lv_obj_clean(hint_bar);
  const int any = typed[0] && !check_timer;
  if (!waiting_seconds && !check_timer) ui_key_hint(hint_bar, "OK", "Type the digit");
  ui_key_hint(hint_bar, "Back", any ? "Delete" : "Cancel");
  if (any) ui_colour_hint(hint_bar, COLOUR_RECORD, "Clear");
  if (purpose != UI_PIN_WATCH && purpose != UI_PIN_LEAVE_KIDS) ui_key_hint(hint_bar, "Exit", "Watch TV");
}

static const char *title_text(void) {
  if (stage == STAGE_CHOOSE) return "Choose a PIN";
  if (stage == STAGE_CONFIRM) return "Enter the PIN again";
  if (purpose == UI_PIN_SHOW_PAIRING_CODE) return "Pair a device";
  if (purpose == UI_PIN_PAIR_COMPUTER) return "Pair a computer";
  if (purpose == UI_PIN_WATCH) return "Enter PIN to watch";
  return "Enter the Settings PIN";
}

static const char *lead_text(void) {
  if (stage == STAGE_CHOOSE) return "Settings and parental controls use these 4 digits";
  if (stage == STAGE_CONFIRM) return "Type the same 4 digits to check them";
  if (purpose == UI_PIN_SHOW_PAIRING_CODE) {
    return "Settings are locked. Enter the Settings PIN to show the pairing code";
  }
  if (purpose == UI_PIN_PAIR_COMPUTER) {
    return "Settings are locked. Enter the Settings PIN to pair a computer";
  }
  if (purpose == UI_PIN_WATCH) return watch_lead;
  if (purpose == UI_PIN_LEAVE_KIDS) {
    return "For more time or the full menu. Type the PIN with the number buttons, "
      "or choose each digit";
  }
  if (purpose == UI_PIN_DELETE_RECORDINGS) {
    return "To delete all recordings, type the PIN with the number buttons, or choose each digit";
  }
  if (purpose == UI_PIN_DELETE_FOR_GOOD) {
    return "To delete for good, type the PIN with the number buttons, or choose each digit";
  }
  if (purpose == UI_PIN_RESET_SETTINGS) {
    return "To reset settings, type the PIN with the number buttons, or choose each digit";
  }
  return "Settings are locked. Type the PIN with the number buttons, or choose each digit";
}

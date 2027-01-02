#include "ui_internal.h"
#include "ui_reset.h"

#define ROW_COUNT 2
#define CANCEL_ROW 0
#define TITLE_ROW_HEIGHT LIST_ROW_HEIGHT
#define TEXT_X ui_px(4)
#define TEXT_Y LIST_ROW_STEP
#define TEXT_WIDTH ui_px(720)
#define TEXT_TO_ROWS ui_px(8)
#define ROW_TALL LIST_ROW_HEIGHT
#define ROW_WIDE (CONTENT_WIDTH - ui_px(8))
#define ROW_PAD ui_px(24)
#define OPTICAL_LIFT ui_px(-1)
#define RESETTING_X ui_px(190)
#define RESETTING_WIDTH ui_px(900)
#define RESETTING_GAP ui_px(20)
#define ANSWER_CHECK_MS 200

enum stage { STAGE_FIRST, STAGE_SECOND };

struct question {
  const char *title;
  const char *detail;
  const char *rows[ROW_COUNT];
};

static const struct question questions[] = {
  [STAGE_FIRST] = {"Reset settings?",
    "Clears settings, favourites, voice result selections, reminders, the PIN, game saves and "
    "scores, the Away from home sign-in, MCP keys and paired devices. Keeps recordings, "
    "channels, Wi-Fi, your games, the learnt remote keys, Remote buttons and the paired "
    "Bluetooth remote.",
    {"Cancel", "Reset settings"}},
  [STAGE_SECOND] = {"Reset settings now?",
    "This can't be undone. MightyBox restarts after the reset.",
    {"Cancel", "Reset and restart"}},
};
static const struct question blocked = {
  "A recording is in progress", "Reset settings when the recording ends.", {"Back", NULL},
};

static struct ui_reset_handlers handlers;
static enum stage stage;
static int row;
static int lit;
static int asking_pin;
static int pin_passed;
static int running;
static lv_timer_t *answer_timer;
static int recording_seen;
static lv_obj_t *title_label;
static lv_obj_t *detail_label;
static lv_obj_t *rows[ROW_COUNT];
static lv_obj_t *resetting_page;

static int recording(void);
static const struct question *question_now(void);
static int choose(void);
static void pin_answered(int passed);
static void ask_again(void);
static void begin(void);
static void check_answer(lv_timer_t *timer);
static void explain(enum ui_reset_answer answer);
static void render(void);
static void show_resetting(void);
static void build_resetting(void);
static lv_obj_t *build_row(lv_obj_t *page);
static lv_obj_t *build_wrapped(lv_obj_t *parent, const lv_font_t *font, uint32_t colour,
  int width);
static void style_row(lv_obj_t *target, int lit, uint32_t resting);

void ui_set_reset_handlers(const struct ui_reset_handlers *chosen) {
  handlers = *chosen;
}

void ui_reset_create(lv_obj_t *page) {
  title_label = ui_text(page, ui_fonts.title, COLOUR_TEXT_1, "");
  const int spare = TITLE_ROW_HEIGHT - lv_font_get_line_height(ui_fonts.title);
  lv_obj_set_pos(title_label, TEXT_X, spare / 2 + OPTICAL_LIFT);
  detail_label = build_wrapped(page, ui_fonts.body, COLOUR_TEXT_2, TEXT_WIDTH);
  lv_obj_set_pos(detail_label, TEXT_X, TEXT_Y);
  for (int i = 0; i < ROW_COUNT; i++) rows[i] = build_row(page);
  ui_reset_open();
}

void ui_reset_open(void) {
  lit = 1;
  ui_reset_forget();
}

void ui_reset_forget(void) {
  stage = STAGE_FIRST;
  row = CANCEL_ROW;
  asking_pin = 0;
  pin_passed = 0;
  if (!title_label) return;
  recording_seen = recording();
  render();
}

void ui_reset_refresh(int focused) {
  if (!title_label) return;
  lit = focused != 0;
  if (!focused || recording_seen != recording()) ui_reset_forget();
  else render();
}

static void render(void) {
  const struct question *question = question_now();
  lv_label_set_text(title_label, question->title);
  ui_set_wrapped_text(detail_label, question->detail);
  lv_obj_update_layout(detail_label);
  const int text_bottom = TEXT_Y + lv_obj_get_height(detail_label) + TEXT_TO_ROWS;
  const int first_place = (text_bottom + LIST_ROW_STEP - 1) / LIST_ROW_STEP;
  for (int i = 0; i < ROW_COUNT; i++) {
    lv_obj_set_y(rows[i], (first_place + i) * LIST_ROW_STEP);
    lv_label_set_text(lv_obj_get_child(rows[i], 0), question->rows[i] ? question->rows[i] : "");
    lv_obj_set_flag(rows[i], LV_OBJ_FLAG_HIDDEN, !question->rows[i]);
    style_row(rows[i], lit && i == row, i ? COLOUR_RECORD : COLOUR_TEXT_1);
  }
}

int ui_reset_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) {
    ui_reset_forget();
    return 0;
  }
  const int count = question_now()->rows[1] ? ROW_COUNT : 1;
  if (key == UI_KEY_UP) row = ui_step_row(row, count, -1);
  if (key == UI_KEY_DOWN) row = ui_step_row(row, count, 1);
  if (key == UI_KEY_OK && !choose()) {
    ui_reset_forget();
    return 0;
  }
  ui_reset_refresh(1);
  return 1;
}

int ui_reset_running(void) {
  return running;
}

static int recording(void) {
  return ui_status_latest()->recordings_in_progress > 0;
}

static const struct question *question_now(void) {
  return recording_seen ? &blocked : &questions[stage];
}

static int choose(void) {
  if (recording_seen || row == CANCEL_ROW) return 0;
  if (stage == STAGE_SECOND) begin();
  else if (ui_settings_lock_on()) {
    asking_pin = 1;
    ui_pin_open(UI_PIN_RESET_SETTINGS, pin_answered);
  } else ask_again();
  return 1;
}

static void pin_answered(int passed) {
  const int wanted = asking_pin;
  asking_pin = 0;
  if (!passed || !wanted) return;
  pin_passed = 1;
  ui_settings_mark_unlocked();
  ask_again();
}

static void ask_again(void) {
  stage = STAGE_SECOND;
  row = CANCEL_ROW;
  ui_reset_refresh(1);
}

static void begin(void) {
  if (ui_settings_lock_on() && !pin_passed) {
    ui_reset_forget();
    return;
  }
  const enum ui_reset_answer answer = handlers.start ? handlers.start() : UI_RESET_FAILED;
  ui_reset_forget();
  if (answer == UI_RESET_STARTED) show_resetting();
  else explain(answer);
}

static void check_answer(lv_timer_t *timer) {
  const enum ui_reset_answer answer = handlers.answer ? handlers.answer() : UI_RESET_STARTED;
  if (answer == UI_RESET_STARTED) return;
  lv_timer_delete(timer);
  answer_timer = NULL;
  running = 0;
  lv_obj_add_flag(resetting_page, LV_OBJ_FLAG_HIDDEN);
  explain(answer);
}

static void explain(enum ui_reset_answer answer) {
  static const char *const messages[] = {
    [UI_RESET_RECORDING] = "Settings can't be reset during a recording",
    [UI_RESET_SCANNING] = "Settings can't be reset during a channel scan",
    [UI_RESET_UPDATING] = "Settings can't be reset until the update finishes",
    [UI_RESET_FAILED] = "Settings not reset. Check the recordings disk",
  };
  ui_show_message(messages[answer]);
}

static void show_resetting(void) {
  running = 1;
  ui_screensaver_stop();
  if (!resetting_page) build_resetting();
  lv_obj_remove_flag(resetting_page, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(resetting_page);
  if (!answer_timer) answer_timer = lv_timer_create(check_answer, ANSWER_CHECK_MS, NULL);
}

static void build_resetting(void) {
  resetting_page = ui_modal_tint(lv_layer_top());
  lv_obj_set_style_bg_opa(resetting_page, LV_OPA_COVER, 0);
  lv_obj_t *column = lv_obj_create(resetting_page);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, RESETTING_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, RESETTING_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  ui_set_wrapped_text(build_wrapped(column, ui_fonts.display, COLOUR_TEXT_1, RESETTING_WIDTH),
    "Resetting settings");
  ui_set_wrapped_text(build_wrapped(column, ui_fonts.body, COLOUR_TEXT_2, RESETTING_WIDTH),
    "MightyBox restarts in a moment. Don't unplug the box.");
  lv_obj_align(column, LV_ALIGN_LEFT_MID, RESETTING_X, 0);
}

static lv_obj_t *build_row(lv_obj_t *page) {
  lv_obj_t *built = lv_obj_create(page);
  lv_obj_remove_style_all(built);
  lv_obj_set_size(built, ROW_WIDE, ROW_TALL);
  lv_obj_set_x(built, ROW_INSET);
  lv_obj_set_style_radius(built, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(built, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(built, ROW_PAD, 0);
  lv_obj_remove_flag(built, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(ui_text(built, ui_fonts.section, COLOUR_TEXT_1, ""), LV_ALIGN_LEFT_MID, 0,
    OPTICAL_LIFT);
  return built;
}

static lv_obj_t *build_wrapped(lv_obj_t *parent, const lv_font_t *font, uint32_t colour,
  int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, width);
  return label;
}

static void style_row(lv_obj_t *target, int lit, uint32_t resting) {
  lv_obj_set_style_bg_color(target, lv_color_hex(lit ? COLOUR_PRIMARY : COLOUR_SURFACE_1), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(target, 0),
    lv_color_hex(lit ? COLOUR_ON_PRIMARY : resting), 0);
}

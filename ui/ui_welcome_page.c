#include "ui_internal.h"

#define HINTS_Y ui_px(506)
#define PLACE_Y ui_px(572)

static const char video_note[] = "Let\xe2\x80\x99s get to know your box. It takes about two minutes.";
static const char no_video_note[] = "Press OK to start watching.";
static const char video_place[] =
  "The welcome video is also in Settings \xe2\x80\xba System \xe2\x80\xba About.";

static lv_obj_t *holder;
static lv_obj_t *page;
static lv_font_t *title_font;
static enum ui_welcome_page shown;
static uint32_t shown_at;
static ui_welcome_answer_fn answer_handler;

static void build_page(void);
static void drop_page(void);

void ui_welcome_page_create(lv_obj_t *screen) {
  holder = lv_obj_create(screen);
  lv_obj_remove_style_all(holder);
  lv_obj_set_size(holder, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_remove_flag(holder, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(holder, LV_OBJ_FLAG_HIDDEN);
}

void ui_set_welcome_answer_handler(ui_welcome_answer_fn handler) {
  answer_handler = handler;
}

void ui_set_welcome_page(enum ui_welcome_page wanted) {
  if (wanted == shown) return;
  const int opens = shown == UI_WELCOME_PAGE_NONE;
  drop_page();
  shown = wanted;
  if (wanted == UI_WELCOME_PAGE_NONE) return;
  if (opens) shown_at = lv_tick_get();
  build_page();
}

int ui_welcome_page_showing(void) {
  return shown != UI_WELCOME_PAGE_NONE;
}

void ui_welcome_page_guard_keys(void) {
  shown_at = lv_tick_get();
}

void ui_welcome_page_cover(int covered) {
  lv_obj_set_flag(holder, LV_OBJ_FLAG_HIDDEN, covered || shown == UI_WELCOME_PAGE_NONE);
}

int ui_welcome_page_handle_key(enum ui_key key) {
  if (shown == UI_WELCOME_PAGE_NONE) return 0;
  if (ui_key_guard_running(shown_at) || !answer_handler) return 1;
  if (key == UI_KEY_OK) answer_handler(UI_WELCOME_ANSWER_START);
  if (key == UI_KEY_BACK) answer_handler(UI_WELCOME_ANSWER_SKIP);
  return 1;
}

static void build_page(void) {
  const int has_video = shown == UI_WELCOME_PAGE_VIDEO;
  page = ui_splash_page(holder);
  ui_splash_chips(page);
  title_font = ui_splash_title_font();
  ui_splash_words(page, title_font, COLOUR_TEXT_1, "MightyBox is ready",
    has_video ? video_note : no_video_note);
  lv_obj_t *hints = ui_hint_bar(page, LV_SIZE_CONTENT, 0);
  ui_key_hint(hints, "OK", "Start");
  if (has_video) ui_key_hint(hints, "Back", "Skip");
  lv_obj_align(hints, LV_ALIGN_TOP_MID, 0, HINTS_Y);
  if (has_video) {
    lv_obj_align(ui_text(page, ui_fonts.meta, COLOUR_TEXT_3, video_place), LV_ALIGN_TOP_MID, 0,
      PLACE_Y);
  }
  lv_obj_remove_flag(holder, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(holder);
}

static void drop_page(void) {
  lv_obj_add_flag(holder, LV_OBJ_FLAG_HIDDEN);
  if (page) lv_obj_delete(page);
  page = NULL;
  if (title_font) lv_tiny_ttf_destroy(title_font);
  title_font = NULL;
}

#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define SEARCH_X SCREEN_PAD
#define LABEL_Y ui_px(44)
#define KEYBOARD_Y ui_px(88)
#define KEYBOARD_WIDTH ui_px(600)
#define COLUMN_GAP ui_px(48)
#define LIST_X (SEARCH_X + KEYBOARD_WIDTH + COLUMN_GAP)
#define LIST_WIDTH (SCREEN_WIDTH - SCREEN_PAD - LIST_X)
#define LIST_HEIGHT (HINT_Y - ui_px(24) - KEYBOARD_Y)
#define HINT_Y (SCREEN_HEIGHT - ui_px(70))
#define SEARCH_TEXT_MAX 40
#define RESULTS_PAGE_ROWS 4

static lv_obj_t *page;
static lv_obj_t *keyboard;
static lv_obj_t *list;
static lv_obj_t *message;
static lv_obj_t *title;
static lv_obj_t *hint_bar;
static struct ui_voice_result results[UI_VOICE_RESULT_LIMIT];
static int result_count;
static char searched[UI_TEXT];
static char shown_query[UI_TEXT];
static int in_results;
static int results_focus;
static int scroll_y;
static int scroll_target_y;
static int scroll_reset;
static int games_only;

static void build_page(void);
static void render(void);
static void render_hints(void);
static void render_list(void);
static void render_message(void);
static void handle_keyboard_key(enum ui_key key);
static void handle_results_key(enum ui_key key);
static void move_focus(int step);
static void page_focus(int step);
static struct ui_voice_list shown_list(void);
static void remember_scroll(void);
static void release_contents(void);
static void open_focused(void);
static void reopen(void);
static void show(lv_obj_t *object, int visible);
static void open_scoped(int scope_to_games);

void ui_open_search(void) {
  open_scoped(0);
}

void ui_open_games_search(void) {
  open_scoped(1);
}

int ui_search_games_only(void) {
  return games_only;
}

static void open_scoped(int scope_to_games) {
  games_only = scope_to_games;
  if (!page) build_page();
  ui_screensaver_stop();
  ui_help_hide();
  ui_keyboard_show_in(keyboard);
  ui_keyboard_open("Done", 0, SEARCH_TEXT_MAX, 0);
  searched[0] = 0;
  shown_query[0] = 0;
  result_count = 0;
  in_results = 0;
  results_focus = 0;
  scroll_reset = 1;
  reopen();
}

int ui_search_showing(void) {
  return page && !lv_obj_has_flag(page, LV_OBJ_FLAG_HIDDEN);
}

int ui_search_on_results(void) {
  return ui_search_showing() && in_results;
}

int ui_search_typing(void) {
  return ui_search_showing();
}

void ui_search_hide(void) {
  if (!ui_search_showing()) return;
  lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
  release_contents();
  ui_keyboard_show_focus(1);
}

int ui_search_take_query(char query[UI_TEXT]) {
  if (!ui_search_showing() || !strcmp(ui_keyboard_text(), searched)) return 0;
  snprintf(searched, sizeof searched, "%s", ui_keyboard_text());
  snprintf(query, UI_TEXT, "%s", searched);
  return 1;
}

void ui_search_show_results(const char *query, const struct ui_voice_result *found, int count) {
  if (!ui_search_showing()) return;
  snprintf(shown_query, sizeof shown_query, "%s", query);
  result_count = count < UI_VOICE_RESULT_LIMIT ? count : UI_VOICE_RESULT_LIMIT;
  ui_voice_keep_results(results, found, result_count);
  results_focus = 0;
  scroll_reset = 1;
  if (!result_count) in_results = 0;
  render();
}

void ui_search_submit(void) {
  if (!ui_search_showing() || !result_count) return;
  in_results = 1;
  results_focus = 0;
  render();
}

int ui_search_handle_key(enum ui_key key) {
  if (!ui_search_showing()) return 0;
  if (key == UI_KEY_BLUE) return 0;
  if (key == UI_KEY_EXIT || key == UI_KEY_MENU) {
    ui_search_hide();
    return 0;
  }
  if (in_results) handle_results_key(key);
  else handle_keyboard_key(key);
  if (ui_search_showing()) render();
  return 1;
}

static void handle_keyboard_key(enum ui_key key) {
  if (key == UI_KEY_GREEN) {
    ui_search_submit();
    return;
  }
  const enum ui_keyboard_result result = ui_keyboard_handle_key(key);
  if (result == UI_KEYBOARD_CANCELLED) ui_search_hide();
  if (result == UI_KEYBOARD_DONE) ui_search_submit();
}

static void handle_results_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) in_results = 0;
  if (key == UI_KEY_UP && results_focus == 0) in_results = 0;
  else if (key == UI_KEY_UP) move_focus(-1);
  if (key == UI_KEY_DOWN) move_focus(1);
  if (ui_page_step(key)) page_focus(ui_page_step(key));
  if (key == UI_KEY_OK) open_focused();
  if (key == UI_KEY_RIGHT && result_count && ui_voice_result_opens_page(&results[results_focus])) {
    open_focused();
  }
}

static void move_focus(int step) {
  results_focus = ui_step_row(results_focus, result_count, step);
}

static void page_focus(int step) {
  const struct ui_voice_list shown = shown_list();
  results_focus = ui_voice_page_list(&shown, step);
}

static void open_focused(void) {
  if (!result_count) return;
  const struct ui_voice_result chosen = results[results_focus];
  ui_search_hide();
  ui_voice_open_result(&chosen, reopen);
}

static void reopen(void) {
  lv_obj_remove_flag(page, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_background(page);
  ui_keyboard_show_in(keyboard);
  render();
}

static void build_page(void) {
  page = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(page, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  title = ui_text(page, ui_fonts.meta, COLOUR_PRIMARY, "Search");
  lv_obj_set_pos(title, SEARCH_X + ROW_INSET, LABEL_Y);
  keyboard = ui_keyboard_create_sized(page, KEYBOARD_WIDTH);
  lv_obj_set_pos(keyboard, SEARCH_X, KEYBOARD_Y);
  list = lv_obj_create(page);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, LIST_X, KEYBOARD_Y);
  lv_obj_set_size(list, LIST_WIDTH, LIST_HEIGHT);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM);
  message = ui_web_text_create(page, ui_fonts.body, COLOUR_TEXT_2, LIST_WIDTH - ui_px(8));
  lv_obj_set_pos(message, LIST_X + ui_px(4), KEYBOARD_Y + ui_px(18));
  hint_bar = ui_hint_bar(page, SCREEN_WIDTH - 2 * SCREEN_PAD, HINT_Y);
  lv_obj_set_x(hint_bar, SEARCH_X);
}

static void render(void) {
  lv_label_set_text(title, games_only ? "Search games" : "Search");
  ui_keyboard_show_focus(!in_results);
  render_list();
  render_message();
  render_hints();
}

static void render_list(void) {
  if (lv_obj_get_child_count(list) && !scroll_reset) remember_scroll();
  if (scroll_reset) scroll_y = scroll_target_y = 0;
  scroll_reset = 0;
  lv_obj_clean(list);
  if (!result_count) return;
  const struct ui_voice_list shown = shown_list();
  int focus_top = 0;
  int focus_bottom = 0;
  ui_voice_fill_list(&shown, &focus_top, &focus_bottom);
  lv_obj_update_layout(list);
  lv_obj_scroll_to_y(list, scroll_y, LV_ANIM_OFF);
  ui_scroll_to_y(list, scroll_target_y);
  if (in_results) ui_scroll_span_into_view(list, focus_top, focus_bottom);
}

static struct ui_voice_list shown_list(void) {
  return (struct ui_voice_list){
    list, results, result_count, in_results ? results_focus : -1, 0, LIST_WIDTH,
  };
}

static void remember_scroll(void) {
  lv_point_t end;
  lv_obj_get_scroll_end(list, &end);
  scroll_y = lv_obj_get_scroll_y(list);
  scroll_target_y = end.y;
}

static void release_contents(void) {
  ui_web_text_set(message, "");
  lv_obj_clean(hint_bar);
  if (!lv_obj_get_child_count(list)) return;
  remember_scroll();
  lv_obj_clean(list);
}

static void render_message(void) {
  const int typed = ui_keyboard_text()[0] != 0;
  show(message, !result_count);
  if (!typed && games_only) {
    ui_web_text_set(message, "Type a game name. To type on a phone, open Remote in the MightyBox "
      "web app {address}.");
    return;
  }
  if (!typed) {
    ui_web_text_set(message, "Type a name to find channels, programmes, recordings, games and "
      "settings. To type on a phone, open Remote in the MightyBox web app {address}.");
    return;
  }
  if (strcmp(shown_query, ui_keyboard_text())) ui_web_text_set(message, "");
  else ui_web_text_set(message, "No matches");
}

static void render_hints(void) {
  lv_obj_clean(hint_bar);
  if (in_results) {
    ui_key_hint(hint_bar, "OK", ui_voice_open_verb(&results[results_focus]));
    ui_page_hint(hint_bar, result_count, RESULTS_PAGE_ROWS);
    ui_voice_input_hint(hint_bar);
    ui_key_hint(hint_bar, "Back", "Keyboard");
    ui_key_hint(hint_bar, "Exit", "Close");
    return;
  }
  ui_key_hint(hint_bar, "OK", "Type");
  if (result_count) ui_colour_hint(hint_bar, COLOUR_KEY_GREEN, "Results");
  ui_voice_input_hint(hint_bar);
  ui_key_hint(hint_bar, "Back", "Close");
}

static void show(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

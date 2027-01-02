#include <stdio.h>
#include "ui_internal.h"
#include "ui_kids.h"
#include "ui_kids_screens.h"
#include "ui_clash_internal.h"
#include "ui_media_internal.h"
#include "ui_remote_buttons.h"
#include "ui_reset.h"

#define VISIBLE_ROWS 7
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define LIST_X ui_px(130)
#define LIST_Y ui_px(165)
#define LIST_WIDTH (SCREEN_WIDTH - 2 * LIST_X)
#define HINTS_Y ui_px(650)
#define ROW_PAD ui_px(24)
#define TEXT_GAP ui_px(24)
#define LINE_WIDTH (LIST_WIDTH - 2 * ROW_PAD)
#define DETAIL_KEEPS (LINE_WIDTH * 45 / 100)
#define WATCH_MS 100
#define IDLE_CLOSE_MS 30000

struct row_widgets {
  lv_obj_t *box;
  lv_obj_t *title;
  lv_obj_t *detail;
  int index;
};

static struct ui_voice_list_row list_rows[UI_VOICE_LIST_LIMIT];
static int row_count;
static int focus;
static int top;
static struct ui_voice_list_handlers handlers;
static lv_obj_t *tint;
static lv_obj_t *heard_label;
static lv_obj_t *hint_bar;
static struct ui_row_pool row_pool;
static struct row_widgets slots[ROW_SLOTS];
static lv_timer_t *watch_timer;
static uint32_t used_at;

static void build(void);
static void build_row(struct row_widgets *row, int slot);
static lv_obj_t *build_line(lv_obj_t *box, const lv_font_t *font, uint32_t colour);
static void keep_rows(const struct ui_voice_list_row *rows, int count);
static void bring_to_front(void);
static int picture_behind(void);
static void fill_hints(void);
static void show_hints_over_picture(void);
static void show_rows(void);
static void fill_row(struct row_widgets *row, int index);
static int natural_width(const lv_font_t *font, const char *text);
static void move_focus(int step);
static void turn_page(int step);
static void choose_row(void);
static void watch(lv_timer_t *timer);
static int voice_not_allowed(void);
static int question_showing(void);

void ui_set_voice_list_handlers(const struct ui_voice_list_handlers *fresh) {
  handlers = *fresh;
}

int ui_voice_list_open(const char *heard, const struct ui_voice_list_row *rows, int count) {
  if (count <= 0 || voice_not_allowed()) return 0;
  ui_voice_hide();
  ui_make_room_for_voice_list();
  if (ui_voice_list_covered()) return 0;
  if (!tint) build();
  keep_rows(rows, count);
  ui_voice_quote(heard_label, heard);
  ui_row_pool_place(&row_pool, LIST_X - ROW_INSET, LIST_Y, LIST_WIDTH + 2 * ROW_INSET,
    LV_MIN(row_count, VISIBLE_ROWS));
  fill_hints();
  bring_to_front();
  show_rows();
  used_at = lv_tick_get();
  watch_timer = lv_timer_create(watch, WATCH_MS, NULL);
  ui_subtitles_refresh();
  ui_slideshow_cover(1);
  ui_scroll_hint_view();
  return 1;
}

void ui_voice_list_close(void) {
  if (!ui_voice_list_showing()) return;
  lv_timer_delete(watch_timer);
  watch_timer = NULL;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  ui_subtitles_refresh();
  ui_slideshow_cover(0);
  ui_scroll_hint_view();
}

int ui_voice_list_showing(void) {
  return watch_timer != NULL;
}

int ui_voice_list_row(void) {
  return focus;
}

int ui_voice_list_take_key(enum ui_key key) {
  if (!ui_voice_list_showing()) return 0;
  if (ui_voice_list_covered() || ui_remote_button_key(key)) {
    ui_voice_list_close();
    return 0;
  }
  used_at = lv_tick_get();
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) ui_voice_list_close();
  if (key == UI_KEY_UP) move_focus(-1);
  if (key == UI_KEY_DOWN) move_focus(1);
  if (ui_page_step(key)) turn_page(ui_page_step(key));
  if (key == UI_KEY_OK) choose_row();
  return 1;
}

int ui_voice_list_covered(void) {
  return voice_not_allowed() || question_showing();
}

int ui_voice_undo_covered(void) {
  if (!ui_game_playing()) return ui_voice_list_covered();
  return question_showing() || ui_notice_shown() != UI_NOTICE_NONE || ui_pin_showing();
}

static int question_showing(void) {
  return ui_screensaver_showing() || ui_help_showing() ||
    ui_clash_open() || ui_live_record_open() || ui_sleep_sheet_open() || ui_confirm_open() ||
    ui_extra_time_showing() || ui_guide_confirm_open() || ui_subtitles_sheet_open() ||
    ui_kids_sheet_showing() || ui_media_sheet_open();
}

static int voice_not_allowed(void) {
  return ui_voice_blocked() != UI_VOICE_BLOCK_NONE || ui_kids_in_use() ||
    ui_uninstall_showing() || ui_reset_running();
}

static void keep_rows(const struct ui_voice_list_row *rows, int count) {
  row_count = LV_MIN(count, UI_VOICE_LIST_LIMIT);
  for (int i = 0; i < row_count; i++) list_rows[i] = rows[i];
  for (int i = 0; i < ROW_SLOTS; i++) slots[i].index = -1;
  focus = 0;
  top = 0;
}

static void bring_to_front(void) {
  lv_obj_set_parent(tint, ui_search_showing() ? lv_layer_top() : lv_screen_active());
  lv_obj_set_style_bg_opa(tint, picture_behind() ? MODAL_TINT_OPA : LV_OPA_COVER, 0);
  lv_obj_move_foreground(tint);
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

static int picture_behind(void) {
  if (ui_slideshow_showing()) return 1;
  return ui_watching() && !ui_radio_showing() && !ui_lock_screen_showing();
}

static void build(void) {
  tint = ui_modal_tint(lv_screen_active());
  lv_obj_t *page = lv_obj_create(tint);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  heard_label = ui_voice_heading(page);
  ui_row_pool_create(&row_pool, page, VISIBLE_ROWS, LIST_ROW_HEIGHT, LIST_ROW_GAP);
  for (int i = 0; i < ROW_SLOTS; i++) build_row(&slots[i], i);
  hint_bar = ui_hint_bar(page, LIST_WIDTH, HINTS_Y);
  lv_obj_set_x(hint_bar, LIST_X);
}

static void build_row(struct row_widgets *row, int slot) {
  row->box = lv_obj_create(row_pool.holder);
  lv_obj_remove_style_all(row->box);
  lv_obj_set_size(row->box, LIST_WIDTH, LIST_ROW_HEIGHT);
  lv_obj_set_pos(row->box, ROW_INSET, ui_row_pool_slot_y(&row_pool, slot));
  lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row->box, ROW_PAD, 0);
  lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
  row->title = build_line(row->box, ui_fonts.section, COLOUR_TEXT_1);
  const int title_y = (LIST_ROW_HEIGHT - lv_font_get_line_height(ui_fonts.section)) / 2;
  lv_obj_align(row->title, LV_ALIGN_TOP_LEFT, 0, title_y);
  row->detail = build_line(row->box, ui_fonts.body, COLOUR_TEXT_2);
  lv_obj_align(row->detail, LV_ALIGN_TOP_RIGHT, 0,
    ui_top_on_baseline(ui_fonts.body, ui_fonts.section, title_y));
}

static lv_obj_t *build_line(lv_obj_t *box, const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(box, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(label, lv_font_get_line_height(font));
  return label;
}

static void fill_hints(void) {
  lv_obj_clean(hint_bar);
  ui_key_hint(hint_bar, "OK", "Choose");
  ui_page_hint(hint_bar, row_count, VISIBLE_ROWS);
  ui_key_hint(hint_bar, "Back", "Close");
  show_hints_over_picture();
}

static void show_hints_over_picture(void) {
  for (uint32_t i = 0; i < lv_obj_get_child_count(hint_bar); i++) {
    lv_obj_t *hint = lv_obj_get_child(hint_bar, (int32_t)i);
    lv_obj_t *chip = lv_obj_get_child(hint, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(COLOUR_SURFACE_1), 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(COLOUR_TEXT_4), 0);
    lv_obj_set_style_border_width(chip, ui_px(1), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(hint, -1), lv_color_hex(COLOUR_TEXT_1), 0);
  }
}

static void show_rows(void) {
  ui_row_pool_show_list(&row_pool, top, row_count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int index = ui_row_pool_index(&row_pool, i);
    const int filled = index >= 0 && index < row_count;
    lv_obj_set_flag(slots[i].box, LV_OBJ_FLAG_HIDDEN, !filled);
    if (!filled) continue;
    if (slots[i].index != index) fill_row(&slots[i], index);
    ui_style_row(slots[i].box, index == focus);
  }
}

static void fill_row(struct row_widgets *row, int index) {
  const struct ui_voice_list_row *shown = &list_rows[index];
  const int title_wants = natural_width(ui_fonts.section, shown->title);
  const int detail_wants = natural_width(ui_fonts.body, shown->detail);
  const int title_room = LINE_WIDTH - TEXT_GAP - LV_MIN(detail_wants, DETAIL_KEEPS);
  const int title_width = LV_MIN(title_wants, title_room);
  row->index = index;
  lv_obj_set_width(row->title, title_width);
  lv_obj_set_width(row->detail, LV_MIN(detail_wants, LINE_WIDTH - TEXT_GAP - title_width));
  lv_label_set_text(row->title, shown->title);
  lv_label_set_text(row->detail, shown->detail);
}

static int natural_width(const lv_font_t *font, const char *text) {
  lv_point_t size;
  lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x + ui_px(2);
}

static void move_focus(int step) {
  focus = ui_step_row(focus, row_count, step);
  const int before = top;
  if (focus < top) top = focus;
  if (focus >= top + VISIBLE_ROWS) top = focus - VISIBLE_ROWS + 1;
  if (top != before) ui_row_pool_glide(&row_pool);
  show_rows();
}

static void turn_page(int step) {
  const struct ui_page_spot spot = ui_page_turn((struct ui_page_spot){focus, top}, row_count,
    VISIBLE_ROWS, step);
  if (spot.top != top) ui_row_pool_glide(&row_pool);
  focus = spot.row;
  top = spot.top;
  show_rows();
}

static void choose_row(void) {
  const int row = focus;
  if (!list_rows[row].stays_open) ui_voice_list_close();
  if (handlers.choose) handlers.choose(row);
}

static void watch(lv_timer_t *timer) {
  (void)timer;
  if (ui_voice_list_covered() || lv_tick_elaps(used_at) >= IDLE_CLOSE_MS) ui_voice_list_close();
}

void ui_voice_list_undo(void) {
  if (handlers.undo) handlers.undo();
}

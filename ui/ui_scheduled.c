#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "recording_rules.h"
#include "watch_words.h"
#include "ui_clash_internal.h"
#include "ui_guide_internal.h"

#define VISIBLE_ROWS RECORDINGS_ROWS
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define ROW_HEIGHT RECORDINGS_ROW_HEIGHT
#define ROW_GAP RECORDINGS_ROW_GAP
#define ROW_WIDTH (CONTENT_WIDTH - ui_px(8))
#define TEXT_X ui_px(24)
#define NAME_TOP RECORDINGS_NAME_TOP
#define NOW_TOP RECORDINGS_NOW_TOP
#define BAR_TOP RECORDINGS_BAR_TOP
#define BAR_HEIGHT ui_px(3)
#define LINE_WIDTH (CONTENT_WIDTH - ui_px(60) - TEXT_X)
#define END_WIDTH (LINE_WIDTH * 2 / 5)
#define DETAIL_WIDTH (LINE_WIDTH - END_WIDTH - ui_px(24))
#define CHEVRON_RESERVE ui_px(32)
#define LIST_Y RECORDINGS_LIST_Y
#define PANEL_HEIGHT RECORDINGS_PANEL_HEIGHT
#define HEADING_Y ui_px(14)
#define FOOTER_Y RECORDINGS_FOOTER_Y
#define SHEET_WIDTH MENU_DIALOG_WIDTH
#define SHEET_ROW_HEIGHT ui_px(52)
#define SHEET_ROWS 5
#define DOT_SIZE ui_px(10)
#define KEY_TEXT 80
#define ITEM_LIMIT (UI_SCHEDULE_LIMIT + UI_SERIES_LIMIT + UI_REMINDER_LIMIT)
#define ORDER_LIMIT (UI_SERIES_LIMIT + 1)
#define NOT_LIFTED -1
#define LIFT_OUTLINE ui_px(2)
#define LIFT_SHADOW ui_px(28)
#define MUTED_OPA LV_OPA_40
#define GRIP_SIZE ui_px(22)
#define HINT_WIDTH (CONTENT_WIDTH - ui_px(130))
#define SHEET_VALUE_WIDTH ui_px(250)
#define OPTION_ROWS 5
#define SERIES_OPTION_ROWS 4
#define WATCH_TITLE_MIN 2
#define WATCH_TITLE_MAX 60
#define TYPING_TITLE_Y (HEADING_Y + ui_px(13))
#define TYPING_KEYBOARD_Y (HEADING_Y + ui_px(68))

enum sheet_kind {
  SHEET_NONE,
  SHEET_CANCEL,
  SHEET_SKIP,
  SHEET_STOP,
  SHEET_SERIES,
  SHEET_CANCEL_SERIES,
  SHEET_REMINDER,
  SHEET_CLASHED,
  SHEET_SERIES_OPTIONS,
  SHEET_RECORDING,
};

enum choice {
  CHOICE_KEEP_RECORDING,
  CHOICE_CANCEL_RECORDING,
  CHOICE_KEEP_EPISODE,
  CHOICE_SKIP_EPISODE,
  CHOICE_STOP_RECORDING,
  CHOICE_SHOW_EPISODES,
  CHOICE_ASK_CANCEL_SERIES,
  CHOICE_KEEP_SERIES,
  CHOICE_CANCEL_SERIES,
  CHOICE_KEEP_REMINDER,
  CHOICE_CANCEL_REMINDER,
  CHOICE_CLASH,
  CHOICE_SERIES_OPTIONS,
  CHOICE_EXTRA_TIME,
  CHOICE_ASK_CANCEL_RECORDING,
  CHOICE_ASK_STOP_RECORDING,
};

enum option_row {
  OPTION_START_EARLY,
  OPTION_FINISH_LATE,
  OPTION_KEEP,
  OPTION_SKIP_RECORDED,
  OPTION_CHANNELS,
};

struct item {
  int series;
  int reminder;
  int one_offs;
  int index;
  int64_t when;
};

struct row_widgets {
  lv_obj_t *box;
  lv_obj_t *dot;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *end;
  lv_obj_t *chevron;
  lv_obj_t *grip;
  lv_obj_t *progress;
};

struct sheet_widgets {
  lv_obj_t *backdrop;
  lv_obj_t *card;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *note;
  lv_obj_t *rows[SHEET_ROWS];
  lv_obj_t *labels[SHEET_ROWS];
  lv_obj_t *values[SHEET_ROWS];
  lv_obj_t *hints;
};

static const char *const choice_names[] = {
  "Keep recording", "Cancel recording", "Keep episode", "Skip episode", "End recording",
  "Show episodes", "Cancel series", "Keep series", "Cancel series", "Keep reminder",
  "Cancel reminder", "Recording clash", "Extra time and episodes to keep", "Extra time",
  "Cancel recording", "End recording",
};
static const char *const option_names[OPTION_ROWS] = {
  "Start early", "Finish late", "Episodes to keep", "Skip episodes already recorded", "Channels",
};

static ui_schedule_fn schedule_handler;
static ui_series_rules_fn series_rules_handler;
static ui_watch_words_fn watch_words_handler;
static ui_recording_padding_fn padding_handler;
static char extra_time_uuid[KEY_TEXT];
static struct ui_recording_rules options;
static int options_changed;
static int option_count;
static int page_focused;
static int typing;
static lv_obj_t *typing_page;
static lv_obj_t *typing_keyboard;
static lv_obj_t *view;
static lv_obj_t *heading;
static lv_obj_t *empty_label;
static lv_obj_t *clash_label;
static lv_obj_t *hint_bar;
static struct row_widgets rows[ROW_SLOTS];
static struct ui_row_pool row_pool;
static struct sheet_widgets sheet;
static struct ui_scheduled recordings[UI_SCHEDULE_LIMIT];
static int recording_count;
static struct ui_series_rule series[UI_SERIES_LIMIT];
static int series_count;
static struct item items[ITEM_LIMIT];
static int item_count;
static int view_open;
static int focused;
static char folder_uuid[UI_TEXT];
static int selected;
static int top;
static enum sheet_kind sheet_kind;
static enum choice sheet_choices[SHEET_ROWS];
static int sheet_count;
static int sheet_selected;
static char sheet_uuid[KEY_TEXT];
static int64_t clock_now;
static int clock_24_hour;
static struct ui_clash clashes[UI_CLASH_LIMIT];
static int clash_count;
static char priority_order[ORDER_LIMIT][UI_TEXT];
static int priority_count;
static char lift_start_order[ORDER_LIMIT][UI_TEXT];
static ui_priority_fn priority_handler;
static int priority_open;
static int lifted = NOT_LIFTED;

static void build_heading(void);
static void open_series_options(const struct ui_series_rule *rule);
static void close_series_options(void);
static void open_extra_time(const struct ui_scheduled *entry);
static void save_extra_time(const struct ui_recording_rules *values);
static void add_padding_summary(char *text, size_t size, int start_early, int finish_late);
static void add_by_time(char *text, size_t size, const struct ui_scheduled *entry);
static const char *rule_channel(const struct ui_series_rule *rule);
static int options_handle_key(enum ui_key key);
static void change_option(int step);
static int step_keep(int keep, int step);
static void render_options(void);
static void option_value(int row, char *out, size_t size);
static void build_typing_page(void);
static void show_typing(void);
static int typing_handle_key(enum ui_key key);
static void words_handle_key(enum ui_key key);
static int at_list_root(void);
static void open_priority(void);
static void close_priority(void);
static void rebuild_priority(void);
static int priority_handle_key(enum ui_key key);
static void lift_item(void);
static void drop_item(void);
static void cancel_lift(void);
static void shift_item(int delta);
static void save_priority(void);
static int sync_priority_from_items(void);
static int can_reorder(void);
static void render_priority_row(struct row_widgets *row, const struct item *item);
static void style_lift(struct row_widgets *row, int at);
static void render_hints(void);
static void clash_note(char *out, size_t size);
static const struct ui_clash *clash_of(const struct ui_scheduled *entry);
static int skipped_episodes(const char *series_uuid);
static void build_rows(void);
static void build_footer(void);
static void build_sheet(void);
static void rebuild(void);
static void add_item(int is_series, int index, int64_t when);
static void add_reminder_items(void);
static void render_reminder_row(struct row_widgets *row, const struct ui_reminder *reminder);
static void reminder_key(const struct ui_reminder *reminder, char *out, size_t size);
static const struct ui_reminder *find_reminder(const char *key);
static void describe_reminder(const struct ui_reminder *reminder, char *out, size_t size);
static int sheet_subject_gone(void);
static int compare_items(const void *a, const void *b);
static void item_key(const struct item *item, char *out, size_t size);
static void restore_selection(const char *key);
static void render(void);
static void render_row(struct row_widgets *row, const struct item *item, int row_focused);
static void render_recording_row(struct row_widgets *row, const struct ui_scheduled *entry);
static void render_series_row(struct row_widgets *row, const struct ui_series_rule *rule);
static void show_airing_progress(struct row_widgets *row, const struct ui_scheduled *entry);
static void place_end(struct row_widgets *row, int width);
static lv_obj_t *build_progress(lv_obj_t *row);
static void render_heading(void);
static void render_sheet(void);
static void style_choice(int slot, int choice_focused, enum choice picked);
static void move_selection(int delta);
static void page_selection(int step);
static void activate(int options);
static int focused_series_folder(void);
static const struct ui_series_rule *focused_series_row(void);
static void toggle_series_paused(void);
static void open_folder(const struct ui_series_rule *rule);
static void close_folder(void);
static void open_recording_sheet(const struct ui_scheduled *entry);
static void open_sheet(enum sheet_kind kind, const char *uuid, const enum choice *choices,
  int count);
static void close_sheet(void);
static int sheet_handle_key(enum ui_key key);
static void choose(enum choice picked);
static void request(enum ui_schedule_action action, const char *uuid);
static const struct ui_scheduled *find_recording(const char *uuid);
static const struct ui_series_rule *find_series(const char *uuid);
static int series_recording_now(const char *uuid);
static void describe_when(const struct ui_scheduled *entry, int with_day, char *out, size_t size);
static void describe_series(const struct ui_series_rule *rule, char *out, size_t size);
static const char *plural(int count, const char *one, const char *many);
static int64_t now_seconds(void);
static void show(lv_obj_t *object, int visible);
static void single_line(lv_obj_t *label, const lv_font_t *font, int width);

void ui_set_schedule(const struct ui_scheduled *fresh, int count,
  const struct ui_series_rule *fresh_series, int fresh_series_count) {
  char key[KEY_TEXT] = "";
  if (selected < item_count) item_key(&items[selected], key, sizeof key);
  if (priority_open) sync_priority_from_items();
  recording_count = count < UI_SCHEDULE_LIMIT ? count : UI_SCHEDULE_LIMIT;
  memcpy(recordings, fresh, sizeof recordings[0] * (size_t)recording_count);
  series_count = fresh_series_count < UI_SERIES_LIMIT ? fresh_series_count : UI_SERIES_LIMIT;
  memcpy(series, fresh_series, sizeof series[0] * (size_t)series_count);
  if (folder_uuid[0] && !find_series(folder_uuid)) close_folder();
  rebuild();
  restore_selection(key);
  if (lifted != NOT_LIFTED) lifted = selected;
  if (sheet_kind != SHEET_NONE && sheet_subject_gone()) close_sheet();
  if (view) render();
  ui_recordings_schedule_changed();
  ui_scroll_refit();
}

void ui_scheduled_reminders_changed(void) {
  char key[KEY_TEXT] = "";
  if (selected < item_count) item_key(&items[selected], key, sizeof key);
  if (priority_open) sync_priority_from_items();
  rebuild();
  restore_selection(key);
  if (lifted != NOT_LIFTED) lifted = selected;
  if (sheet_kind != SHEET_NONE && sheet_subject_gone()) close_sheet();
  if (view) render();
  ui_recordings_schedule_changed();
  ui_scroll_refit();
}

static int sheet_subject_gone(void) {
  if (sheet_kind == SHEET_REMINDER) return !find_reminder(sheet_uuid);
  if (sheet_kind == SHEET_SERIES || sheet_kind == SHEET_CANCEL_SERIES ||
    sheet_kind == SHEET_SERIES_OPTIONS) {
    return !find_series(sheet_uuid);
  }
  return !find_recording(sheet_uuid);
}

void ui_set_schedule_handler(ui_schedule_fn handler) {
  schedule_handler = handler;
  ui_clash_set_handler(handler);
}

void ui_set_priority_handler(ui_priority_fn handler) {
  priority_handler = handler;
}

void ui_set_series_rules_handler(ui_series_rules_fn handler) {
  series_rules_handler = handler;
}

void ui_set_recording_padding_handler(ui_recording_padding_fn handler) {
  padding_handler = handler;
}

void ui_set_watch_words_handler(ui_watch_words_fn handler) {
  watch_words_handler = handler;
}

void ui_scheduled_page_focus(int focused_page) {
  page_focused = focused_page;
}

int ui_scheduled_typing(void) {
  return view_open && typing;
}

void ui_scheduled_start_typing(void) {
  if (!view_open) return;
  close_sheet();
  typing = 1;
  ui_keyboard_show_in(typing_keyboard);
  ui_keyboard_open("Add", WATCH_TITLE_MIN, WATCH_TITLE_MAX, 0);
  render();
}

void ui_set_clashes(const struct ui_clash *fresh, int count) {
  clash_count = count < UI_CLASH_LIMIT ? count : UI_CLASH_LIMIT;
  memcpy(clashes, fresh, sizeof clashes[0] * (size_t)clash_count);
  if (view) render();
}

void ui_set_recording_priority(const char (*order)[UI_TEXT], int count) {
  if (priority_open) return;
  priority_count = count < ORDER_LIMIT ? count : ORDER_LIMIT;
  memcpy(priority_order, order, sizeof priority_order[0] * (size_t)priority_count);
}

lv_obj_t *ui_scheduled_create(lv_obj_t *parent) {
  view = lv_obj_create(parent);
  lv_obj_remove_style_all(view);
  lv_obj_set_size(view, CONTENT_WIDTH, PANEL_HEIGHT);
  lv_obj_set_style_bg_color(view, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(view, LV_OPA_COVER, 0);
  lv_obj_remove_flag(view, LV_OBJ_FLAG_SCROLLABLE);
  build_heading();
  build_rows();
  build_footer();
  build_sheet();
  build_typing_page();
  ui_watch_words_create(view);
  lv_obj_set_style_bg_opa(view, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(view, LV_OBJ_FLAG_HIDDEN);
  return view;
}

void ui_scheduled_set_clock(int64_t now, int use_24_hour) {
  const int changed = now / 60 != clock_now / 60 || use_24_hour != clock_24_hour;
  clock_now = now;
  clock_24_hour = use_24_hour;
  ui_clash_set_clock(now, use_24_hour);
  if (changed && view_open) render();
}

void ui_scheduled_open(void) {
  view_open = 1;
  folder_uuid[0] = 0;
  selected = 0;
  top = 0;
  rebuild();
  render();
}

void ui_scheduled_select_last(void) {
  if (!item_count) return;
  selected = item_count - 1;
  ui_row_pool_glide(&row_pool);
  render();
}

void ui_scheduled_select(const char *key) {
  if (!view_open) return;
  restore_selection(key);
  render();
}

void ui_scheduled_close(void) {
  ui_extra_time_close_for(save_extra_time);
  view_open = 0;
  folder_uuid[0] = 0;
  if (priority_open) close_priority();
  close_sheet();
  render();
}

int ui_scheduled_at_root(void) {
  return view_open && !folder_uuid[0] && !priority_open && sheet_kind == SHEET_NONE;
}

int ui_scheduled_sheet_open(void) {
  return sheet_kind != SHEET_NONE;
}

int ui_scheduled_options_open(void) {
  return sheet_kind == SHEET_SERIES_OPTIONS;
}

int ui_scheduled_at_top(void) {
  return ui_scheduled_at_root() && selected == 0;
}

int ui_scheduled_in_folder(void) {
  return view_open && (folder_uuid[0] || priority_open);
}

int ui_scheduled_count(void) {
  return recording_count;
}

int ui_scheduled_items(void) {
  return item_count;
}

int ui_scheduled_handle_key(enum ui_key key) {
  if (typing) return typing_handle_key(key);
  if (sheet_kind == SHEET_SERIES_OPTIONS) return options_handle_key(key);
  if (sheet_kind != SHEET_NONE) return sheet_handle_key(key);
  if (priority_open) return priority_handle_key(key);
  if (key == UI_KEY_YELLOW && !folder_uuid[0]) {
    ui_scheduled_start_typing();
    return 1;
  }
  if (key == UI_KEY_GREEN && can_reorder()) {
    open_priority();
    render();
    return 1;
  }
  if (key == UI_KEY_RED && focused_series_row()) {
    toggle_series_paused();
    render();
    return 1;
  }
  if (key == UI_KEY_LEFT || key == UI_KEY_BACK) {
    if (!folder_uuid[0]) {
      view_open = 0;
      render();
      return 0;
    }
    close_folder();
  }
  if (key == UI_KEY_UP) move_selection(-1);
  if (key == UI_KEY_DOWN) move_selection(1);
  if (ui_page_step(key)) page_selection(ui_page_step(key));
  if (key == UI_KEY_OK) activate(0);
  if (key == UI_KEY_RIGHT && focused_series_folder()) activate(0);
  if (key == UI_KEY_INFO) activate(1);
  render();
  return 1;
}

void ui_scheduled_focus(int page_focused) {
  focused = page_focused;
  if (!page_focused) close_sheet();
  if (!page_focused && lifted != NOT_LIFTED) cancel_lift();
  render();
}

static void build_heading(void) {
  heading = ui_breadcrumb_create(view, CONTENT_WIDTH - ui_px(40));
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, ui_px(4), HEADING_Y);
  clash_label = ui_text(view, ui_fonts.meta, COLOUR_WARNING, "");
  lv_obj_set_style_text_align(clash_label, LV_TEXT_ALIGN_RIGHT, 0);
  single_line(clash_label, ui_fonts.meta, CONTENT_WIDTH - ui_px(380));
  lv_obj_align(clash_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET,
    ui_top_on_baseline(ui_fonts.meta, ui_fonts.section, HEADING_Y));
}

static void build_rows(void) {
  ui_row_pool_create(&row_pool, view, VISIBLE_ROWS, ROW_HEIGHT, ROW_GAP);
  ui_row_pool_place(&row_pool, 0, LIST_Y, CONTENT_WIDTH, VISIBLE_ROWS);
  for (int i = 0; i < ROW_SLOTS; i++) {
    struct row_widgets *row = &rows[i];
    row->box = lv_obj_create(row_pool.holder);
    lv_obj_remove_style_all(row->box);
    lv_obj_set_size(row->box, ROW_WIDTH, ROW_HEIGHT);
    lv_obj_set_pos(row->box, ui_px(4), ui_row_pool_slot_y(&row_pool, i));
    lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row->box, ui_px(20), 0);
    lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
    row->dot = lv_obj_create(row->box);
    lv_obj_remove_style_all(row->dot);
    lv_obj_set_size(row->dot, DOT_SIZE, DOT_SIZE);
    lv_obj_set_style_radius(row->dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(row->dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(row->dot, lv_color_hex(COLOUR_RECORD), 0);
    lv_obj_align(row->dot, LV_ALIGN_LEFT_MID, 0, 0);
    row->title = ui_text(row->box, ui_fonts.section, COLOUR_TEXT_1, "");
    single_line(row->title, ui_fonts.section, LINE_WIDTH);
    lv_obj_align(row->title, LV_ALIGN_TOP_LEFT, TEXT_X, NAME_TOP);
    row->detail = ui_text(row->box, ui_fonts.meta, COLOUR_TEXT_2, "");
    single_line(row->detail, ui_fonts.meta, DETAIL_WIDTH);
    lv_obj_align(row->detail, LV_ALIGN_TOP_LEFT, TEXT_X, NOW_TOP);
    row->end = ui_text(row->box, ui_fonts.meta, COLOUR_TEXT_3, "");
    single_line(row->end, ui_fonts.meta, END_WIDTH);
    lv_obj_set_style_text_align(row->end, LV_TEXT_ALIGN_RIGHT, 0);
    row->chevron = ui_text(row->box, ui_fonts.title, COLOUR_TEXT_3, "›");
    lv_obj_align(row->chevron, LV_ALIGN_RIGHT_MID, 0, ui_px(-2));
    row->grip = ui_glyph_create(row->box, GRIP_SIZE);
    ui_glyph_set(row->grip, UI_GLYPH_GRIP, 0);
    lv_obj_align(row->grip, LV_ALIGN_RIGHT_MID, 0, 0);
    row->progress = build_progress(row->box);
    lv_obj_set_style_outline_pad(row->box, LIFT_OUTLINE, 0);
    lv_obj_set_style_outline_color(row->box, lv_color_hex(COLOUR_TEXT_1), 0);
    lv_obj_set_style_shadow_color(row->box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(row->box, LV_OPA_70, 0);
    lv_obj_set_style_shadow_offset_y(row->box, ui_px(8), 0);
  }
  empty_label = ui_text(view, ui_fonts.body, COLOUR_TEXT_3,
    "Nothing scheduled. Choose a show in the Guide and press Record.");
  lv_obj_align(empty_label, LV_ALIGN_TOP_LEFT, ui_px(12), LIST_Y + ui_px(12));
}

static lv_obj_t *build_progress(lv_obj_t *row) {
  lv_obj_t *bar = lv_bar_create(row);
  lv_obj_set_size(bar, DETAIL_WIDTH, BAR_HEIGHT);
  lv_obj_align(bar, LV_ALIGN_TOP_LEFT, TEXT_X, BAR_TOP);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_ON_PRIMARY), LV_PART_MAIN | LV_STATE_USER_1);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_RECORD), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  return bar;
}

static void build_footer(void) {
  hint_bar = ui_hint_bar(view, HINT_WIDTH, FOOTER_Y);
}

static void build_sheet(void) {
  sheet.backdrop = ui_modal_tint(lv_obj_get_screen(view));
  sheet.card = ui_card(sheet.backdrop, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(sheet.card, ui_px(24), 0);
  lv_obj_set_style_bg_color(sheet.card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(sheet.card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet.card, ui_px(6), 0);
  lv_obj_center(sheet.card);
  sheet.title = ui_text(sheet.card, ui_fonts.section, COLOUR_TEXT_1, "");
  single_line(sheet.title, ui_fonts.section, SHEET_WIDTH - ui_px(48));
  sheet.detail = ui_text(sheet.card, ui_fonts.meta, COLOUR_TEXT_2, "");
  single_line(sheet.detail, ui_fonts.meta, SHEET_WIDTH - ui_px(48));
  sheet.note = ui_text(sheet.card, ui_fonts.meta, COLOUR_TEXT_2, "");
  single_line(sheet.note, ui_fonts.meta, SHEET_WIDTH - ui_px(48));
  lv_obj_set_style_margin_bottom(sheet.note, ui_px(10), 0);
  lv_obj_set_style_margin_bottom(sheet.detail, ui_px(10), 0);
  for (int i = 0; i < SHEET_ROWS; i++) {
    lv_obj_t *row = lv_obj_create(sheet.card);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, SHEET_WIDTH - ui_px(48), SHEET_ROW_HEIGHT);
    lv_obj_set_style_radius(row, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row, ui_px(18), 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    sheet.labels[i] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
    lv_obj_align(sheet.labels[i], LV_ALIGN_LEFT_MID, 0, 0);
    sheet.values[i] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
    lv_obj_set_width(sheet.values[i], SHEET_VALUE_WIDTH);
    lv_obj_set_style_text_align(sheet.values[i], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(sheet.values[i], LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_flag(sheet.values[i], LV_OBJ_FLAG_HIDDEN);
    sheet.rows[i] = row;
  }
  sheet.hints = ui_hint_bar(sheet.card, SHEET_WIDTH - ui_px(48), 0);
  lv_obj_set_style_margin_top(sheet.hints, ui_px(6), 0);
  ui_key_hint(sheet.hints, "\xe2\x80\xb9 \xe2\x80\xba", "Change");
  ui_key_hint(sheet.hints, "OK", "Done");
  lv_obj_add_flag(sheet.hints, LV_OBJ_FLAG_HIDDEN);
}

static void rebuild(void) {
  item_count = 0;
  if (priority_open) {
    rebuild_priority();
    return;
  }
  for (int i = 0; i < recording_count; i++) {
    const struct ui_scheduled *entry = &recordings[i];
    const int in_folder = folder_uuid[0] && !strcmp(entry->series, folder_uuid);
    const int single = !folder_uuid[0] && (!entry->series[0] || !find_series(entry->series));
    if (in_folder || single) add_item(0, i, entry->start);
  }
  for (int i = 0; !folder_uuid[0] && i < series_count; i++) {
    add_item(1, i, series[i].upcoming ? series[i].next_start : INT64_MAX);
  }
  if (!folder_uuid[0]) add_reminder_items();
  qsort(items, (size_t)item_count, sizeof items[0], compare_items);
  if (folder_uuid[0] && !item_count) {
    close_folder();
    return;
  }
  if (selected >= item_count) selected = item_count ? item_count - 1 : 0;
}

static void add_item(int is_series, int index, int64_t when) {
  if (item_count == ITEM_LIMIT) return;
  items[item_count] = (struct item){.series = is_series, .index = index, .when = when};
  item_count++;
}

static void add_reminder_items(void) {
  for (int i = 0; i < ui_reminder_count() && item_count < ITEM_LIMIT; i++) {
    items[item_count] = (struct item){.reminder = 1, .index = i, .when = ui_reminder_at(i)->start};
    item_count++;
  }
}

static int compare_items(const void *a, const void *b) {
  const struct item *left = a;
  const struct item *right = b;
  if (left->when != right->when) return left->when < right->when ? -1 : 1;
  if (left->series != right->series) return left->series - right->series;
  if (left->reminder != right->reminder) return left->reminder - right->reminder;
  return left->index - right->index;
}

static void item_key(const struct item *item, char *out, size_t size) {
  if (item->one_offs) {
    snprintf(out, size, "%s", UI_PRIORITY_ONE_OFFS);
    return;
  }
  if (item->reminder) {
    const struct ui_reminder *reminder = ui_reminder_at(item->index);
    if (reminder) reminder_key(reminder, out, size);
    else out[0] = 0;
    return;
  }
  snprintf(out, size, "%s", item->series ? series[item->index].uuid : recordings[item->index].uuid);
}

static void reminder_key(const struct ui_reminder *reminder, char *out, size_t size) {
  snprintf(out, size, "reminder %lld %d %.40s", (long long)reminder->start,
    reminder->channel_number, reminder->title);
}

static const struct ui_reminder *find_reminder(const char *key) {
  char candidate[KEY_TEXT];
  for (int i = 0; i < ui_reminder_count(); i++) {
    reminder_key(ui_reminder_at(i), candidate, sizeof candidate);
    if (!strcmp(candidate, key)) return ui_reminder_at(i);
  }
  return NULL;
}

static void restore_selection(const char *key) {
  char candidate[KEY_TEXT];
  for (int i = 0; key[0] && i < item_count; i++) {
    item_key(&items[i], candidate, sizeof candidate);
    if (strcmp(candidate, key)) continue;
    selected = i;
    return;
  }
  if (selected >= item_count) selected = item_count ? item_count - 1 : 0;
}

static void render(void) {
  show(view, view_open);
  if (!view_open) return;
  if (selected < top) top = selected;
  if (selected >= top + VISIBLE_ROWS) top = selected - VISIBLE_ROWS + 1;
  const int last_top = item_count > VISIBLE_ROWS ? item_count - VISIBLE_ROWS : 0;
  if (top > last_top) top = last_top;
  ui_row_pool_show_list(&row_pool, top, item_count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int at = ui_row_pool_index(&row_pool, i);
    show(rows[i].box, at >= 0 && at < item_count);
    if (at < 0 || at >= item_count) continue;
    render_row(&rows[i], &items[at], focused && at == selected);
    style_lift(&rows[i], at);
  }
  show(empty_label, item_count == 0);
  render_hints();
  render_heading();
  char note[UI_LONG_TEXT * 2];
  clash_note(note, sizeof note);
  lv_label_set_text(clash_label, note);
  show(clash_label, note[0] && !priority_open);
  render_sheet();
  show_typing();
}

static void render_row(struct row_widgets *row, const struct item *item, int row_focused) {
  show(row->dot, 0);
  show(row->chevron, 0);
  show(row->grip, 0);
  show(row->progress, 0);
  lv_obj_set_style_text_color(row->end, lv_color_hex(COLOUR_TEXT_3), 0);
  if (priority_open) render_priority_row(row, item);
  else if (item->reminder) render_reminder_row(row, ui_reminder_at(item->index));
  else if (item->series) render_series_row(row, &series[item->index]);
  else render_recording_row(row, &recordings[item->index]);
  ui_style_row(row->box, row_focused);
  if (item->series && !item->reminder && !priority_open && series[item->index].paused && !row_focused) {
    lv_obj_set_style_text_color(row->title, lv_color_hex(COLOUR_TEXT_3), 0);
    lv_obj_set_style_text_color(row->detail, lv_color_hex(COLOUR_TEXT_4), 0);
  }
}

static void render_recording_row(struct row_widgets *row, const struct ui_scheduled *entry) {
  char day[UI_LONG_TEXT];
  char span[UI_TEXT];
  char detail[UI_LONG_TEXT * 2];
  char end[UI_LONG_TEXT];
  const struct ui_series_rule *folder = find_series(folder_uuid);
  const int episode = folder && !folder->words;
  ui_guide_format_day(entry->start, now_seconds(), 1, day, sizeof day);
  ui_guide_format_span(entry->start, entry->stop, clock_24_hour, span, sizeof span);
  lv_label_set_text(row->title, episode ? entry->subtitle[0] ? entry->subtitle : day : entry->title);
  if (episode && !entry->subtitle[0]) snprintf(detail, sizeof detail, "%s", span);
  else snprintf(detail, sizeof detail, "%s · %s", day, span);
  add_padding_summary(detail, sizeof detail, entry->start_early, entry->finish_late);
  add_by_time(detail, sizeof detail, entry);
  lv_label_set_text(row->detail, detail);
  if (entry->recording_now) snprintf(end, sizeof end, "Recording · %s", entry->channel);
  else if (entry->clash_skipped) snprintf(end, sizeof end, "Skipped for a clash · %s", entry->channel);
  else snprintf(end, sizeof end, "%s", entry->channel);
  lv_label_set_text(row->end, end);
  if (entry->clash_skipped) {
    lv_obj_set_style_text_color(row->end, lv_color_hex(COLOUR_WARNING), 0);
  }
  place_end(row, END_WIDTH);
  show_airing_progress(row, entry);
  show(row->dot, entry->recording_now);
}

static void render_reminder_row(struct row_widgets *row, const struct ui_reminder *reminder) {
  char detail[UI_LONG_TEXT * 2];
  char end[UI_LONG_TEXT];
  lv_label_set_text(row->title, reminder->title);
  describe_reminder(reminder, detail, sizeof detail);
  lv_label_set_text(row->detail, detail);
  snprintf(end, sizeof end, "Reminder · %s", reminder->channel);
  lv_label_set_text(row->end, end);
  place_end(row, END_WIDTH);
}

static void describe_reminder(const struct ui_reminder *reminder, char *out, size_t size) {
  char day[UI_LONG_TEXT];
  char span[UI_TEXT];
  ui_guide_format_day(reminder->start, now_seconds(), 1, day, sizeof day);
  ui_guide_format_span(reminder->start, reminder->stop, clock_24_hour, span, sizeof span);
  snprintf(out, size, "%s · %s", day, span);
}

static void show_airing_progress(struct row_widgets *row, const struct ui_scheduled *entry) {
  const int64_t length = entry->stop - entry->start;
  if (!entry->recording_now || length <= 0) return;
  const int64_t elapsed = now_seconds() - entry->start;
  const int64_t percent = elapsed * 100 / length;
  lv_bar_set_value(row->progress, percent < 2 ? 2 : percent > 100 ? 100 : (int32_t)percent,
    LV_ANIM_OFF);
  show(row->progress, 1);
}

static void render_series_row(struct row_widgets *row, const struct ui_series_rule *rule) {
  char detail[UI_LONG_TEXT * 2];
  char end[UI_TEXT];
  lv_label_set_text(row->title, rule->title[0] ? rule->title : "Series recording");
  snprintf(detail, sizeof detail, "%s · %s", rule->watch ? UI_WATCHLIST_NAME : "Series",
    rule_channel(rule));
  add_padding_summary(detail, sizeof detail, rule->start_early, rule->finish_late);
  lv_label_set_text(row->detail, detail);
  const int skipped = skipped_episodes(rule->uuid);
  if (rule->paused) snprintf(end, sizeof end, "Paused");
  else if (skipped) snprintf(end, sizeof end, "%d skipped for a clash", skipped);
  else if (rule->upcoming) snprintf(end, sizeof end, "%d coming up", rule->upcoming);
  else snprintf(end, sizeof end, "Not in the Guide yet");
  lv_label_set_text(row->end, end);
  if (skipped && !rule->paused) {
    lv_obj_set_style_text_color(row->end, lv_color_hex(COLOUR_WARNING), 0);
  }
  place_end(row, rule->upcoming ? END_WIDTH - CHEVRON_RESERVE : END_WIDTH);
  show(row->dot, series_recording_now(rule->uuid));
  show(row->chevron, rule->upcoming > 0);
}

static void place_end(struct row_widgets *row, int width) {
  lv_obj_set_width(row->end, width);
  lv_obj_align(row->end, LV_ALIGN_TOP_LEFT, TEXT_X + LINE_WIDTH - END_WIDTH, NOW_TOP);
}

static void render_heading(void) {
  const struct ui_series_rule *rule = folder_uuid[0] ? find_series(folder_uuid) : NULL;
  show(heading, rule != NULL || priority_open);
  if (rule) ui_breadcrumb_set(heading, "Scheduled", rule->title);
  if (priority_open) ui_breadcrumb_set(heading, "Scheduled", "Recording priority");
}

static void render_sheet(void) {
  if (sheet_kind == SHEET_NONE) {
    show(sheet.backdrop, 0);
    return;
  }
  char title[UI_LONG_TEXT * 2] = "";
  char detail[UI_LONG_TEXT * 3] = "";
  const char *note = "";
  char when[UI_LONG_TEXT];
  const struct ui_scheduled *entry = find_recording(sheet_uuid);
  const struct ui_series_rule *rule = find_series(sheet_uuid);
  const struct ui_reminder *reminder = find_reminder(sheet_uuid);
  if (sheet_kind == SHEET_REMINDER && reminder) {
    snprintf(title, sizeof title, "Cancel this reminder?");
    describe_reminder(reminder, when, sizeof when);
    snprintf(detail, sizeof detail, "%s · %s · %s", reminder->title, when, reminder->channel);
  }
  if (entry) describe_when(entry, 1, when, sizeof when);
  if (sheet_kind == SHEET_RECORDING && entry) {
    snprintf(title, sizeof title, "%s", entry->title);
    snprintf(detail, sizeof detail, "%s · %s", when, entry->channel);
  }
  if (sheet_kind == SHEET_CANCEL && entry) {
    snprintf(title, sizeof title, "Cancel this recording?");
    snprintf(detail, sizeof detail, "%s · %s · %s", entry->title, when, entry->channel);
  }
  if (sheet_kind == SHEET_SKIP && entry) {
    snprintf(title, sizeof title, "Skip this episode?");
    snprintf(detail, sizeof detail, "%s · %s", entry->title, when);
    note = "The rest of the series is still recorded";
  }
  if (sheet_kind == SHEET_CLASHED && entry) {
    snprintf(title, sizeof title, "Skipped for a clash");
    snprintf(detail, sizeof detail, "%s · %s · %s", entry->title, when, entry->channel);
    note = "Other recordings use every tuner at this time";
  }
  if (sheet_kind == SHEET_STOP && entry) {
    snprintf(title, sizeof title, "End recording?");
    snprintf(detail, sizeof detail, "%s · %s", entry->title, entry->channel);
    note = "The part already recorded is kept";
  }
  if (sheet_kind == SHEET_SERIES && rule) {
    snprintf(title, sizeof title, "%s", rule->title);
    describe_series(rule, detail, sizeof detail);
  }
  if (sheet_kind == SHEET_SERIES_OPTIONS && rule) {
    snprintf(title, sizeof title, "%s", rule->title[0] ? rule->title : "Series recording");
    describe_series(rule, detail, sizeof detail);
  }
  if (sheet_kind == SHEET_CANCEL_SERIES && rule) {
    snprintf(title, sizeof title, "Cancel this series?");
    snprintf(detail, sizeof detail, "%s · %s", rule->title,
      rule->channel[0] ? rule->channel : "Any channel");
    note = "No more episodes are recorded. Recorded ones are kept.";
  }
  lv_label_set_text(sheet.title, title);
  lv_label_set_text(sheet.detail, detail);
  lv_label_set_text(sheet.note, note);
  lv_obj_set_style_margin_bottom(sheet.detail, note[0] ? 0 : ui_px(10), 0);
  show(sheet.note, note[0] != 0);
  for (int i = 0; i < SHEET_ROWS; i++) {
    show(sheet.rows[i], i < sheet_count);
    show(sheet.values[i], 0);
    if (i < sheet_count) style_choice(i, i == sheet_selected, sheet_choices[i]);
  }
  show(sheet.hints, sheet_kind == SHEET_SERIES_OPTIONS);
  if (sheet_kind == SHEET_SERIES_OPTIONS) render_options();
  show(sheet.backdrop, 1);
  lv_obj_move_foreground(sheet.backdrop);
}

static void style_choice(int slot, int choice_focused, enum choice picked) {
  lv_label_set_text(sheet.labels[slot], choice_names[picked]);
  const int destructive = picked == CHOICE_CANCEL_RECORDING || picked == CHOICE_SKIP_EPISODE ||
    picked == CHOICE_STOP_RECORDING || picked == CHOICE_ASK_CANCEL_SERIES ||
    picked == CHOICE_CANCEL_SERIES || picked == CHOICE_CANCEL_REMINDER ||
    picked == CHOICE_ASK_CANCEL_RECORDING || picked == CHOICE_ASK_STOP_RECORDING;
  const uint32_t resting = destructive ? COLOUR_RECORD : COLOUR_TEXT_1;
  lv_obj_set_style_bg_color(sheet.rows[slot],
    lv_color_hex(choice_focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
  lv_obj_set_style_text_color(sheet.labels[slot],
    lv_color_hex(choice_focused ? COLOUR_ON_PRIMARY : resting), 0);
}

static void move_selection(int delta) {
  selected = ui_step_row(selected, item_count, delta);
  ui_row_pool_glide(&row_pool);
}

static void page_selection(int step) {
  const struct ui_page_spot spot = ui_page_turn((struct ui_page_spot){selected, top}, item_count,
    VISIBLE_ROWS, step);
  selected = spot.row;
  top = spot.top;
  ui_row_pool_glide(&row_pool);
}

static const struct ui_series_rule *focused_series_row(void) {
  if (!item_count || folder_uuid[0]) return NULL;
  const struct item *item = &items[selected];
  return item->series && !item->reminder ? &series[item->index] : NULL;
}

static void toggle_series_paused(void) {
  struct ui_series_rule *rule = (struct ui_series_rule *)focused_series_row();
  request(rule->paused ? UI_SCHEDULE_RESUME_SERIES : UI_SCHEDULE_PAUSE_SERIES, rule->uuid);
  rule->paused = !rule->paused;
}

static int focused_series_folder(void) {
  if (!item_count || !items[selected].series || items[selected].reminder) return 0;
  return series[items[selected].index].upcoming > 0;
}

static void activate(int options) {
  if (!item_count) return;
  const struct item *item = &items[selected];
  if (item->reminder) {
    static const enum choice reminder_choices[] = {CHOICE_KEEP_REMINDER, CHOICE_CANCEL_REMINDER};
    char key[KEY_TEXT];
    item_key(item, key, sizeof key);
    open_sheet(SHEET_REMINDER, key, reminder_choices, 2);
    return;
  }
  if (!item->series) {
    open_recording_sheet(&recordings[item->index]);
    return;
  }
  const struct ui_series_rule *rule = &series[item->index];
  if (!options && rule->upcoming) {
    open_folder(rule);
    return;
  }
  enum choice choices[3];
  int count = 0;
  if (rule->upcoming) choices[count++] = CHOICE_SHOW_EPISODES;
  choices[count++] = CHOICE_SERIES_OPTIONS;
  choices[count++] = CHOICE_ASK_CANCEL_SERIES;
  open_sheet(SHEET_SERIES, rule->uuid, choices, count);
}

static void open_folder(const struct ui_series_rule *rule) {
  snprintf(folder_uuid, sizeof folder_uuid, "%s", rule->uuid);
  selected = 0;
  top = 0;
  rebuild();
}

static void close_folder(void) {
  char parent[UI_TEXT];
  snprintf(parent, sizeof parent, "%s", folder_uuid);
  folder_uuid[0] = 0;
  top = 0;
  rebuild();
  restore_selection(parent);
}

static void open_recording_sheet(const struct ui_scheduled *entry) {
  const int in_series = entry->series[0] && find_series(entry->series);
  if (entry->recording_now && !in_series) {
    static const enum choice recording[] = {CHOICE_EXTRA_TIME, CHOICE_ASK_STOP_RECORDING};
    open_sheet(SHEET_RECORDING, entry->uuid, recording, 2);
    return;
  }
  if (entry->recording_now) {
    static const enum choice stop[] = {CHOICE_KEEP_RECORDING, CHOICE_STOP_RECORDING};
    open_sheet(SHEET_STOP, entry->uuid, stop, 2);
    return;
  }
  enum choice choices[SHEET_ROWS];
  int count = 0;
  const int clash = clash_of(entry) != NULL;
  if (entry->clash_skipped) {
    if (clash) choices[count++] = CHOICE_CLASH;
    choices[count++] = in_series ? CHOICE_ASK_CANCEL_SERIES : CHOICE_CANCEL_RECORDING;
    open_sheet(SHEET_CLASHED, entry->uuid, choices, count);
    return;
  }
  if (!in_series) {
    choices[count++] = CHOICE_EXTRA_TIME;
    if (clash) choices[count++] = CHOICE_CLASH;
    choices[count++] = CHOICE_ASK_CANCEL_RECORDING;
    open_sheet(SHEET_RECORDING, entry->uuid, choices, count);
    return;
  }
  choices[count++] = CHOICE_KEEP_EPISODE;
  choices[count++] = CHOICE_SKIP_EPISODE;
  choices[count++] = CHOICE_ASK_CANCEL_SERIES;
  if (clash) choices[count++] = CHOICE_CLASH;
  open_sheet(SHEET_SKIP, entry->uuid, choices, count);
}

static void open_sheet(enum sheet_kind kind, const char *uuid, const enum choice *choices,
  int count) {
  sheet_kind = kind;
  snprintf(sheet_uuid, sizeof sheet_uuid, "%s", uuid);
  sheet_count = count > SHEET_ROWS ? SHEET_ROWS : count;
  memcpy(sheet_choices, choices, sizeof choices[0] * (size_t)sheet_count);
  sheet_selected = 0;
}

void ui_scheduled_close_sheet(void) {
  close_sheet();
}

static void close_sheet(void) {
  sheet_kind = SHEET_NONE;
  if (sheet.backdrop) show(sheet.backdrop, 0);
}

static int sheet_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) close_sheet();
  if (key == UI_KEY_UP) sheet_selected = ui_step_row(sheet_selected, sheet_count, -1);
  if (key == UI_KEY_DOWN) sheet_selected = ui_step_row(sheet_selected, sheet_count, 1);
  if (key == UI_KEY_OK) choose(sheet_choices[sheet_selected]);
  render();
  return 1;
}

static void choose(enum choice picked) {
  char uuid[KEY_TEXT];
  snprintf(uuid, sizeof uuid, "%s", sheet_uuid);
  const struct ui_scheduled *entry = find_recording(uuid);
  const struct ui_reminder *reminder = find_reminder(uuid);
  close_sheet();
  if (picked == CHOICE_CANCEL_REMINDER && reminder) {
    const struct ui_reminder cancelled = *reminder;
    ui_request_reminder(UI_REMINDER_CANCEL, &cancelled);
  }
  if (picked == CHOICE_CANCEL_RECORDING || picked == CHOICE_SKIP_EPISODE) {
    request(UI_SCHEDULE_CANCEL, uuid);
  }
  if (picked == CHOICE_STOP_RECORDING) request(UI_SCHEDULE_STOP, uuid);
  if (picked == CHOICE_CLASH && entry && clash_of(entry)) ui_clash_sheet_open(clash_of(entry));
  if (picked == CHOICE_EXTRA_TIME && entry) open_extra_time(entry);
  if (picked == CHOICE_ASK_CANCEL_RECORDING && entry) {
    static const enum choice confirm[] = {CHOICE_KEEP_RECORDING, CHOICE_CANCEL_RECORDING};
    open_sheet(SHEET_CANCEL, uuid, confirm, 2);
  }
  if (picked == CHOICE_ASK_STOP_RECORDING && entry) {
    static const enum choice confirm[] = {CHOICE_KEEP_RECORDING, CHOICE_STOP_RECORDING};
    open_sheet(SHEET_STOP, uuid, confirm, 2);
  }
  if (picked == CHOICE_CANCEL_SERIES) request(UI_SCHEDULE_CANCEL_SERIES, uuid);
  if (picked == CHOICE_SHOW_EPISODES && find_series(uuid)) open_folder(find_series(uuid));
  if (picked == CHOICE_SERIES_OPTIONS && find_series(uuid)) open_series_options(find_series(uuid));
  if (picked == CHOICE_ASK_CANCEL_SERIES) {
    static const enum choice confirm[] = {CHOICE_KEEP_SERIES, CHOICE_CANCEL_SERIES};
    open_sheet(SHEET_CANCEL_SERIES, entry ? entry->series : uuid, confirm, 2);
  }
}

static void request(enum ui_schedule_action action, const char *uuid) {
  if (schedule_handler) schedule_handler(action, uuid);
}

static const struct ui_scheduled *find_recording(const char *uuid) {
  if (!uuid[0]) return NULL;
  for (int i = 0; i < recording_count; i++) {
    if (!strcmp(recordings[i].uuid, uuid)) return &recordings[i];
  }
  return NULL;
}

static const struct ui_series_rule *find_series(const char *uuid) {
  if (!uuid[0]) return NULL;
  for (int i = 0; i < series_count; i++) if (!strcmp(series[i].uuid, uuid)) return &series[i];
  return NULL;
}

static int series_recording_now(const char *uuid) {
  for (int i = 0; i < recording_count; i++) {
    if (recordings[i].recording_now && !strcmp(recordings[i].series, uuid)) return 1;
  }
  return 0;
}

static void describe_when(const struct ui_scheduled *entry, int with_day, char *out, size_t size) {
  char span[UI_TEXT];
  char day[UI_TEXT];
  if (entry->recording_now) {
    ui_guide_format_time(entry->stop, clock_24_hour, 0, span, sizeof span);
    snprintf(out, size, "Recording now · until %s", span);
    return;
  }
  ui_guide_format_span(entry->start, entry->stop, clock_24_hour, span, sizeof span);
  if (!with_day) {
    snprintf(out, size, "%s", span);
    return;
  }
  ui_guide_format_day(entry->start, now_seconds(), 1, day, sizeof day);
  snprintf(out, size, "%s · %s", day, span);
}

static void describe_series(const struct ui_series_rule *rule, char *out, size_t size) {
  const char *channel = rule_channel(rule);
  const char *kind = rule->watch ? UI_WATCHLIST_NAME : "Series";
  if (rule->paused) {
    snprintf(out, size, "%s · %s · paused", kind, channel);
    return;
  }
  if (!rule->upcoming) {
    snprintf(out, size, "%s · %s · not in the Guide yet", kind, channel);
    return;
  }
  snprintf(out, size, "%s · %s · %d %s coming up", kind, channel, rule->upcoming,
    plural(rule->upcoming, "episode", "episodes"));
}

static const char *plural(int count, const char *one, const char *many) {
  return count == 1 ? one : many;
}

static int64_t now_seconds(void) {
  return clock_now ? clock_now : (int64_t)time(NULL);
}

static void show(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static void single_line(lv_obj_t *label, const lv_font_t *font, int width) {
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(label, width, lv_font_get_line_height(font));
}

static void open_priority(void) {
  priority_open = 1;
  lifted = NOT_LIFTED;
  selected = 0;
  top = 0;
  rebuild();
}

static void close_priority(void) {
  if (lifted != NOT_LIFTED) cancel_lift();
  priority_open = 0;
  selected = 0;
  top = 0;
  rebuild();
}

static void rebuild_priority(void) {
  for (int i = 0; i < priority_count && item_count < ITEM_LIMIT; i++) {
    if (!strcmp(priority_order[i], UI_PRIORITY_ONE_OFFS)) {
      items[item_count++] = (struct item){.one_offs = 1};
      continue;
    }
    const struct ui_series_rule *rule = find_series(priority_order[i]);
    if (rule) items[item_count++] = (struct item){.series = 1, .index = (int)(rule - series)};
  }
  if (selected >= item_count) selected = item_count ? item_count - 1 : 0;
}

static int priority_handle_key(enum ui_key key) {
  if (lifted != NOT_LIFTED) {
    if (key == UI_KEY_UP) shift_item(-1);
    if (key == UI_KEY_DOWN) shift_item(1);
    if (key == UI_KEY_OK || key == UI_KEY_GREEN) drop_item();
    if (key == UI_KEY_BACK || key == UI_KEY_LEFT) cancel_lift();
    if (key == UI_KEY_GREEN) close_priority();
    render();
    return 1;
  }
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT || key == UI_KEY_GREEN) close_priority();
  if (key == UI_KEY_UP) move_selection(-1);
  if (key == UI_KEY_DOWN) move_selection(1);
  if (ui_page_step(key)) page_selection(ui_page_step(key));
  if (key == UI_KEY_OK && item_count > 1) lift_item();
  render();
  return 1;
}

static void lift_item(void) {
  lifted = selected;
  memcpy(lift_start_order, priority_order, sizeof priority_order[0] * (size_t)priority_count);
}

static void drop_item(void) {
  lifted = NOT_LIFTED;
  sync_priority_from_items();
  save_priority();
}

static void cancel_lift(void) {
  char key[KEY_TEXT];
  item_key(&items[lifted], key, sizeof key);
  memcpy(priority_order, lift_start_order, sizeof priority_order[0] * (size_t)priority_count);
  lifted = NOT_LIFTED;
  rebuild();
  restore_selection(key);
}

static void shift_item(int delta) {
  const int next = lifted + delta;
  if (next < 0 || next >= item_count) return;
  const struct item held = items[lifted];
  items[lifted] = items[next];
  items[next] = held;
  lifted = next;
  selected = next;
  ui_row_pool_glide(&row_pool);
}

static void save_priority(void) {
  if (priority_handler) priority_handler((const char (*)[UI_TEXT])priority_order, priority_count);
}

static int sync_priority_from_items(void) {
  char order[ORDER_LIMIT][UI_TEXT];
  int count = 0;
  for (int i = 0; i < item_count && count < ORDER_LIMIT; i++) {
    item_key(&items[i], order[count++], UI_TEXT);
  }
  memcpy(priority_order, order, sizeof order[0] * (size_t)count);
  priority_count = count;
  return count;
}

static int can_reorder(void) {
  return series_count > 0 && priority_count > 1 && !folder_uuid[0];
}

static void render_priority_row(struct row_widgets *row, const struct item *item) {
  char detail[UI_LONG_TEXT * 2];
  if (item->one_offs) {
    lv_label_set_text(row->title, "One-off recordings");
    snprintf(detail, sizeof detail, "Shows recorded once from the Guide");
  } else {
    const struct ui_series_rule *rule = &series[item->index];
    lv_label_set_text(row->title, rule->title[0] ? rule->title : "Series recording");
    snprintf(detail, sizeof detail, "Series · %s", rule->channel[0] ? rule->channel : "Any channel");
  }
  lv_label_set_text(row->detail, detail);
  lv_label_set_text(row->end, "");
  show(row->grip, 1);
}

static void style_lift(struct row_widgets *row, int at) {
  const int lifting = priority_open && lifted != NOT_LIFTED;
  const int this_lifted = lifting && at == lifted;
  lv_obj_set_style_opa(row->box, lifting && !this_lifted ? MUTED_OPA : LV_OPA_COVER, 0);
  lv_obj_set_style_outline_width(row->box, this_lifted ? LIFT_OUTLINE : 0, 0);
  lv_obj_set_style_shadow_width(row->box, this_lifted ? LIFT_SHADOW : 0, 0);
  if (this_lifted) lv_obj_move_foreground(row->box);
}

static void render_hints(void) {
  lv_obj_clean(hint_bar);
  show(hint_bar, (focused || page_focused) && sheet_kind == SHEET_NONE);
  if (priority_open && lifted != NOT_LIFTED) {
    ui_glyph_hint(hint_bar, UI_GLYPH_UP, UI_GLYPH_DOWN, "Move");
    ui_key_hint(hint_bar, "OK", "Drop");
    ui_key_hint(hint_bar, "Back", "Cancel");
    return;
  }
  if (priority_open) {
    ui_key_hint(hint_bar, "OK", "Move");
    ui_colour_hint(hint_bar, COLOUR_KEY_GREEN, "Done");
    ui_text(hint_bar, ui_fonts.meta, COLOUR_TEXT_3, "Higher ones record first in a clash");
    ui_page_hint(hint_bar, item_count, VISIBLE_ROWS);
    return;
  }
  const int row_focused = focused && item_count;
  const struct ui_series_rule *rule = row_focused ? focused_series_row() : NULL;
  if (rule) ui_colour_hint(hint_bar, COLOUR_RECORD, rule->paused ? "Resume series" : "Pause series");
  if (row_focused && can_reorder()) ui_colour_hint(hint_bar, COLOUR_KEY_GREEN, "Reorder");
  if (at_list_root()) ui_colour_hint(hint_bar, COLOUR_KEY_YELLOW, UI_WATCHLIST_NAME);
  if (!row_focused) return;
  ui_key_hint(hint_bar, "Info", "Options");
  ui_page_hint(hint_bar, item_count, VISIBLE_ROWS);
}

static int at_list_root(void) {
  return !folder_uuid[0] && !priority_open;
}

static void build_typing_page(void) {
  typing_page = lv_obj_create(view);
  lv_obj_remove_style_all(typing_page);
  lv_obj_set_size(typing_page, CONTENT_WIDTH, PANEL_HEIGHT);
  lv_obj_remove_flag(typing_page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *title = ui_text(typing_page, ui_fonts.title, COLOUR_TEXT_1, UI_WATCHLIST_NAME);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, ui_px(4), TYPING_TITLE_Y);
  typing_keyboard = ui_keyboard_create(typing_page);
  lv_obj_set_pos(typing_keyboard, ROW_INSET, TYPING_KEYBOARD_Y);
  lv_obj_t *hints = ui_hint_bar(typing_page, HINT_WIDTH, FOOTER_Y);
  ui_wayfinding_hints(hints, "Scheduled", 1);
  ui_voice_input_hint(hints);
  lv_obj_add_flag(typing_page, LV_OBJ_FLAG_HIDDEN);
}

static void show_typing(void) {
  show(typing_page, typing && !ui_watch_words_listing());
  show(row_pool.holder, !typing);
  if (!typing) return;
  show(heading, 0);
  show(empty_label, 0);
  show(clash_label, 0);
  show(hint_bar, 0);
}

static int typing_handle_key(enum ui_key key) {
  if (ui_watch_words_showing()) {
    words_handle_key(key);
    return 1;
  }
  const enum ui_keyboard_result result = ui_keyboard_handle_key(key);
  if (result == UI_KEYBOARD_DONE) {
    if (!ui_watch_words_open(ui_keyboard_text())) ui_show_refusal(WATCH_WORDS_UNKNOWN_TEXT);
  } else if (result != UI_KEYBOARD_EDITING) ui_scheduled_stop_typing();
  return 1;
}

static void words_handle_key(enum ui_key key) {
  const enum ui_watch_words_answer answer = ui_watch_words_handle_key(key);
  show_typing();
  if (answer != UI_WATCH_WORDS_ADD) return;
  if (watch_words_handler) {
    watch_words_handler(ui_watch_words_text(), ui_watch_words_descriptions());
  }
  ui_scheduled_stop_typing();
}

void ui_scheduled_stop_typing(void) {
  ui_watch_words_close();
  typing = 0;
  ui_keyboard_wipe();
  render();
}

static void open_series_options(const struct ui_series_rule *rule) {
  options = (struct ui_recording_rules){rule->start_early, rule->finish_late, rule->keep,
    rule->channels, rule->record_repeats};
  options_changed = 0;
  option_count = rule->watch ? OPTION_ROWS : SERIES_OPTION_ROWS;
  open_sheet(SHEET_SERIES_OPTIONS, rule->uuid, (const enum choice[]){CHOICE_SERIES_OPTIONS,
    CHOICE_SERIES_OPTIONS, CHOICE_SERIES_OPTIONS, CHOICE_SERIES_OPTIONS, CHOICE_SERIES_OPTIONS},
    option_count);
}

static void close_series_options(void) {
  char uuid[KEY_TEXT];
  snprintf(uuid, sizeof uuid, "%s", sheet_uuid);
  close_sheet();
  if (options_changed && series_rules_handler) series_rules_handler(uuid, &options);
}

static int options_handle_key(enum ui_key key) {
  if (key == UI_KEY_UP) sheet_selected = ui_step_row(sheet_selected, option_count, -1);
  if (key == UI_KEY_DOWN) sheet_selected = ui_step_row(sheet_selected, option_count, 1);
  if (key == UI_KEY_RIGHT) change_option(1);
  if (key == UI_KEY_LEFT) change_option(-1);
  if (key == UI_KEY_OK || key == UI_KEY_BACK) close_series_options();
  render();
  return 1;
}

static void change_option(int step) {
  if (sheet_selected == OPTION_START_EARLY) {
    options.start_early = recording_rules_step(RECORDING_RULE_START_EARLY, options.start_early,
      step);
  }
  if (sheet_selected == OPTION_FINISH_LATE) {
    options.finish_late = recording_rules_step(RECORDING_RULE_FINISH_LATE, options.finish_late,
      step);
  }
  if (sheet_selected == OPTION_KEEP) options.keep = step_keep(options.keep, step);
  if (sheet_selected == OPTION_SKIP_RECORDED) options.record_repeats = !options.record_repeats;
  if (sheet_selected == OPTION_CHANNELS) {
    options.channels = (options.channels + step + RECORDING_CHANNELS_COUNT) %
      RECORDING_CHANNELS_COUNT;
  }
  options_changed = 1;
}

static int step_keep(int keep, int step) {
  const int last = recording_rules_choice(RECORDING_RULE_KEEP,
    recording_rules_choice_count(RECORDING_RULE_KEEP) - 1);
  if (keep == UI_KEEP_DEFAULT) {
    return step > 0 ? recording_rules_choice(RECORDING_RULE_KEEP, 0) : last;
  }
  if (step > 0 && keep >= last) return UI_KEEP_DEFAULT;
  if (step < 0 && keep <= 0) return UI_KEEP_DEFAULT;
  return recording_rules_step(RECORDING_RULE_KEEP, keep, step);
}

static void render_options(void) {
  for (int i = 0; i < option_count; i++) {
    char value[UI_LONG_TEXT];
    char shown[UI_LONG_TEXT + 16];
    option_value(i, value, sizeof value);
    snprintf(shown, sizeof shown, "\xe2\x80\xb9  %s  \xe2\x80\xba", value);
    lv_label_set_text(sheet.labels[i], option_names[i]);
    lv_label_set_text(sheet.values[i], shown);
    show(sheet.values[i], 1);
    const int row_focused = i == sheet_selected;
    lv_obj_set_style_bg_color(sheet.rows[i],
      lv_color_hex(row_focused ? COLOUR_PRIMARY : COLOUR_SURFACE_3), 0);
    const uint32_t text = row_focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1;
    lv_obj_set_style_text_color(sheet.labels[i], lv_color_hex(text), 0);
    lv_obj_set_style_text_color(sheet.values[i], lv_color_hex(text), 0);
  }
}

static void option_value(int row, char *out, size_t size) {
  if (row == OPTION_START_EARLY) {
    ui_minutes_text(options.start_early, out, size);
    return;
  }
  if (row == OPTION_FINISH_LATE) {
    ui_minutes_text(options.finish_late, out, size);
    return;
  }
  if (row == OPTION_SKIP_RECORDED) {
    snprintf(out, size, "%s", options.record_repeats ? "Off" : "On");
    return;
  }
  if (row == OPTION_CHANNELS) {
    snprintf(out, size, "%s", ui_channels_text(options.channels));
    return;
  }
  if (options.keep != UI_KEEP_DEFAULT) {
    ui_keep_text(options.keep, out, size);
    return;
  }
  char fallback[UI_TEXT];
  ui_keep_text(ui_recording_rules_defaults()->keep, fallback, sizeof fallback);
  snprintf(out, size, "Default: %s", fallback);
}

static void open_extra_time(const struct ui_scheduled *entry) {
  snprintf(extra_time_uuid, sizeof extra_time_uuid, "%s", entry->uuid);
  const struct ui_extra_time_request extra_time = {
    .detail = entry->title,
    .confirm = "Save",
    .started = entry->recording_now,
    .values = {.start_early = entry->start_early, .finish_late = entry->finish_late},
    .done = save_extra_time,
  };
  ui_extra_time_open(&extra_time);
}

static void save_extra_time(const struct ui_recording_rules *values) {
  const struct ui_scheduled *entry = find_recording(extra_time_uuid);
  if (!entry) return;
  struct ui_recording_rules padding = *values;
  if (entry->recording_now) padding.start_early = entry->start_early;
  const int changed = padding.start_early != entry->start_early ||
    padding.finish_late != entry->finish_late;
  if (changed && padding_handler) padding_handler(entry->uuid, &padding);
}

static const char *rule_channel(const struct ui_series_rule *rule) {
  if (rule->watch && rule->channels == RECORDING_CHANNELS_HD) return "HD channels";
  if (rule->watch && rule->channels == RECORDING_CHANNELS_SD) return "SD channels";
  return rule->channel[0] ? rule->channel : "Any channel";
}

static void add_padding_summary(char *text, size_t size, int start_early, int finish_late) {
  char summary[UI_TEXT];
  recording_rules_padding_summary(start_early, finish_late, summary, sizeof summary);
  const size_t used = strlen(text);
  if (summary[0] && used < size) snprintf(text + used, size - used, " · %s", summary);
}

static void add_by_time(char *text, size_t size, const struct ui_scheduled *entry) {
  const size_t used = strlen(text);
  const int has_extra_time = entry->start_early > 0 || entry->finish_late > 0;
  if (entry->by_time && !has_extra_time) snprintf(text + used, size - used, " · By time");
}

static void clash_note(char *out, size_t size) {
  out[0] = 0;
  if (!clash_count) return;
  char day[UI_TEXT];
  char time_text[UI_TEXT];
  char skipped[UI_LONG_TEXT];
  ui_guide_format_day(clashes[0].start, now_seconds(), 0, day, sizeof day);
  ui_guide_format_time(clashes[0].start, clock_24_hour, 0, time_text, sizeof time_text);
  ui_clash_skipped_names(&clashes[0], skipped, sizeof skipped);
  snprintf(out, size, "Clash on %s at %s · %s skipped", day, time_text,
    skipped[0] ? skipped : "nothing");
  if (clash_count < 2) return;
  const size_t used = strlen(out);
  snprintf(out + used, size - used, " · %d more", clash_count - 1);
}

static const struct ui_clash *clash_of(const struct ui_scheduled *entry) {
  return entry->clash > 0 && entry->clash <= clash_count ? &clashes[entry->clash - 1] : NULL;
}

static int skipped_episodes(const char *series_uuid) {
  int count = 0;
  for (int i = 0; i < recording_count; i++) {
    count += recordings[i].clash_skipped && !strcmp(recordings[i].series, series_uuid);
  }
  return count;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_catch_up_rules.h"
#include "watch_words.h"
#include "ui_guide_internal.h"
#include "ui_wrap_rules.h"

#define CHANNEL_LOCK_SIZE ui_px(16)
#define CHANNEL_LOCK_ROOM ui_px(22)
#define CHANNEL_WIDTH ui_px(168)
#define GRID_X (ROW_INSET + CHANNEL_WIDTH + ui_px(8))
#define GRID_WIDTH (CONTENT_WIDTH - ROW_INSET - GRID_X + CELL_GAP / 2)
#define GUIDE_HEIGHT RECORDINGS_PANEL_HEIGHT
#define ROWS_Y ui_px(40)
#define GUIDE_ROW_HEIGHT ui_px(56)
#define GUIDE_ROW_GAP ui_px(6)
#define VISIBLE_ROWS 6
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define ROWS_HEIGHT (VISIBLE_ROWS * (GUIDE_ROW_HEIGHT + GUIDE_ROW_GAP) - GUIDE_ROW_GAP)
#define SUMMARY_Y (ROWS_Y + ROWS_HEIGHT + ui_px(31))
#define CELLS_PER_ROW 26
#define CELL_SLOTS (CELLS_PER_ROW * 2 + 1)
#define CELL_GAP ui_px(4)
#define CELL_PAD ui_px(14)
#define DOT_SIZE RECORD_DOT_SIZE
#define DOT_GAP RECORD_DOT_GAP
#define MIN_LABEL_WIDTH ui_px(40)
#define CHANNEL_TEXT_X ui_px(64)
#define ICON_BOX_WIDTH ui_px(64)
#define ICON_BOX_HEIGHT ui_px(36)
#define LOGO_X (CHANNEL_TEXT_X - ui_px(4))
#define WINDOW_SECONDS 7200
#define STEP_SECONDS 1800
#define DAY_SECONDS 86400
#define MARKERS (WINDOW_SECONDS / STEP_SECONDS)
#define MARK_LIMIT 512
#define ICON_LIMIT 64
#define CLOCK_SET_AFTER 1577836800
#define MIN_FOCUS_SECONDS 120
#define PENDING_LIMIT 8
#define PAST_SURFACE 0x10171e
#define PAST_TEXT 0x6b7682
#define PAST_FOCUS_BORDER ui_px(2)
#define PLACEHOLDER_SURFACE 0x0e151b
#define PLACEHOLDER_TITLE "No information"
#define FOOTER_Y (GUIDE_HEIGHT - ui_px(26))
#define TONIGHT_HOUR 19
#define NO_HISTORY_NOTE "Programmes show here after they air"
#define PROGRESS_HEIGHT ui_px(4)
#define PROGRESS_INSET ui_px(7)
#define PROGRESS_RANGE 1000
#define MIN_PROGRESS_WIDTH ui_px(24)
#define MIN_CELL_WIDTH ui_px(32)
#define EARLIER_NOTE "No earlier programmes yet"
#define PAST_SHARE_PERCENT 80

enum cell_kind { CELL_PROGRAMME, CELL_EMPTY };

struct row_view {
  lv_obj_t *box;
  lv_obj_t *channel;
  lv_obj_t *number;
  lv_obj_t *name;
  lv_obj_t *icon;
  lv_obj_t *lock;
  lv_obj_t *cells[CELL_SLOTS];
};

struct pending_action {
  enum ui_guide_action action;
  uint32_t event_id;
  int channel_number;
  int64_t start;
  int64_t stop;
  char title[UI_LONG_TEXT];
  struct ui_recording_rules padding;
  int padded;
};

struct grid_place {
  int row;
  int top;
  int64_t window;
  int64_t cursor;
};

struct cell_spec {
  int64_t start;
  int64_t stop;
  const char *title;
  enum cell_kind kind;
  int focused;
  int marked;
  int past;
  int recording;
};

static lv_obj_t *panel;
static lv_obj_t *details_layer;
static lv_obj_t *grid;
static lv_obj_t *loading;
static lv_obj_t *day_label;
static lv_obj_t *markers[MARKERS];
static lv_obj_t *summary_title;
static lv_obj_t *summary_detail;
static lv_obj_t *summary_line;
static lv_obj_t *summary_chip;
static lv_obj_t *summary_about;
static lv_obj_t *key_hints;
static lv_obj_t *channel_hint;
static lv_obj_t *past_hint;
static lv_obj_t *tonight_hint;
static struct row_view rows[ROW_SLOTS];
static struct ui_row_pool row_pool;
static const struct ui_guide *guide;
static const struct ui_guide *source_guide;
static struct ui_guide filtered_guide;
static struct ui_guide_mark marks[MARK_LIMIT];
static int mark_count;
static struct ui_channel_icon icons[ICON_LIMIT];
static lv_image_dsc_t icon_images[ICON_LIMIT];
static int icon_count;
static ui_guide_action_fn action_handler;
static ui_record_fn record_handler;
static struct ui_recording_rules chosen_padding;
static int padding_chosen;
static enum ui_guide_action extra_time_action;
static uint32_t extra_time_event;
static ui_programme_fn programme_handler;
static uint32_t requested_event;
static int64_t now;
static int clock_24_hour;
static int focused;
static int sheet_open;
static int focus_row;
static int top_row;
static int focus_event = -1;
static int64_t cursor_time;
static int64_t window_start;
static int64_t last_stop;
static int64_t followed_window;
static int history_note_shown;
static struct pending_action pending[PENDING_LIMIT];
static int pending_count;
static struct grid_place live_return;
static int opened_from_live;
static void (*reopen_results)(void);
static int moved_this_visit;
static int channel_focused;
static int channel_open;
static struct grid_place channel_return;

static int header_y(void);
static void build_header(void);
static void build_details_layer(lv_obj_t *screen);
static void build_rows(void);
static lv_obj_t *build_box(lv_obj_t *parent, uint32_t colour, int radius);
static lv_obj_t *build_cell(lv_obj_t *parent);
static int visible_rows(void);
static int radio_room(void);
static void place_for_radio_tabs(void);
static void build_loading(void);
static void build_key_hints(void);
static void render(void);
static void render_loading(void);
static void render_header(void);
static void render_rows(void);
static void render_channel(struct row_view *view, int channel);
static void render_cells(struct row_view *view, int channel, int row_focused);
static int place_gap(struct row_view *view, int used, int64_t start, int64_t stop);
static int title_fits(const struct cell_spec *spec, int label_width);
static int placeholder_title_width(void);
static void render_key_hints(void);
static void place_cell(lv_obj_t *cell, const struct cell_spec *spec);
static lv_obj_t *build_progress(lv_obj_t *cell);
static void render_progress(lv_obj_t *progress, const struct cell_spec *spec, int airing,
  int width);
static int programme_progress(const struct cell_spec *spec);
static void render_summary(void);
static int ready(void);
static int clock_ready(void);
static int nothing_listed(void);
static int64_t now_window(void);
static int64_t oldest_window(void);
static int64_t oldest_aired_start(void);
static int has_history(void);
static int show_history_note(void);
static int64_t latest_window(void);
static int64_t floor_step(int64_t moment);
static int x_of(int64_t moment);
static void ensure_window(void);
static int handle_grid_key(enum ui_key key);
static int handle_channel_cell_key(enum ui_key key);
static int handle_channel_list_key(enum ui_key key);
static void open_channel_list(void);
static void close_channel_list(void);
static void leave_channel_list(void);
static void render_channel_list(void);
static int channel_list_first(void);
static int channel_list_count(void);
static void move_channel_list(int delta);
static void change_listed_channel(int step);
static void jump_channel_list_day(int step);
static int first_event_from_day(int day);
static void render_channel_summary(void);
static int at_left_edge(void);
static int at_now_edge(void);
static int has_visible_previous(void);
static int has_previous(void);
static void move_horizontal(int direction);
static void step_left(void);
static void step_right(void);
static void move_rows(int delta);
static void keep_focus_row_visible(void);
static int on_now_event(int channel);
static void return_to_grid_place(void);
static void jump_days(int days);
static void jump_to_now(void);
static void jump_to_tonight(void);
static void show_earlier(void);
static int in_past(void);
static int at_tonight(void);
static int64_t tonight_window(void);
static void return_to_now(void);
static void open_past_window(void);
static int64_t past_window(void);
static int64_t round_step(int64_t moment);
static int last_finished_event(int channel);
static int64_t sliver_seconds(void);
static void refocus(void);
static void focus_previous(void);
static int previous_hidden_at_now(void);
static void show_now_window(void);
static void focus_next(void);
static int is_sliver(int index);
static int skip_slivers(int channel, int index);
static int starts_in_window(int index);
static int event_end(int channel);
static int first_ending_after(int channel, int64_t moment);
static int event_for_cursor(int channel);
static void apply_guide(void);
static const struct ui_guide *filter_guide(const struct ui_guide *source);
static int nearest_row(int number);
static void sort_by_favourite_rank(struct ui_guide *sorted);
static int channel_index_of_number(int number);
static int all_channels_hidden(void);
static const struct ui_guide_event *event_at(int index);
static const char *text_at(uint32_t offset);
static struct ui_guide_mark *mark_of(uint32_t event_id);
static const struct ui_guide_channel *source_channel_of(int number);
static const char *source_text_at(uint32_t offset);
static void fill_live_show(struct ui_live_show *out, const struct ui_guide_event *event);
static void fill_next_show(struct ui_live_show *out, const struct ui_guide_event *event);
static enum ui_guide_action local_action_of(enum ui_guide_action action);
static int compare_marks(const void *a, const void *b);
static void single_line(lv_obj_t *label);
static void build_summary_line(void);
static void set_text(lv_obj_t *label, const char *text);
static void set_background(lv_obj_t *object, uint32_t colour);
static void set_text_colour(lv_obj_t *object, uint32_t colour);
static void set_border(lv_obj_t *object, int width);
static void set_box(lv_obj_t *object, int x, int width);
static void set_left(lv_obj_t *object, int x);
static void show(lv_obj_t *object, int visible);
static const lv_image_dsc_t *icon_of(int number);
static void request_programme_details(const struct ui_guide_event *event, int channel_number);
static void handle_choice(enum ui_guide_choice choice);
static void open_sheet(int keep_choice);
static void describe_start_over(enum ui_start_over offer, char *out, size_t size);
static void start_over_focused(void);
static void find_focused(void);
static void close_sheet(void);
static void dismiss_sheet(void);
static void request(enum ui_guide_action action);
static void open_extra_time(enum ui_guide_action action);
static void record_with_extra_time(const struct ui_recording_rules *values);
static void send_action(enum ui_guide_action action, uint32_t event_id);
static void request_reminder(enum ui_reminder_action action);
static void apply_local_mark(enum ui_guide_action action, uint32_t event_id);
static void toggle_recording(void);
static void cancel_focused(void);
static int handle_confirm_key(enum ui_key key);
static void close_stale_confirm(void);
static int hold_until_live(enum ui_guide_action action, const struct ui_guide_event *event);
static void reapply_pending_marks(void);
static void send_pending(void);
static void send_held(const struct pending_action *held, uint32_t event_id);
static const struct ui_guide_event *event_of_pending(const struct pending_action *held);
static const struct ui_guide_event *source_event_of(uint32_t event_id);
static void watch_focused(void);

lv_obj_t *ui_guide_create(lv_obj_t *screen) {
  panel = ui_panel(screen);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  grid = lv_obj_create(panel);
  lv_obj_remove_style_all(grid);
  lv_obj_set_pos(grid, 0, -RECORDINGS_RAISE);
  lv_obj_set_size(grid, CONTENT_WIDTH, GUIDE_HEIGHT);
  lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
  build_header();
  build_rows();
  summary_title = ui_text(grid, ui_fonts.section, COLOUR_TEXT_1, "");
  single_line(summary_title);
  lv_obj_set_width(summary_title, ROW_SPAN);
  lv_obj_set_pos(summary_title, ROW_INSET, SUMMARY_Y);
  build_summary_line();
  build_key_hints();
  build_loading();
  ui_guide_channel_create(panel);
  build_details_layer(screen);
  render();
  return panel;
}

int ui_guide_focused_number(void) {
  if (!guide || focus_row >= guide->channel_count) return -1;
  return guide->channels[focus_row].number;
}

int ui_guide_open_now(int channel_number) {
  if (!ready()) return 0;
  const int row = channel_index_of_number(channel_number);
  const int index = row < 0 ? -1 : on_now_event(row);
  if (index < 0) return 0;
  leave_channel_list();
  live_return = (struct grid_place){focus_row, top_row, window_start, cursor_time};
  opened_from_live = 1;
  focus_row = row;
  keep_focus_row_visible();
  jump_to_now();
  focus_event = index;
  open_sheet(0);
  return 1;
}

void ui_guide_show_tonight(void) {
  if (!ready()) return;
  ui_guide_close_details();
  leave_channel_list();
  jump_to_tonight();
  render();
}

int ui_guide_show_event(uint32_t event_id) {
  if (!ready()) return 0;
  for (int row = 0; row < guide->channel_count; row++) {
    for (int index = guide->channels[row].first_event; index < event_end(row); index++) {
      const struct ui_guide_event *event = &guide->events[index];
      if (event->id != event_id || event->stop <= now) continue;
      ui_guide_close_details();
      leave_channel_list();
      moved_this_visit = 0;
      focus_row = row;
      keep_focus_row_visible();
      if (event->start <= now) {
        jump_to_now();
      } else {
        const int64_t latest = latest_window();
        window_start = floor_step(event->start) < latest ? floor_step(event->start) : latest;
        cursor_time = event->start;
      }
      focus_event = index;
      render();
      open_sheet(0);
      return 1;
    }
  }
  return 0;
}

void ui_guide_close_to_results(void (*reopen)(void)) {
  reopen_results = sheet_open ? reopen : NULL;
  ui_guide_sheet_set_back_hint(reopen_results ? "Results" : NULL);
}

void ui_guide_close_details(void) {
  ui_guide_confirm_hide();
  if (sheet_open) close_sheet();
}

int ui_guide_handle_key(enum ui_key key) {
  if (ui_guide_catch_up_showing()) {
    if (key == UI_KEY_BACK || key == UI_KEY_LEFT || key == UI_KEY_OK) ui_guide_catch_up_hide();
    return 1;
  }
  if (key == UI_KEY_EXIT && ui_guide_away_from_now()) {
    return_to_now();
    return 1;
  }
  if (ui_guide_confirm_open()) return handle_confirm_key(key);
  if (sheet_open && key == UI_KEY_RECORD) {
    toggle_recording();
    return 1;
  }
  if (sheet_open && (key == UI_KEY_BACK || key == UI_KEY_INFO)) {
    dismiss_sheet();
    return 1;
  }
  if (sheet_open && key == UI_KEY_LEFT && ui_guide_sheet_on_first_choice()) {
    const int opened_from_results = reopen_results != NULL;
    close_sheet();
    return !opened_from_results;
  }
  if (sheet_open && key != UI_KEY_GUIDE) {
    handle_choice(ui_guide_sheet_handle_key(key));
    return 1;
  }
  if (sheet_open) close_sheet();
  if (!ready()) return key != UI_KEY_LEFT && key != UI_KEY_BACK;
  if (channel_open) {
    handle_channel_list_key(key);
    render();
    return 1;
  }
  const int64_t window_before = window_start;
  const int handled = handle_grid_key(key);
  if (window_start != window_before) moved_this_visit = window_start != now_window();
  render();
  return handled;
}

int ui_guide_away_from_now(void) {
  return ready() && !channel_open && !ui_guide_catch_up_showing() &&
    window_start != now_window();
}

void ui_guide_end_visit(void) {
  ui_guide_catch_up_hide();
  moved_this_visit = 0;
}

int ui_guide_details_open(void) {
  return sheet_open;
}

int ui_guide_takes_page_keys(void) {
  return ready() && !sheet_open && !channel_open && !ui_guide_confirm_open();
}

int ui_guide_channel_open(void) {
  return channel_open;
}

int ui_guide_summary_shown(void) {
  return !lv_obj_has_flag(summary_title, LV_OBJ_FLAG_HIDDEN);
}

void ui_guide_focus(int focus) {
  if (focus == focused) return;
  if (!focus) ui_guide_close_details();
  if (!focus && channel_open) close_channel_list();
  channel_focused = 0;
  history_note_shown = 0;
  focused = focus;
  if (focus && ui_guide_away_from_now() && (in_past() || !moved_this_visit)) jump_to_now();
  render();
}

void ui_guide_set_clock(int64_t moment, int use_24_hour) {
  const int was_ready = clock_ready();
  const int minute_changed = moment / 60 != now / 60;
  const int format_changed = use_24_hour != clock_24_hour;
  now = moment;
  clock_24_hour = use_24_hour;
  if (!minute_changed && !format_changed && was_ready == clock_ready()) return;
  if (!sheet_open) render();
}

void ui_set_guide(const struct ui_guide *fresh) {
  source_guide = fresh;
  apply_guide();
}

int ui_guide_at_top(void) {
  return focus_row == 0 && !channel_open && !sheet_open && !ui_guide_confirm_open();
}

static int radio_room(void) {
  return ui_guide_radio() ? RADIO_TABS_ROOM : 0;
}

static int visible_rows(void) {
  return ui_guide_radio() ? VISIBLE_ROWS - 1 : VISIBLE_ROWS;
}

static void place_for_radio_tabs(void) {
  if (!grid) return;
  const int room = radio_room();
  lv_obj_set_y(day_label, header_y() + room);
  for (int i = 0; i < MARKERS; i++) lv_obj_set_y(markers[i], header_y() + room);
  ui_row_pool_place(&row_pool, 0, ROWS_Y + room, CONTENT_WIDTH, visible_rows());
  lv_obj_set_y(loading, room);
}

const struct ui_guide *ui_guide_source(void) {
  return source_guide;
}

void ui_guide_refilter(void) {
  place_for_radio_tabs();
  apply_guide();
}

static void apply_guide(void) {
  const struct ui_guide_event *previous = event_at(focus_event);
  const uint32_t previous_id = previous ? previous->id : 0;
  const int stays_first = !focus_row && !focused && ui_first_channels_arriving();
  const int previous_number = guide && focus_row < guide->channel_count && !stays_first
    ? guide->channels[focus_row].number : -1;
  if (source_guide && source_guide->live) send_pending();
  guide = filter_guide(source_guide);
  focus_event = -1;
  last_stop = 0;
  if (!guide || guide->channel_count == 0) {
    ui_guide_confirm_hide();
    leave_channel_list();
    if (sheet_open) close_sheet();
    render();
    return;
  }
  for (int i = 0; i < guide->event_count; i++) {
    if (guide->events[i].stop > last_stop) last_stop = guide->events[i].stop;
  }
  focus_row = nearest_row(previous_number);
  keep_focus_row_visible();
  refocus();
  const struct ui_guide_channel *channel = &guide->channels[focus_row];
  for (int i = 0; previous_id && i < channel->event_count; i++) {
    if (guide->events[channel->first_event + i].id == previous_id) {
      focus_event = channel->first_event + i;
    }
  }
  close_stale_confirm();
  if (sheet_open && !event_at(focus_event)) close_sheet();
  if (sheet_open) open_sheet(1);
  else render();
}

void ui_set_guide_marks(const struct ui_guide_mark *fresh, int count) {
  mark_count = count > MARK_LIMIT ? MARK_LIMIT : count;
  memcpy(marks, fresh, sizeof marks[0] * (size_t)mark_count);
  qsort(marks, (size_t)mark_count, sizeof marks[0], compare_marks);
  reapply_pending_marks();
  close_stale_confirm();
  if (sheet_open) open_sheet(1);
  else render();
  ui_recording_marks_changed();
}

void ui_set_guide_handler(ui_guide_action_fn handler) {
  action_handler = handler;
}

void ui_set_record_handler(ui_record_fn handler) {
  record_handler = handler;
}

void ui_set_channel_icons(const struct ui_channel_icon *fresh, int count) {
  icon_count = count > ICON_LIMIT ? ICON_LIMIT : count;
  for (int i = 0; i < icon_count; i++) {
    icons[i] = fresh[i];
    ui_describe_argb(&icon_images[i], fresh[i].pixels, fresh[i].width, fresh[i].height);
  }
  if (!sheet_open) render();
}

void ui_guide_logos_changed(void) {
  if (sheet_open) open_sheet(1);
  else if (guide) render();
}

void ui_set_programme_handler(ui_programme_fn handler) {
  programme_handler = handler;
  requested_event = 0;
}

void ui_set_programme_details(const struct ui_programme_details *details) {
  ui_guide_sheet_set_details(details);
  ui_live_info_set_details(details);
}

int ui_guide_request_live_details(int channel_number, uint32_t event_id) {
  const struct ui_guide_channel *channel = source_channel_of(channel_number);
  if (!programme_handler || !channel || !event_id) return 0;
  const struct ui_guide_event *events = source_guide->events + channel->first_event;
  for (int i = 0; i < channel->event_count; i++) {
    const struct ui_guide_event *event = &events[i];
    if (event->id != event_id) continue;
    if (event->id == requested_event) return 1;
    requested_event = event->id;
    programme_handler(event->id, channel_number, event->start, event->stop,
      source_text_at(event->title));
    return 1;
  }
  return 0;
}

void ui_guide_forget_programme_request(void) {
  requested_event = 0;
}

static int header_y(void) {
  return RECORDINGS_RAISE - ui_capital_top(ui_fonts.meta);
}

static void build_header(void) {
  day_label = ui_text(grid, ui_fonts.meta, COLOUR_TEXT_1, "");
  single_line(day_label);
  lv_obj_set_width(day_label, CHANNEL_WIDTH - ui_px(8));
  lv_obj_set_pos(day_label, ROW_INSET + ui_px(4), header_y());
  for (int i = 0; i < MARKERS; i++) {
    markers[i] = ui_text(grid, ui_fonts.meta, COLOUR_TEXT_2, "");
    lv_obj_set_pos(markers[i], GRID_X + i * GRID_WIDTH / MARKERS + ui_px(4), header_y());
  }
}

static void build_details_layer(lv_obj_t *screen) {
  details_layer = ui_panel(screen);
  lv_obj_add_flag(details_layer, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  ui_guide_sheet_create(details_layer);
  ui_guide_confirm_create(screen);
}

static void build_rows(void) {
  ui_row_pool_create(&row_pool, grid, VISIBLE_ROWS, GUIDE_ROW_HEIGHT, GUIDE_ROW_GAP);
  ui_row_pool_place(&row_pool, 0, ROWS_Y, CONTENT_WIDTH, VISIBLE_ROWS);
  for (int i = 0; i < ROW_SLOTS; i++) {
    struct row_view *view = &rows[i];
    view->box = lv_obj_create(row_pool.holder);
    lv_obj_remove_style_all(view->box);
    lv_obj_set_size(view->box, CONTENT_WIDTH, GUIDE_ROW_HEIGHT);
    lv_obj_set_pos(view->box, 0, ui_row_pool_slot_y(&row_pool, i));
    lv_obj_remove_flag(view->box, LV_OBJ_FLAG_SCROLLABLE);
    view->channel = build_box(view->box, COLOUR_SURFACE_1, ROW_RADIUS);
    lv_obj_set_size(view->channel, CHANNEL_WIDTH, GUIDE_ROW_HEIGHT);
    lv_obj_set_x(view->channel, ROW_INSET);
    view->number = ui_text(view->channel, ui_fonts.section, COLOUR_PRIMARY, "");
    lv_obj_align(view->number, LV_ALIGN_LEFT_MID, ui_px(14), 0);
    view->name = ui_text(view->channel, ui_fonts.meta, COLOUR_TEXT_2, "");
    single_line(view->name);
    lv_obj_set_width(view->name, CHANNEL_WIDTH - CHANNEL_TEXT_X - ui_px(10));
    lv_obj_align(view->name, LV_ALIGN_LEFT_MID, CHANNEL_TEXT_X, 0);
    view->icon = lv_image_create(view->channel);
    lv_obj_set_size(view->icon, ICON_BOX_WIDTH, ICON_BOX_HEIGHT);
    lv_image_set_inner_align(view->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_align(view->icon, LV_ALIGN_LEFT_MID, ui_px(10), 0);
    lv_obj_add_flag(view->icon, LV_OBJ_FLAG_HIDDEN);
    view->lock = ui_glyph_create(view->channel, CHANNEL_LOCK_SIZE);
    lv_obj_set_style_text_color(view->lock, lv_color_hex(COLOUR_TEXT_2), 0);
    lv_obj_align(view->lock, LV_ALIGN_RIGHT_MID, -ui_px(10), 0);
    for (int j = 0; j < CELL_SLOTS; j++) view->cells[j] = build_cell(view->box);
  }
}

static lv_obj_t *build_box(lv_obj_t *parent, uint32_t colour, int radius) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_style_bg_color(box, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, radius, 0);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  return box;
}

static lv_obj_t *build_cell(lv_obj_t *parent) {
  lv_obj_t *cell = build_box(parent, COLOUR_SURFACE_1, ROW_RADIUS);
  lv_obj_set_size(cell, 0, GUIDE_ROW_HEIGHT);
  lv_obj_t *title = ui_text(cell, ui_fonts.body, COLOUR_TEXT_1, "");
  single_line(title);
  lv_obj_t *dot = build_box(cell, COLOUR_RECORD, LV_RADIUS_CIRCLE);
  lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
  lv_obj_align(dot, LV_ALIGN_LEFT_MID, CELL_PAD, 0);
  build_progress(cell);
  lv_obj_add_flag(cell, LV_OBJ_FLAG_HIDDEN);
  return cell;
}

static void build_loading(void) {
  loading = ui_empty_text_create(panel);
}

static void build_key_hints(void) {
  key_hints = ui_hint_bar(grid, CONTENT_WIDTH - ui_px(16), FOOTER_Y);
  channel_hint = ui_key_hint(key_hints, "OK", "Channel guide");
  past_hint = ui_colour_hint(key_hints, COLOUR_RECORD, "Past");
  tonight_hint = ui_colour_hint(key_hints, COLOUR_KEY_GREEN, "Tonight");
  ui_glyph_hint(key_hints, UI_GLYPH_REWIND, UI_GLYPH_FAST_FORWARD, "Day");
  ui_key_hint(key_hints, "Text", "Search");
  ui_channel_page_hint(key_hints);
}

static void render(void) {
  const int is_ready = ready();
  show(grid, is_ready && !sheet_open && !channel_open);
  show(loading, !is_ready);
  if (!is_ready || !channel_open || sheet_open) ui_guide_channel_hide();
  if (!is_ready) {
    render_loading();
    return;
  }
  ui_channel_wait_hide(loading);
  if (channel_open) {
    render_channel_list();
    return;
  }
  ensure_window();
  render_key_hints();
  render_header();
  render_rows();
  render_summary();
}

static void render_key_hints(void) {
  show(channel_hint, focused && channel_focused);
  set_text(lv_obj_get_child(past_hint, 1), in_past() ? "Exit past" : "Past");
  set_text(lv_obj_get_child(tonight_hint, 1), at_tonight() ? "Now" : "Tonight");
}

void ui_guide_refresh_empty(void) {
  if (!ready()) render_loading();
}

int ui_guide_waits_for_channels(void) {
  return nothing_listed() && ui_status_latest()->no_tv_channels;
}

static int nothing_listed(void) {
  return !source_guide || !source_guide->channel_count;
}

static void render_loading(void) {
  if (ui_guide_waits_for_channels()) {
    ui_channel_wait_show(loading);
    return;
  }
  if (!clock_ready()) {
    ui_empty_text_set(loading, "Setting the clock",
      "The guide appears once the time is known");
    return;
  }
  if (!guide || nothing_listed()) {
    ui_empty_text_set(loading, "Loading the guide", "Loading programme information");
    return;
  }
  if (all_channels_hidden()) {
    ui_empty_text_set(loading, ui_hidden_channels_title(), ui_hidden_channels_hint());
  }
}

static void render_header(void) {
  char text[48];
  ui_guide_format_day(window_start, now, 0, text, sizeof text);
  set_text(day_label, text);
  for (int i = 0; i < MARKERS; i++) {
    ui_guide_format_time(window_start + (int64_t)i * STEP_SECONDS, clock_24_hour, 1, text,
      sizeof text);
    set_text(markers[i], text);
  }
}

static void render_rows(void) {
  ui_row_pool_show_list(&row_pool, top_row, guide->channel_count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    struct row_view *view = &rows[i];
    const int channel = ui_row_pool_index(&row_pool, i);
    const int visible = channel >= 0 && channel < guide->channel_count;
    show(view->box, visible);
    if (!visible) continue;
    render_channel(view, channel);
    render_cells(view, channel, channel == focus_row && !channel_focused);
  }
}

static void render_channel(struct row_view *view, int channel) {
  const struct ui_guide_channel *info = &guide->channels[channel];
  const lv_image_dsc_t *logo = ui_logo_of(info->number, UI_LOGO_GUIDE);
  const lv_image_dsc_t *icon = logo ? logo : icon_of(info->number);
  char number[16];
  snprintf(number, sizeof number, "%d", info->number);
  set_text(view->number, number);
  set_text(view->name, info->name);
  show(view->icon, icon != NULL);
  show(view->number, icon == NULL || logo != NULL);
  show(view->name, logo == NULL);
  set_left(view->icon, logo ? LOGO_X : ui_px(10));
  if (icon && lv_image_get_src(view->icon) != icon) lv_image_set_src(view->icon, icon);
  const int text_x = icon ? ICON_BOX_WIDTH + ui_px(18) : CHANNEL_TEXT_X;
  const int blocked = ui_channel_number_blocked(info->number);
  ui_glyph_set(view->lock, blocked ? UI_GLYPH_LOCK : UI_GLYPH_NONE, 0);
  const int name_width = CHANNEL_WIDTH - text_x - ui_px(10) - (blocked ? CHANNEL_LOCK_ROOM : 0);
  if (lv_obj_get_style_width(view->name, 0) != name_width) lv_obj_set_width(view->name, name_width);
  set_left(view->name, text_x);
  const int highlighted = focused && channel == focus_row;
  const int chosen = highlighted && channel_focused;
  set_background(view->channel, chosen ? COLOUR_PRIMARY
    : highlighted ? COLOUR_SURFACE_3 : COLOUR_SURFACE_1);
  set_text_colour(view->number, chosen ? COLOUR_ON_PRIMARY : COLOUR_PRIMARY);
  set_text_colour(view->name, chosen ? COLOUR_ON_PRIMARY : COLOUR_TEXT_2);
  set_text_colour(view->lock, chosen ? COLOUR_ON_PRIMARY : COLOUR_TEXT_2);
  lv_obj_set_style_image_recolor(view->icon, lv_color_hex(COLOUR_ON_PRIMARY), 0);
  lv_obj_set_style_image_recolor_opa(view->icon, chosen && logo ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

static void render_cells(struct row_view *view, int channel, int row_focused) {
  const int64_t window_end = window_start + WINDOW_SECONDS;
  const int end = event_end(channel);
  int used = 0;
  int programmes = 0;
  int64_t covered = window_start;
  int index = first_ending_after(channel, window_start);
  for (; index < end && programmes < CELLS_PER_ROW; index++) {
    const struct ui_guide_event *event = &guide->events[index];
    if (event->start >= window_end) break;
    if (event->start > covered) used = place_gap(view, used, covered, event->start);
    const struct ui_guide_mark *mark = mark_of(event->id);
    const struct cell_spec spec = {
      event->start, event->stop, text_at(event->title), CELL_PROGRAMME,
      focused && row_focused && index == focus_event, mark != NULL,
      event->stop <= now, mark && mark->state == UI_GUIDE_RECORDING,
    };
    place_cell(view->cells[used++], &spec);
    programmes++;
    if (event->stop > covered) covered = event->stop;
  }
  const int row_finished = index >= end || guide->events[index].start >= window_end;
  if (programmes == 0) {
    const struct cell_spec spec = {
      window_start, window_end, PLACEHOLDER_TITLE, CELL_EMPTY, focused && row_focused, 0, 0, 0,
    };
    place_cell(view->cells[used++], &spec);
  } else if (row_finished && covered < window_end) {
    used = place_gap(view, used, covered, window_end);
  }
  for (int i = used; i < CELL_SLOTS; i++) show(view->cells[i], 0);
}

static int place_gap(struct row_view *view, int used, int64_t start, int64_t stop) {
  const struct cell_spec spec = {start, stop, PLACEHOLDER_TITLE, CELL_EMPTY, 0, 0, 0, 0};
  place_cell(view->cells[used], &spec);
  return used + 1;
}

static void place_cell(lv_obj_t *cell, const struct cell_spec *spec) {
  const int left = x_of(spec->start) + CELL_GAP / 2;
  const int right = x_of(spec->stop) - CELL_GAP / 2;
  const int width = right - left;
  if (width < 2) {
    show(cell, 0);
    return;
  }
  show(cell, 1);
  set_box(cell, left, width);
  const int airing = spec->start <= now && now < spec->stop && spec->kind == CELL_PROGRAMME;
  const int placeholder = spec->kind == CELL_EMPTY && !spec->focused;
  const uint32_t background = placeholder ? PLACEHOLDER_SURFACE
    : spec->past ? (spec->focused ? COLOUR_SURFACE_2 : PAST_SURFACE)
    : spec->focused ? COLOUR_PRIMARY : airing ? COLOUR_SURFACE_2 : COLOUR_SURFACE_1;
  const uint32_t foreground = placeholder ? PAST_TEXT
    : spec->past ? (spec->focused ? COLOUR_TEXT_2 : PAST_TEXT)
    : spec->focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1;
  set_background(cell, background);
  set_border(cell, spec->past && spec->focused ? PAST_FOCUS_BORDER : 0);
  lv_obj_t *title = lv_obj_get_child(cell, 0);
  lv_obj_t *dot = lv_obj_get_child(cell, 1);
  const int dotted = spec->marked && !spec->past;
  const int dot_width = dotted ? DOT_SIZE + DOT_GAP : 0;
  const int label_width = width - CELL_PAD * 2 - dot_width;
  show(dot, dotted && width >= CELL_PAD + DOT_SIZE + ui_px(4));
  render_progress(lv_obj_get_child(cell, 2), spec, airing, width);
  const int titled = title_fits(spec, label_width);
  show(title, titled);
  if (!titled) return;
  set_text_colour(title, foreground);
  if (lv_obj_get_style_width(title, 0) != label_width) lv_obj_set_width(title, label_width);
  set_left(title, CELL_PAD + dot_width);
  set_text(title, spec->title);
}

static int title_fits(const struct cell_spec *spec, int label_width) {
  if (spec->kind == CELL_EMPTY) return label_width >= placeholder_title_width();
  return label_width >= MIN_LABEL_WIDTH;
}

static int placeholder_title_width(void) {
  static int width;
  if (width) return width;
  lv_point_t size;
  lv_text_get_size(&size, PLACEHOLDER_TITLE, ui_fonts.body, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  width = size.x;
  return width;
}

static lv_obj_t *build_progress(lv_obj_t *cell) {
  lv_obj_t *progress = lv_bar_create(cell);
  lv_obj_set_height(progress, PROGRESS_HEIGHT);
  lv_obj_align(progress, LV_ALIGN_BOTTOM_LEFT, CELL_PAD, -PROGRESS_INSET);
  lv_bar_set_range(progress, 0, PROGRESS_RANGE);
  lv_obj_set_style_bg_opa(progress, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_radius(progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_add_flag(progress, LV_OBJ_FLAG_HIDDEN);
  return progress;
}

static void render_progress(lv_obj_t *progress, const struct cell_spec *spec, int airing,
  int width) {
  const int bar_width = width - CELL_PAD * 2;
  const int visible = airing && bar_width >= MIN_PROGRESS_WIDTH;
  show(progress, visible);
  if (!visible) return;
  const uint32_t track = spec->focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_3;
  const uint32_t fill = spec->recording ? COLOUR_RECORD
    : spec->focused ? COLOUR_ON_PRIMARY : COLOUR_PRIMARY;
  lv_obj_set_style_bg_color(progress, lv_color_hex(track), LV_PART_MAIN);
  lv_obj_set_style_bg_color(progress, lv_color_hex(fill), LV_PART_INDICATOR);
  if (lv_obj_get_style_width(progress, 0) != bar_width) lv_obj_set_width(progress, bar_width);
  lv_bar_set_value(progress, programme_progress(spec), LV_ANIM_OFF);
}

static int programme_progress(const struct cell_spec *spec) {
  return (int)((now - spec->start) * PROGRESS_RANGE / (spec->stop - spec->start));
}

static void render_summary(void) {
  show(summary_title, focused);
  show(summary_line, focused);
  if (!focused) return;
  show(summary_detail, !channel_focused);
  if (channel_focused) {
    render_channel_summary();
    return;
  }
  const struct ui_guide_event *event = event_at(focus_event);
  const struct ui_guide_channel *channel = &guide->channels[focus_row];
  if (!event) {
    set_text(summary_title, channel->name);
    set_text(summary_detail, "No programme information");
    ui_rating_chip_set(summary_chip, UI_RATING_NONE);
    set_text(summary_about, "");
    return;
  }
  char span[48];
  char day[48];
  char detail[UI_LONG_TEXT * 2];
  ui_guide_format_span(event->start, event->stop, clock_24_hour, span, sizeof span);
  ui_guide_format_day(event->start, now, 0, day, sizeof day);
  const char *about = text_at(event->subtitle)[0] ? text_at(event->subtitle)
    : text_at(event->description);
  const enum ui_rating rating = ui_rating_checked(event->rating);
  snprintf(detail, sizeof detail, "%s %s · %s%s", day, span, channel->name,
    about[0] || rating ? " ·" : "");
  set_text(summary_title, text_at(event->title));
  set_text(summary_detail, detail);
  ui_rating_chip_set(summary_chip, rating);
  set_text(summary_about, about);
}

static void render_channel_summary(void) {
  const int end = event_end(focus_row);
  const int airing = on_now_event(focus_row);
  const int next = airing >= 0 ? airing + 1 : first_ending_after(focus_row, now);
  char text[UI_LONG_TEXT * 4] = "No programme information";
  int used = 0;
  if (airing >= 0) {
    used = snprintf(text, sizeof text, "Now: %s", text_at(guide->events[airing].title));
  }
  if (next < end && used < (int)sizeof text) {
    used += snprintf(text + used, sizeof text - (size_t)used, "%sNext: %s", used ? " · " : "",
      text_at(guide->events[next].title));
  }
  if (next + 1 < end && used < (int)sizeof text) {
    snprintf(text + used, sizeof text - (size_t)used, ", then %s",
      text_at(guide->events[next + 1].title));
  }
  set_text(summary_title, guide->channels[focus_row].name);
  ui_rating_chip_set(summary_chip, UI_RATING_NONE);
  set_text(summary_about, text);
}

static int ready(void) {
  return clock_ready() && guide && guide->channel_count > 0;
}

static int clock_ready(void) {
  return now >= CLOCK_SET_AFTER;
}

static int64_t now_window(void) {
  return floor_step(now);
}

static int64_t oldest_window(void) {
  const int64_t oldest = oldest_aired_start();
  return oldest < now ? floor_step(oldest) : now_window();
}

static int64_t oldest_aired_start(void) {
  const int64_t history_start = ui_guide_day_start(now, -1);
  int64_t oldest = now;
  for (int i = 0; i < guide->channel_count; i++) {
    const struct ui_guide_channel *channel = &guide->channels[i];
    if (!channel->event_count) continue;
    const struct ui_guide_event *first = &guide->events[channel->first_event];
    if (first->stop <= now && first->start < oldest) oldest = first->start;
  }
  return oldest < history_start ? history_start : oldest;
}

static int has_history(void) {
  return oldest_aired_start() < now;
}

static int show_history_note(void) {
  if (has_history() || history_note_shown) return 0;
  history_note_shown = 1;
  ui_show_message(NO_HISTORY_NOTE);
  return 1;
}

static int64_t latest_window(void) {
  const int64_t latest = floor_step(last_stop - STEP_SECONDS);
  return latest > now_window() ? latest : now_window();
}

static int64_t floor_step(int64_t moment) {
  return moment - moment % STEP_SECONDS;
}

static int x_of(int64_t moment) {
  if (moment < window_start) moment = window_start;
  if (moment > window_start + WINDOW_SECONDS) moment = window_start + WINDOW_SECONDS;
  return GRID_X + (int)((moment - window_start) * GRID_WIDTH / WINDOW_SECONDS);
}

static void ensure_window(void) {
  const int64_t current = now_window();
  const int following = !window_start || window_start == followed_window;
  followed_window = current;
  if (following && window_start < current) {
    window_start = current;
    if (cursor_time < now) cursor_time = now;
    refocus();
    return;
  }
  if (window_start >= oldest_window()) return;
  window_start = oldest_window();
  refocus();
}

static int handle_grid_key(enum ui_key key) {
  if (channel_focused) return handle_channel_cell_key(key);
  if (key == UI_KEY_BACK) return 0;
  if (key == UI_KEY_LEFT && (at_left_edge() || at_now_edge())) {
    channel_focused = 1;
    return 1;
  }
  if (key == UI_KEY_LEFT) move_horizontal(-1);
  if (key == UI_KEY_RIGHT) move_horizontal(1);
  if (key == UI_KEY_UP) move_rows(-1);
  if (key == UI_KEY_DOWN) move_rows(1);
  if (ui_page_step_channel_keys(key)) move_rows(ui_page_step_channel_keys(key) * visible_rows());
  if (key == UI_KEY_FAST_FORWARD) jump_days(1);
  if (key == UI_KEY_REWIND) jump_days(-1);
  if (key == UI_KEY_GUIDE) jump_to_now();
  if (key == UI_KEY_GREEN) jump_to_tonight();
  if (key == UI_KEY_RED) show_earlier();
  if ((key == UI_KEY_OK || key == UI_KEY_INFO) && event_at(focus_event)) open_sheet(0);
  if (key == UI_KEY_RECORD) toggle_recording();
  return 1;
}

static int handle_channel_cell_key(enum ui_key key) {
  if (key == UI_KEY_RECORD) return 1;
  if (key == UI_KEY_OK || key == UI_KEY_INFO) {
    open_channel_list();
    return 1;
  }
  const int page_rows = ui_page_step_channel_keys(key) * visible_rows();
  const int rows_moved = key == UI_KEY_UP ? -1 : key == UI_KEY_DOWN ? 1 : page_rows;
  if (rows_moved) {
    move_rows(rows_moved);
    return 1;
  }
  channel_focused = 0;
  if (key == UI_KEY_LEFT || key == UI_KEY_BACK) return 0;
  return key == UI_KEY_RIGHT ? 1 : handle_grid_key(key);
}

static void open_channel_list(void) {
  channel_return = (struct grid_place){.window = window_start, .cursor = cursor_time};
  channel_open = 1;
  focus_event = channel_list_first();
  ui_guide_channel_scroll_to(0);
}

static void close_channel_list(void) {
  leave_channel_list();
  window_start = channel_return.window;
  cursor_time = channel_return.cursor;
  keep_focus_row_visible();
  refocus();
  channel_focused = 1;
}

static void leave_channel_list(void) {
  channel_open = 0;
  channel_focused = 0;
}

static int handle_channel_list_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) close_channel_list();
  if (key == UI_KEY_GUIDE) {
    leave_channel_list();
    keep_focus_row_visible();
    jump_to_now();
  }
  if (key == UI_KEY_UP) move_channel_list(-1);
  if (key == UI_KEY_DOWN) move_channel_list(1);
  if (key == UI_KEY_REWIND) jump_channel_list_day(-1);
  if (key == UI_KEY_FAST_FORWARD) jump_channel_list_day(1);
  if (ui_page_step_channel_keys(key)) change_listed_channel(ui_page_step_channel_keys(key));
  if (key == UI_KEY_OK || key == UI_KEY_INFO) open_sheet(0);
  if (key == UI_KEY_RECORD) toggle_recording();
  return 1;
}

static void render_channel_list(void) {
  const int first = channel_list_first();
  const int count = channel_list_count();
  if (focus_event < first || focus_event >= first + count) focus_event = count ? first : -1;
  if (sheet_open) return;
  const struct ui_guide_channel_view view = {
    guide, focus_row, first, count, count ? focus_event : first, now, clock_24_hour, focused,
  };
  ui_guide_channel_show(&view);
}

static int channel_list_first(void) {
  return first_ending_after(focus_row, now);
}

static int channel_list_count(void) {
  return event_end(focus_row) - channel_list_first();
}

static void move_channel_list(int delta) {
  const int first = channel_list_first();
  if (!channel_list_count()) return;
  focus_event = first + ui_step_row(focus_event - first, channel_list_count(), delta);
  ui_guide_channel_glide();
}

static void change_listed_channel(int step) {
  focus_row = ui_wrap_row(focus_row, guide->channel_count, step);
  focus_event = channel_list_first();
  ui_guide_channel_scroll_to(0);
}

static void jump_channel_list_day(int step) {
  if (!channel_list_count()) return;
  const int64_t start = guide->events[focus_event].start;
  const int day = start > now ? ui_guide_days_between(now, start) : 0;
  const int wanted = first_event_from_day(day + step);
  if (wanted < 0) return;
  focus_event = wanted;
  ui_guide_channel_glide();
  ui_guide_channel_scroll_to(focus_event - channel_list_first());
}

static int first_event_from_day(int day) {
  const int first = channel_list_first();
  if (day <= 0) return first;
  for (int index = first; index < event_end(focus_row); index++) {
    if (ui_guide_days_between(now, guide->events[index].start) >= day) return index;
  }
  return -1;
}

static int at_left_edge(void) {
  return window_start <= oldest_window() && !has_previous();
}

static int at_now_edge(void) {
  return window_start == now_window() && !has_visible_previous();
}

static int has_visible_previous(void) {
  if (!event_at(focus_event)) return 0;
  return focus_event > skip_slivers(focus_row, first_ending_after(focus_row, window_start));
}

static int has_previous(void) {
  if (!event_at(focus_event)) return 0;
  return focus_event > guide->channels[focus_row].first_event &&
    guide->events[focus_event - 1].stop > oldest_window();
}

static void move_horizontal(int direction) {
  if (event_at(focus_event)) {
    if (direction < 0) step_left();
    else step_right();
    return;
  }
  const int64_t moved = window_start + direction * STEP_SECONDS;
  if (moved < oldest_window() || moved > latest_window()) return;
  window_start = moved;
  cursor_time = window_start;
  refocus();
}

static void step_left(void) {
  if (!has_previous()) {
    window_start -= STEP_SECONDS;
    if (window_start < oldest_window()) window_start = oldest_window();
    cursor_time = window_start;
    refocus();
    return;
  }
  if (previous_hidden_at_now()) {
    show_now_window();
    return;
  }
  focus_previous();
  while (is_sliver(focus_event) && has_previous() && !previous_hidden_at_now()) focus_previous();
  if (!in_past() && is_sliver(focus_event)) {
    focus_event = skip_slivers(focus_row, focus_event);
    show_now_window();
  }
}

static int previous_hidden_at_now(void) {
  return !in_past() && guide->events[focus_event - 1].stop <= now_window();
}

static void show_now_window(void) {
  window_start = now_window();
  const struct ui_guide_event *event = &guide->events[focus_event];
  cursor_time = event->start > window_start ? event->start : window_start;
}

static void focus_previous(void) {
  const int64_t earliest = in_past() ? oldest_window() : now_window();
  focus_event--;
  const struct ui_guide_event *event = &guide->events[focus_event];
  if (event->start < window_start) {
    window_start = floor_step(event->start);
    if (window_start < earliest) window_start = earliest;
  }
  cursor_time = event->start > window_start ? event->start : window_start;
}

static void step_right(void) {
  if (focus_event + 1 >= event_end(focus_row)) return;
  focus_next();
  while (is_sliver(focus_event) && focus_event + 1 < event_end(focus_row)) focus_next();
}

static void focus_next(void) {
  focus_event++;
  const struct ui_guide_event *event = &guide->events[focus_event];
  while (event->start > window_start + WINDOW_SECONDS - STEP_SECONDS ||
    focus_event - first_ending_after(focus_row, window_start) >= CELLS_PER_ROW) {
    window_start += STEP_SECONDS;
  }
  cursor_time = event->start > window_start ? event->start : window_start;
}

static void move_rows(int delta) {
  const int paging = delta >= visible_rows() || delta <= -visible_rows();
  int next = paging ? focus_row + delta : ui_wrap_row(focus_row, guide->channel_count, delta);
  if (next < 0) next = 0;
  if (next >= guide->channel_count) next = guide->channel_count - 1;
  if (next == focus_row) return;
  focus_row = next;
  ui_row_pool_glide(&row_pool);
  if (paging) top_row += delta;
  if (top_row > focus_row) top_row = focus_row;
  if (top_row + visible_rows() <= focus_row) top_row = focus_row - visible_rows() + 1;
  if (top_row > guide->channel_count - visible_rows()) {
    top_row = guide->channel_count - visible_rows();
  }
  if (top_row < 0) top_row = 0;
  refocus();
}

static void keep_focus_row_visible(void) {
  if (top_row > focus_row || top_row + visible_rows() <= focus_row) top_row = focus_row;
  if (top_row > guide->channel_count - visible_rows()) {
    top_row = guide->channel_count - visible_rows();
  }
  if (top_row < 0) top_row = 0;
}

static int on_now_event(int channel) {
  const int index = first_ending_after(channel, now);
  if (index >= event_end(channel) || guide->events[index].start > now) return -1;
  return index;
}

static void jump_days(int days) {
  int64_t moved = window_start + (int64_t)days * DAY_SECONDS;
  if (moved < oldest_window()) moved = oldest_window();
  if (moved > latest_window()) moved = latest_window();
  if (moved == window_start && days < 0) show_history_note();
  if (moved == window_start) return;
  cursor_time += moved - window_start;
  window_start = moved;
  if (cursor_time < window_start) cursor_time = window_start;
  refocus();
}

static void jump_to_now(void) {
  window_start = now_window();
  cursor_time = now;
  refocus();
}

static void jump_to_tonight(void) {
  const int64_t tonight = ui_guide_today_at(now, TONIGHT_HOUR);
  if (now >= tonight || at_tonight()) {
    jump_to_now();
    return;
  }
  window_start = tonight_window();
  cursor_time = window_start == floor_step(tonight) ? tonight : window_start;
  refocus();
}

static int64_t tonight_window(void) {
  const int64_t tonight = ui_guide_today_at(now, TONIGHT_HOUR);
  if (now >= tonight) return now_window();
  const int64_t start = floor_step(tonight);
  const int64_t latest = latest_window();
  return start < latest ? start : latest;
}

static int at_tonight(void) {
  return window_start != now_window() && window_start == tonight_window();
}

static void show_earlier(void) {
  if (in_past()) {
    jump_to_now();
    return;
  }
  if (!has_history()) {
    ui_show_message(EARLIER_NOTE);
    return;
  }
  open_past_window();
}

static int in_past(void) {
  return window_start < now_window();
}

static void return_to_now(void) {
  ui_guide_confirm_hide();
  leave_channel_list();
  if (sheet_open) close_sheet();
  jump_to_now();
  render();
}

static void open_past_window(void) {
  window_start = past_window();
  cursor_time = now;
  refocus();
  const int index = last_finished_event(focus_row);
  if (index < 0 || guide->events[index].stop <= window_start || is_sliver(index)) return;
  focus_event = index;
  const int64_t start = guide->events[index].start;
  cursor_time = start > window_start ? start : window_start;
}

static int64_t past_window(void) {
  const int64_t start = round_step(now - WINDOW_SECONDS * PAST_SHARE_PERCENT / 100);
  return start < oldest_window() ? oldest_window() : start;
}

static int64_t round_step(int64_t moment) {
  return floor_step(moment + STEP_SECONDS / 2);
}

static int last_finished_event(int channel) {
  const int64_t history_start = ui_guide_day_start(now, -1);
  const int first = guide->channels[channel].first_event;
  for (int index = first_ending_after(channel, now) - 1; index >= first; index--) {
    const struct ui_guide_event *event = &guide->events[index];
    if (event->stop <= history_start) return -1;
    if (event->stop - event->start >= sliver_seconds()) return index;
  }
  return -1;
}

static int64_t sliver_seconds(void) {
  return (int64_t)(MIN_CELL_WIDTH + CELL_GAP) * WINDOW_SECONDS / GRID_WIDTH + 1;
}

static void refocus(void) {
  if (!guide || guide->channel_count == 0) return;
  focus_event = skip_slivers(focus_row, event_for_cursor(focus_row));
}

static int is_sliver(int index) {
  const struct ui_guide_event *event = event_at(index);
  if (!event) return 0;
  return x_of(event->stop) - x_of(event->start) - CELL_GAP < MIN_CELL_WIDTH;
}

static int skip_slivers(int channel, int index) {
  int next = index;
  while (is_sliver(next) && next + 1 < event_end(channel) && starts_in_window(next + 1)) next++;
  return is_sliver(next) ? index : next;
}

static int starts_in_window(int index) {
  return guide->events[index].start < window_start + WINDOW_SECONDS;
}

static int event_end(int channel) {
  return guide->channels[channel].first_event + guide->channels[channel].event_count;
}

static int first_ending_after(int channel, int64_t moment) {
  int low = guide->channels[channel].first_event;
  int high = event_end(channel);
  while (low < high) {
    const int middle = low + (high - low) / 2;
    if (guide->events[middle].stop > moment) high = middle;
    else low = middle + 1;
  }
  return low;
}

static int event_for_cursor(int channel) {
  const int64_t window_end = window_start + WINDOW_SECONDS;
  const int64_t moment = cursor_time > window_start ? cursor_time : window_start;
  int index = first_ending_after(channel, moment);
  const int ending_soon = index + 1 < event_end(channel) &&
    guide->events[index].stop - moment < MIN_FOCUS_SECONDS &&
    guide->events[index + 1].start < window_end;
  if (ending_soon) index++;
  if (index < event_end(channel) && guide->events[index].start < window_end) return index;
  const int previous = index - 1;
  if (previous >= guide->channels[channel].first_event &&
    guide->events[previous].stop > window_start) return previous;
  return -1;
}

static const struct ui_guide *filter_guide(const struct ui_guide *source) {
  if (!source) return NULL;
  filtered_guide = *source;
  filtered_guide.channel_count = 0;
  for (int i = 0; i < source->channel_count; i++) {
    if (!ui_channel_number_shown(source->channels[i].number)) continue;
    filtered_guide.channels[filtered_guide.channel_count++] = source->channels[i];
  }
  if (ui_favourites_only_for(ui_guide_radio())) sort_by_favourite_rank(&filtered_guide);
  return &filtered_guide;
}

static void sort_by_favourite_rank(struct ui_guide *sorted) {
  for (int i = 1; i < sorted->channel_count; i++) {
    const struct ui_guide_channel moving = sorted->channels[i];
    const int rank = ui_favourite_number(moving.number);
    int at = i;
    while (at > 0 && ui_favourite_number(sorted->channels[at - 1].number) > rank) {
      sorted->channels[at] = sorted->channels[at - 1];
      at--;
    }
    sorted->channels[at] = moving;
  }
}

static int nearest_row(int number) {
  if (number < 0) return focus_row < guide->channel_count ? focus_row : 0;
  const int exact = channel_index_of_number(number);
  if (exact >= 0) return exact;
  for (int row = 0; row < guide->channel_count; row++) {
    if (guide->channels[row].number >= number) return row;
  }
  return guide->channel_count - 1;
}

static int channel_index_of_number(int number) {
  for (int i = 0; guide && i < guide->channel_count; i++) {
    if (guide->channels[i].number == number) return i;
  }
  return -1;
}

static int all_channels_hidden(void) {
  return source_guide && source_guide->channel_count > 0 && guide && guide->channel_count == 0;
}

static const struct ui_guide_event *event_at(int index) {
  if (!guide || index < 0 || index >= guide->event_count) return NULL;
  return &guide->events[index];
}

static const char *text_at(uint32_t offset) {
  return offset && offset < guide->text_size ? guide->text + offset : "";
}

static struct ui_guide_mark *mark_of(uint32_t event_id) {
  const struct ui_guide_mark key = {event_id, 0, 0};
  return bsearch(&key, marks, (size_t)mark_count, sizeof marks[0], compare_marks);
}

const struct ui_guide_mark *ui_guide_mark_for(uint32_t event_id) {
  return mark_of(event_id);
}

static int compare_marks(const void *a, const void *b) {
  const uint32_t left = ((const struct ui_guide_mark *)a)->event_id;
  const uint32_t right = ((const struct ui_guide_mark *)b)->event_id;
  return left < right ? -1 : left > right;
}

static void build_summary_line(void) {
  summary_line = lv_obj_create(grid);
  lv_obj_remove_style_all(summary_line);
  lv_obj_set_size(summary_line, ROW_SPAN, LV_SIZE_CONTENT);
  lv_obj_set_pos(summary_line, ROW_INSET, SUMMARY_Y + ui_px(34));
  lv_obj_set_flex_flow(summary_line, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(summary_line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(summary_line, ui_px(6), 0);
  lv_obj_remove_flag(summary_line, LV_OBJ_FLAG_SCROLLABLE);
  summary_detail = ui_text(summary_line, ui_fonts.meta, COLOUR_TEXT_2, "");
  single_line(summary_detail);
  summary_chip = ui_rating_chip_create(summary_line, 1);
  summary_about = ui_text(summary_line, ui_fonts.meta, COLOUR_TEXT_2, "");
  single_line(summary_about);
  lv_obj_set_flex_grow(summary_about, 1);
}

static void single_line(lv_obj_t *label) {
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(label, lv_font_get_line_height(lv_obj_get_style_text_font(label, 0)));
}

static void set_text(lv_obj_t *label, const char *text) {
  if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static void set_background(lv_obj_t *object, uint32_t colour) {
  const lv_color_t wanted = lv_color_hex(colour);
  if (!lv_color_eq(lv_obj_get_style_bg_color(object, 0), wanted)) {
    lv_obj_set_style_bg_color(object, wanted, 0);
  }
}

static void set_text_colour(lv_obj_t *object, uint32_t colour) {
  const lv_color_t wanted = lv_color_hex(colour);
  if (!lv_color_eq(lv_obj_get_style_text_color(object, 0), wanted)) {
    lv_obj_set_style_text_color(object, wanted, 0);
  }
}

static void set_border(lv_obj_t *object, int width) {
  if (lv_obj_get_style_border_width(object, 0) == width) return;
  lv_obj_set_style_border_width(object, width, 0);
  lv_obj_set_style_border_color(object, lv_color_hex(COLOUR_PRIMARY), 0);
}

static void set_box(lv_obj_t *object, int x, int width) {
  if (lv_obj_get_style_x(object, 0) != x) lv_obj_set_x(object, x);
  if (lv_obj_get_style_width(object, 0) != width) lv_obj_set_width(object, width);
}

static void set_left(lv_obj_t *object, int x) {
  if (lv_obj_get_style_x(object, 0) != x) lv_obj_align(object, LV_ALIGN_LEFT_MID, x, 0);
}

static void show(lv_obj_t *object, int visible) {
  if (visible == !lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return;
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static const lv_image_dsc_t *icon_of(int number) {
  for (int i = 0; i < icon_count; i++) if (icons[i].number == number) return &icon_images[i];
  return NULL;
}

void ui_guide_reminders_changed(void) {
  if (sheet_open) open_sheet(1);
}

static void handle_choice(enum ui_guide_choice choice) {
  if (choice == UI_GUIDE_CHOICE_FIND) find_focused();
  if (choice == UI_GUIDE_CHOICE_REMIND) request_reminder(UI_REMINDER_ADD);
  if (choice == UI_GUIDE_CHOICE_CANCEL_REMINDER) request_reminder(UI_REMINDER_CANCEL);
  if (choice == UI_GUIDE_CHOICE_START_OVER) start_over_focused();
  if (choice == UI_GUIDE_CHOICE_WATCH) watch_focused();
  if (choice == UI_GUIDE_CHOICE_RECORD) open_extra_time(UI_GUIDE_RECORD);
  if (choice == UI_GUIDE_CHOICE_RECORD_SERIES) open_extra_time(UI_GUIDE_RECORD_SERIES);
  if (choice == UI_GUIDE_CHOICE_CANCEL) cancel_focused();
  if (choice == UI_GUIDE_CHOICE_CANCEL_SERIES) request(UI_GUIDE_CANCEL_SERIES);
}

static void open_sheet(int keep_choice) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  const struct ui_guide_channel *channel = &guide->channels[focus_row];
  const struct ui_guide_mark *mark = mark_of(event->id);
  char span[48];
  char day[48];
  char length[24];
  char when[UI_LONG_TEXT];
  ui_guide_format_span(event->start, event->stop, clock_24_hour, span, sizeof span);
  ui_guide_format_day(event->start, now, 1, day, sizeof day);
  ui_guide_format_length(event->stop - event->start, length, sizeof length);
  snprintf(when, sizeof when, "%s %s · %s", day, span, length);
  const enum ui_start_over offer = ui_start_over_offer(channel->number, event->start, event->stop);
  char start_over_note[UI_LONG_TEXT];
  describe_start_over(offer, start_over_note, sizeof start_over_note);
  const struct ui_guide_sheet_view view = {
    .event_id = event->id,
    .channel_number = channel->number,
    .channel_name = channel->name,
    .title = text_at(event->title),
    .when = when,
    .rating = ui_rating_checked(event->rating),
    .advice = event->advice,
    .subtitle = text_at(event->subtitle),
    .description = text_at(event->description),
    .on_now = event->start <= now && now < event->stop,
    .aired = event->stop <= now,
    .mark_state = mark ? mark->state : 0,
    .series_mark = mark ? mark->series : 0,
    .is_one_off = (event->flags & UI_GUIDE_ONE_OFF) != 0,
    .reminder = ui_reminder_index(channel->number, event->start, text_at(event->title)) >= 0,
    .start_over = offer == UI_START_OVER_FROM_LIVE || offer == UI_START_OVER_FROM_RECORDING,
    .start_over_note = start_over_note,
    .catch_up = ui_channel_number_radio(channel->number) ? NULL : ui_catch_up_name(channel->name),
  };
  sheet_open = 1;
  show(grid, 0);
  ui_guide_channel_hide();
  ui_guide_sheet_show(&view, keep_choice);
  ui_programme_details_changed();
  if (!keep_choice) request_programme_details(event, channel->number);
}

static void describe_start_over(enum ui_start_over offer, char *out, size_t size) {
  out[0] = 0;
  if (offer == UI_START_OVER_OTHER_CHANNEL) {
    snprintf(out, size, "Start over works only on the channel you are watching.");
  }
  if (offer != UI_START_OVER_NOT_KEPT) return;
  const int64_t kept_since = ui_live_kept_since();
  if (!kept_since) {
    snprintf(out, size, "Start over is not available.");
    return;
  }
  char kept[24];
  ui_guide_format_time(kept_since, clock_24_hour, 0, kept, sizeof kept);
  snprintf(out, size, "Start over is not available. Rewind goes back to %s.", kept);
}

static void request_programme_details(const struct ui_guide_event *event, int channel_number) {
  if (!programme_handler) return;
  requested_event = event->id;
  programme_handler(event->id, channel_number, event->start, event->stop, text_at(event->title));
}

static void close_sheet(void) {
  ui_guide_catch_up_hide();
  ui_extra_time_close_for(record_with_extra_time);
  sheet_open = 0;
  reopen_results = NULL;
  ui_guide_sheet_set_back_hint(NULL);
  ui_guide_sheet_hide();
  ui_programme_details_changed();
  if (opened_from_live) return_to_grid_place();
  render();
}

static void dismiss_sheet(void) {
  void (*reopen)(void) = reopen_results;
  close_sheet();
  if (reopen) reopen();
}

static void return_to_grid_place(void) {
  opened_from_live = 0;
  if (!guide || guide->channel_count == 0) return;
  focus_row = live_return.row < guide->channel_count ? live_return.row : guide->channel_count - 1;
  top_row = live_return.top;
  keep_focus_row_visible();
  window_start = live_return.window;
  cursor_time = live_return.cursor;
  refocus();
}

static void request_reminder(enum ui_reminder_action action) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  if (action == UI_REMINDER_ADD && event->start <= now) {
    ui_show_refusal("That programme has started");
    return;
  }
  const struct ui_guide_channel *channel = &guide->channels[focus_row];
  struct ui_reminder reminder = {
    .start = event->start,
    .stop = event->stop,
    .channel_number = channel->number,
    .event_id = event->id,
  };
  snprintf(reminder.channel, sizeof reminder.channel, "%s", channel->name);
  snprintf(reminder.title, sizeof reminder.title, "%s", text_at(event->title));
  ui_request_reminder(action, &reminder);
  if (sheet_open) open_sheet(1);
}

static void request(enum ui_guide_action action) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event || !action_handler) return;
  const int cancelling = action == UI_GUIDE_CANCEL || action == UI_GUIDE_CANCEL_SERIES;
  if (!cancelling && event->stop <= now) {
    ui_show_refusal("That programme has finished");
    return;
  }
  if (guide->live) send_action(action, event->id);
  else if (!hold_until_live(action, event)) return;
  apply_local_mark(action, event->id);
  if (sheet_open) open_sheet(1);
  else render();
}

static void send_action(enum ui_guide_action action, uint32_t event_id) {
  const int recording = action == UI_GUIDE_RECORD || action == UI_GUIDE_RECORD_SERIES;
  if (recording && padding_chosen && record_handler) {
    record_handler(action, event_id, &chosen_padding);
    return;
  }
  action_handler(action, event_id);
}

static void open_extra_time(enum ui_guide_action action) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  extra_time_action = action;
  extra_time_event = event->id;
  const struct ui_extra_time_request extra_time = {
    .detail = text_at(event->title),
    .confirm = action == UI_GUIDE_RECORD_SERIES ? "Record series" : "Record",
    .started = event->start <= now,
    .values = *ui_recording_rules_defaults(),
    .done = record_with_extra_time,
  };
  ui_extra_time_open(&extra_time);
}

static void record_with_extra_time(const struct ui_recording_rules *values) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event || event->id != extra_time_event) {
    ui_show_refusal("That programme is no longer in the guide");
    return;
  }
  chosen_padding = *values;
  padding_chosen = 1;
  request(extra_time_action);
  padding_chosen = 0;
}

static void apply_local_mark(enum ui_guide_action action, uint32_t event_id) {
  struct ui_guide_mark *mark = mark_of(event_id);
  const int cancelling = action == UI_GUIDE_CANCEL || action == UI_GUIDE_CANCEL_SERIES;
  if (action == UI_GUIDE_CANCEL_SERIES && mark && mark->state == UI_GUIDE_RECORDING) {
    mark->series = 0;
    return;
  }
  if (cancelling && mark) {
    const int index = (int)(mark - marks);
    memmove(mark, mark + 1, sizeof marks[0] * (size_t)(mark_count - index - 1));
    mark_count--;
    return;
  }
  if (cancelling) return;
  if (!mark && mark_count == MARK_LIMIT) return;
  if (!mark) {
    mark = &marks[mark_count++];
    mark->series = 0;
  }
  mark->event_id = event_id;
  mark->state = UI_GUIDE_SCHEDULED;
  mark->series = mark->series || action == UI_GUIDE_RECORD_SERIES;
  qsort(marks, (size_t)mark_count, sizeof marks[0], compare_marks);
}

static void toggle_recording(void) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  if (mark_of(event->id)) cancel_focused();
  else request(UI_GUIDE_RECORD);
}

static void cancel_focused(void) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  const struct ui_guide_mark *mark = mark_of(event->id);
  if (mark && mark->state == UI_GUIDE_RECORDING) {
    ui_guide_confirm_show(text_at(event->title));
    return;
  }
  request(UI_GUIDE_CANCEL);
}

static int handle_confirm_key(enum ui_key key) {
  const enum ui_guide_confirm_answer answer = ui_guide_confirm_handle_key(key);
  if (answer == UI_GUIDE_CONFIRM_PENDING) return 1;
  ui_guide_confirm_hide();
  if (answer == UI_GUIDE_CONFIRM_STOP) request(UI_GUIDE_CANCEL);
  return 1;
}

static void close_stale_confirm(void) {
  if (!ui_guide_confirm_open()) return;
  const struct ui_guide_event *event = event_at(focus_event);
  const struct ui_guide_mark *mark = event ? mark_of(event->id) : NULL;
  if (!mark || mark->state != UI_GUIDE_RECORDING) ui_guide_confirm_hide();
}

static int hold_until_live(enum ui_guide_action action, const struct ui_guide_event *event) {
  if (pending_count == PENDING_LIMIT) {
    ui_show_refusal(WATCH_WORDS_UNKNOWN_TEXT);
    return 0;
  }
  pending[pending_count++] = (struct pending_action){
    .action = action,
    .event_id = event->id,
    .channel_number = source_guide->channels[event->channel].number,
    .start = event->start,
    .stop = event->stop,
    .padding = chosen_padding,
    .padded = padding_chosen,
  };
  snprintf(pending[pending_count - 1].title, sizeof pending[0].title, "%s",
    source_guide->text + event->title);
  const int cancelling = action == UI_GUIDE_CANCEL || action == UI_GUIDE_CANCEL_SERIES;
  ui_show_message(cancelling ? "This will change once the guide has updated"
    : "This will be set up once the guide has updated");
  return 1;
}

static void reapply_pending_marks(void) {
  if (!guide || guide->live) return;
  for (int i = 0; i < pending_count; i++) {
    apply_local_mark(local_action_of(pending[i].action), pending[i].event_id);
  }
}

static void send_held(const struct pending_action *held, uint32_t event_id) {
  const int recording = held->action == UI_GUIDE_RECORD || held->action == UI_GUIDE_RECORD_SERIES;
  if (recording && held->padded && record_handler) {
    record_handler(held->action, event_id, &held->padding);
    return;
  }
  if (action_handler) action_handler(held->action, event_id);
}

static void send_pending(void) {
  for (int i = 0; i < pending_count; i++) {
    const struct ui_guide_event *event = event_of_pending(&pending[i]);
    if (event) {
      send_held(&pending[i], event->id);
      apply_local_mark(local_action_of(pending[i].action), event->id);
    } else ui_show_refusal("That programme is no longer in the guide");
  }
  pending_count = 0;
}

static const struct ui_guide_event *event_of_pending(const struct pending_action *held) {
  const struct ui_guide_channel *channel = source_channel_of(held->channel_number);
  if (!channel) return NULL;
  const struct ui_guide_event *events = source_guide->events + channel->first_event;
  for (int i = 0; i < channel->event_count; i++) {
    if (events[i].start == held->start) return &events[i];
  }
  for (int i = 0; i < channel->event_count; i++) {
    const int overlaps = events[i].start < held->stop && events[i].stop > held->start;
    if (overlaps && !strcmp(source_guide->text + events[i].title, held->title)) return &events[i];
  }
  return NULL;
}

static void find_focused(void) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  ui_guide_catch_up_show(lv_obj_get_screen(panel), guide->channels[focus_row].name,
    text_at(event->title));
}

static void start_over_focused(void) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event) return;
  const int number = guide->channels[focus_row].number;
  const int64_t start = event->start;
  const int64_t stop = event->stop;
  const enum ui_start_over offer = ui_start_over_offer(number, start, stop);
  if (offer != UI_START_OVER_FROM_LIVE && offer != UI_START_OVER_FROM_RECORDING) {
    ui_show_refusal("Start over is not available");
    open_sheet(1);
    return;
  }
  close_sheet();
  ui_start_over(number, start, stop);
}

static void watch_focused(void) {
  const struct ui_guide_event *event = event_at(focus_event);
  if (!event || event->start > now || event->stop <= now) return;
  const int number = guide->channels[focus_row].number;
  close_sheet();
  if (ui_watch_channel(number)) return;
  char message[64];
  snprintf(message, sizeof message, "Channel %d is not in Live TV", number);
  ui_show_message(message);
}

int ui_guide_show_at(int channel_number, int64_t moment, struct ui_live_show *out) {
  memset(out, 0, sizeof *out);
  out->title = "";
  out->next_title = "";
  out->subtitle = "";
  out->description = "";
  const struct ui_guide_channel *channel = source_channel_of(channel_number);
  if (!channel) return -1;
  const struct ui_guide_event *events = source_guide->events + channel->first_event;
  for (int i = 0; i < channel->event_count; i++) {
    const struct ui_guide_event *event = &events[i];
    if (event->stop <= moment) continue;
    if (event->start > moment) {
      fill_next_show(out, event);
      return 0;
    }
    fill_live_show(out, event);
    if (i + 1 < channel->event_count) fill_next_show(out, &events[i + 1]);
    return 1;
  }
  return 0;
}

int ui_guide_live_action(enum ui_guide_action action, uint32_t event_id) {
  if (!action_handler || !source_guide) return 0;
  if (source_guide->live) send_action(action, event_id);
  else {
    const struct ui_guide_event *event = source_event_of(event_id);
    if (!event || !hold_until_live(action, event)) return 0;
  }
  apply_local_mark(local_action_of(action), event_id);
  if (sheet_open) open_sheet(1);
  else render();
  return 1;
}

static const struct ui_guide_event *source_event_of(uint32_t event_id) {
  for (int i = 0; i < source_guide->event_count; i++) {
    if (source_guide->events[i].id == event_id) return &source_guide->events[i];
  }
  return NULL;
}

int ui_guide_is_one_off(uint32_t event_id) {
  for (int i = 0; source_guide && i < source_guide->event_count; i++) {
    const struct ui_guide_event *event = &source_guide->events[i];
    if (event->id == event_id) return (event->flags & UI_GUIDE_ONE_OFF) != 0;
  }
  return 0;
}

int64_t ui_guide_now(void) {
  return now;
}

int ui_guide_clock_24_hour(void) {
  return clock_24_hour;
}

static enum ui_guide_action local_action_of(enum ui_guide_action action) {
  if (action == UI_GUIDE_RECORD_LIVE) return UI_GUIDE_RECORD;
  if (action == UI_GUIDE_STOP_AND_CANCEL_SERIES) return UI_GUIDE_CANCEL;
  return action;
}

static const struct ui_guide_channel *source_channel_of(int number) {
  for (int i = 0; source_guide && i < source_guide->channel_count; i++) {
    if (source_guide->channels[i].number == number) return &source_guide->channels[i];
  }
  return NULL;
}

static const char *source_text_at(uint32_t offset) {
  return offset && offset < source_guide->text_size ? source_guide->text + offset : "";
}

static void fill_live_show(struct ui_live_show *out, const struct ui_guide_event *event) {
  const struct ui_guide_mark *mark = mark_of(event->id);
  out->event_id = event->id;
  out->title = source_text_at(event->title);
  out->start = event->start;
  out->stop = event->stop;
  out->mark_state = mark ? mark->state : 0;
  out->series_mark = mark ? mark->series : 0;
  out->is_one_off = (event->flags & UI_GUIDE_ONE_OFF) != 0;
  out->subtitle = source_text_at(event->subtitle);
  out->description = source_text_at(event->description);
  out->advice = event->advice;
}

static void fill_next_show(struct ui_live_show *out, const struct ui_guide_event *event) {
  const struct ui_guide_mark *mark = mark_of(event->id);
  out->next_event_id = event->id;
  out->next_title = source_text_at(event->title);
  out->next_start = event->start;
  out->next_recording = mark && mark->state == UI_GUIDE_RECORDING;
  out->next_series_mark = mark ? mark->series : 0;
}

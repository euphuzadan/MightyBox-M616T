#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui_internal.h"

#define HEALTH_ROW_HEIGHT LIST_ROW_HEIGHT
#define HEALTH_LABEL_X ui_px(38)
#define HEALTH_VALUE_X ui_px(250)
#define HEALTH_DETAIL_ROW_HEIGHT ui_px(50)
#define HEALTH_DETAIL_VALUE_X ui_px(230)
#define HEALTH_METER_WIDTH ui_px(160)
#define HEALTH_METER_INSET ui_px(24)
#define HEALTH_NOTE_GAP ui_px(24)
#define HEALTH_DOT_SIZE ui_px(10)
#define HEALTH_HINT_HEIGHT ui_px(26)
#define NO_DETAIL_OPEN -1
#define CHART_HEIGHT ui_px(198)
#define CHART_AXIS_WIDTH ui_px(64)
#define CHART_PLOT_TOP ui_px(22)
#define CHART_PLOT_HEIGHT ui_px(112)
#define CHART_TICKS_Y ui_px(144)
#define CHART_LEGEND_Y ui_px(174)
#define CHART_LOWEST_CELSIUS 40
#define CHART_LOWEST_TOP_CELSIUS 80
#define CHART_HIGHEST_TOP_CELSIUS 120
#define CHART_TOP_STEP 10
#define CHART_SCALE_STEP 20
#define CHART_SCALE_SPAN (CHART_HIGHEST_TOP_CELSIUS - CHART_LOWEST_CELSIUS)
#define CHART_SCALE_COUNT (CHART_SCALE_SPAN / CHART_SCALE_STEP + 1)
#define CHART_SCALE_LIFT ui_px(11)
#define CHART_BAR_GAP ui_px(6)
#define LEGEND_SQUARE_RADIUS ui_px(2)
#define CHART_MINIMUM_HOURS 2
#define CHART_TICK_EVERY_HOURS 6
#define CHART_TICKS (UI_TEMPERATURE_HOURS / CHART_TICK_EVERY_HOURS)
#define CHART_MESSAGE "Graph appears after a few hours of readings."
#define CHART_AXIS_OPA LV_OPA_60
#define DETAIL_TOP SUMMARY_ROWS_TOP
#define SPACE_PANEL_WIDTH ui_px(260)
#define DONUT_SIZE ui_px(132)
#define DONUT_LINE ui_px(14)
#define LEGEND_DOT_SIZE ui_px(10)
#define LEGEND_GAP ui_px(20)
#define FREE_OPA LV_OPA_30
#define SUMMARY_PAGE_ROWS 6
#define SUMMARY_ROWS_TOP LIST_ROW_STEP
#define SUMMARY_TITLE_ROW LIST_ROW_HEIGHT
#define CHECKING_VALUE_OPA LV_OPA_60
#define FOOTNOTE_GAP ui_px(12)
#define BUSY_VALUE_INDENT ui_px(36)
#define SPEED_UNAVAILABLE "The speed test did not work. Try again later"
#define ALL_TUNERS_RECORDING "All tuners are recording. Check again after a recording finishes"

struct health_widgets {
  lv_obj_t *row;
  lv_obj_t *label;
  lv_obj_t *value;
  lv_obj_t *note;
  lv_obj_t *dot;
  lv_obj_t *meter;
  lv_obj_t *spinner;
};

static struct health_widgets summary_rows[UI_HEALTH_ROWS];
static struct health_widgets detail_rows[UI_HEALTH_DETAIL_ROWS];
static lv_obj_t *summary_view;
static lv_obj_t *summary_list;
static lv_obj_t *summary_hint;
static lv_obj_t *detail_view;
static lv_obj_t *detail_title;
static lv_obj_t *detail_hint;
static lv_obj_t *detail_card;
static lv_obj_t *signal_list;
static lv_obj_t *detail_footnote;
static lv_obj_t *chart;
static lv_obj_t *chart_message;
static int chart_top_celsius = CHART_LOWEST_TOP_CELSIUS;
static lv_obj_t *chart_bars[UI_TEMPERATURE_HOURS];
static lv_obj_t *chart_box_bars[UI_TEMPERATURE_HOURS];
static lv_obj_t *chart_ticks[CHART_TICKS + 1];
static lv_obj_t *chart_scale[CHART_SCALE_COUNT];
static lv_obj_t *space_panel;
static lv_obj_t *donut;
static lv_obj_t *donut_percent;
static lv_obj_t *recordings_dot;
static lv_obj_t *verdict_panel;
static lv_obj_t *verdict_glyph;
static struct ui_settings_actions handlers;
static struct ui_status latest_status;
static struct ui_health health;
static int content_focused;
static int focused_row;
static int open_detail = NO_DETAIL_OPEN;

static lv_obj_t *build_view(lv_obj_t *panel);
static lv_obj_t *build_title(lv_obj_t *view, const char *text);
static void build_summary_view(lv_obj_t *panel);
static void build_detail_view(lv_obj_t *panel);
static struct health_widgets build_health_row(lv_obj_t *parent, int y, int filled);
static lv_obj_t *build_attention_dot(lv_obj_t *row);
static lv_obj_t *build_meter(lv_obj_t *row);
static lv_obj_t *build_view_bar(lv_obj_t *view);
static int detail_card_height(int rows);
static void build_space_panel(lv_obj_t *parent);
static lv_obj_t *build_side_panel(lv_obj_t *parent);
static lv_obj_t *build_legend(lv_obj_t *parent);
static void build_verdict_panel(lv_obj_t *parent);
static lv_obj_t *build_legend_item(lv_obj_t *parent, uint32_t colour, lv_opa_t opa, const char *text);
static int summary_page(int step);
static int handle_detail_key(enum ui_key key);
static void show_space(const struct ui_health_detail *detail, int height);
static void show_verdict(const struct ui_health_detail *detail, int height);
static int shows_side_panel(const struct ui_health_detail *detail);
static void place_side_panel(lv_obj_t *side_panel, int height);
static void build_chart(lv_obj_t *parent);
static lv_obj_t *build_chart_block(lv_obj_t *parent, uint32_t colour, int size);
static lv_obj_t *build_chart_bar(lv_obj_t *parent, uint32_t colour, lv_opa_t opa);
static lv_obj_t *build_chart_text(lv_obj_t *parent, const char *text);
static void show_chart(const struct ui_temperature_history *history);
static void place_chart_bar(lv_obj_t *bar, int left, int slot, int top);
static void show_chart_ticks(void);
static int chart_width(void);
static int chart_y(int celsius);
static int chart_top(const struct ui_temperature_history *history);
static void show_chart_scale(void);
static int chart_slot_width(void);
static void format_hour(time_t time, char *out, size_t size);
static void describe_and_show(void);
static void show_health(void);
static void show_summary(void);
static void show_detail(const struct ui_health_detail *detail);
static void fill_health_row(const struct health_widgets *widgets, const struct ui_health_row *row);
static uint32_t value_colour(const struct ui_health_row *row);
static void show_only(lv_obj_t *view);
static void set_shown(lv_obj_t *object, int shown);
static void check_again(void);
static int checking(void);
static int signal_open(void);
static int speed_open(void);
static void test_speed(void);
static void show_busy(const struct health_widgets *widgets, int busy);
static void show_footnote(const struct ui_health_detail *detail, int card_height);
static void show_checking(const struct health_widgets *widgets, int busy, int focused);
static void show_signal(const struct ui_health_detail *detail);

void ui_status_create(lv_obj_t *page) {
  build_summary_view(page);
  build_detail_view(page);
  describe_and_show();
}

void ui_set_settings_actions(const struct ui_settings_actions *settings_actions) {
  handlers = *settings_actions;
}

const struct ui_status *ui_status_latest(void) {
  return &latest_status;
}

void ui_status_update_guide(void) {
  latest_status.guide.updating = 1;
  if (handlers.update_guide) handlers.update_guide();
  describe_and_show();
}

void ui_status_restart(void) {
  if (handlers.restart) handlers.restart();
}

void ui_status_update(const struct ui_status *status) {
  const int stopped = latest_status.speed.state == UI_SPEED_TESTING &&
    status->speed.state == UI_SPEED_UNAVAILABLE;
  latest_status = *status;
  if (stopped && speed_open()) ui_show_message(SPEED_UNAVAILABLE);
  describe_and_show();
}

void ui_status_focus(int focused) {
  content_focused = focused;
  if (!focused) open_detail = NO_DETAIL_OPEN;
  describe_and_show();
}

int ui_status_handle_key(enum ui_key key) {
  if (open_detail != NO_DETAIL_OPEN) return handle_detail_key(key);
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) return 0;
  if (key == UI_KEY_UP) focused_row = ui_step_row(focused_row, health.count, -1);
  if (key == UI_KEY_DOWN) focused_row = ui_step_row(focused_row, health.count, 1);
  if (ui_page_step(key)) focused_row = summary_page(ui_page_step(key));
  if (key == UI_KEY_GREEN) check_again();
  const int opens = key == UI_KEY_OK || key == UI_KEY_RIGHT;
  if (opens && health.count > 0) {
    open_detail = focused_row;
    if (signal_open()) ui_signal_to_top();
    if (signal_open() && !latest_status.signal.tuner_free) ui_show_message(ALL_TUNERS_RECORDING);
  }
  show_health();
  return 1;
}

int ui_status_detail_open(void) {
  return open_detail != NO_DETAIL_OPEN;
}

int ui_status_row(void) {
  return focused_row;
}

const char *ui_status_summary(void) {
  const char *warning = ui_status_warning();
  if (warning[0]) return warning;
  return health.count ? "All OK" : "";
}

const char *ui_status_warning(void) {
  static char warning[UI_TEXT];
  for (int i = 0; i < health.count; i++) {
    const struct ui_health_row *row = &health.rows[i];
    if (!row->needs_attention && !row->failing) continue;
    snprintf(warning, sizeof warning, "Check %s", row->label);
    if (row->label[1] && islower((unsigned char)row->label[1])) {
      warning[6] = (char)tolower((unsigned char)warning[6]);
    }
    return warning;
  }
  return "";
}

void ui_status_open_place(enum ui_place place) {
  static const char *const labels[] = {
    [UI_PLACE_SIGNAL] = "Signal", [UI_PLACE_DISK_SPACE] = "Disk space",
    [UI_PLACE_DISK_HEALTH] = "Disk health", [UI_PLACE_TEMPERATURE] = "Temperature",
    [UI_PLACE_GUIDE_STATUS] = "Guide", [UI_PLACE_TV_STATUS] = "TV", [UI_PLACE_BOX] = "Box",
    [UI_PLACE_NETWORK_STATUS] = "Network",
  };
  open_detail = NO_DETAIL_OPEN;
  const int named = place >= UI_PLACE_SIGNAL && place <= UI_PLACE_NETWORK_STATUS;
  for (int row = 0; named && row < health.count; row++) {
    if (strcmp(health.rows[row].label, labels[place])) continue;
    focused_row = row;
    open_detail = row;
  }
  show_health();
}

static int summary_page(int step) {
  const struct ui_scroll_rows rows = {.container = summary_list, .count = health.count};
  return ui_scroll_page(&rows, focused_row, step);
}

static int handle_detail_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) open_detail = NO_DETAIL_OPEN;
  if (signal_open() && key == UI_KEY_UP) ui_signal_scroll(-1);
  if (signal_open() && key == UI_KEY_DOWN) ui_signal_scroll(1);
  if (signal_open() && key == UI_KEY_GREEN) check_again();
  if (speed_open() && key == UI_KEY_GREEN) test_speed();
  show_health();
  return 1;
}

static int signal_open(void) {
  return open_detail != NO_DETAIL_OPEN && health.details[open_detail].shows_signal;
}

static int speed_open(void) {
  return open_detail != NO_DETAIL_OPEN && health.details[open_detail].shows_speed;
}

static void test_speed(void) {
  if (latest_status.speed.state == UI_SPEED_TESTING) return;
  if (!handlers.test_speed || !handlers.test_speed()) return;
  latest_status.speed = (struct ui_speed){.state = UI_SPEED_TESTING, .seconds_left = 10};
  describe_and_show();
}

static int checking(void) {
  return latest_status.checking || latest_status.signal.checking;
}

static void check_again(void) {
  if (checking()) return;
  const int tuner_free = latest_status.signal.tuner_free;
  if (!tuner_free) ui_show_message(ALL_TUNERS_RECORDING);
  if (!tuner_free && signal_open()) return;
  if (!handlers.check_status || !handlers.check_status()) return;
  latest_status.checking = 1;
  latest_status.signal.checking = tuner_free;
}

static lv_obj_t *build_view(lv_obj_t *panel) {
  lv_obj_t *view = lv_obj_create(panel);
  lv_obj_remove_style_all(view);
  lv_obj_set_size(view, CONTENT_WIDTH, CONTENT_HEIGHT);
  lv_obj_remove_flag(view, LV_OBJ_FLAG_SCROLLABLE);
  return view;
}

static void build_summary_view(lv_obj_t *panel) {
  summary_view = build_view(panel);
  summary_list = lv_obj_create(summary_view);
  lv_obj_remove_style_all(summary_list);
  lv_obj_set_pos(summary_list, 0, SUMMARY_ROWS_TOP);
  lv_obj_set_size(summary_list, CONTENT_WIDTH, LIST_ROWS_HEIGHT(SUMMARY_PAGE_ROWS));
  lv_obj_set_style_pad_right(summary_list, ROW_INSET, 0);
  lv_obj_set_scrollbar_mode(summary_list, LV_SCROLLBAR_MODE_OFF);
  for (int i = 0; i < UI_HEALTH_ROWS; i++) {
    summary_rows[i] = build_health_row(summary_list, i * LIST_ROW_STEP, 1);
  }
  summary_hint = build_view_bar(summary_view);
  build_title(summary_view, "Status");
}

static lv_obj_t *build_title(lv_obj_t *view, const char *text) {
  lv_obj_t *title = ui_text(view, ui_fonts.title, COLOUR_TEXT_1, text);
  const int title_height = lv_font_get_line_height(ui_fonts.title);
  lv_obj_set_pos(title, ROW_INSET, (SUMMARY_TITLE_ROW - title_height) / 2 - ui_px(1));
  return title;
}

static void build_detail_view(lv_obj_t *panel) {
  detail_view = build_view(panel);
  detail_title = build_title(detail_view, "");
  detail_card = ui_card(detail_view, ROW_SPAN, detail_card_height(UI_HEALTH_DETAIL_ROWS));
  lv_obj_set_style_border_width(detail_card, 0, 0);
  lv_obj_set_style_pad_ver(detail_card, ui_px(12), 0);
  lv_obj_set_pos(detail_card, ROW_INSET, DETAIL_TOP);
  for (int i = 0; i < UI_HEALTH_DETAIL_ROWS; i++) {
    detail_rows[i] = build_health_row(detail_card, i * HEALTH_DETAIL_ROW_HEIGHT, 0);
  }
  signal_list = ui_signal_create(detail_view, DETAIL_TOP);
  detail_footnote = ui_text(detail_view, ui_fonts.body, COLOUR_TEXT_2, "");
  build_chart(detail_card);
  build_space_panel(detail_view);
  build_verdict_panel(detail_view);
  detail_hint = build_view_bar(detail_view);
}

static lv_obj_t *build_side_panel(lv_obj_t *parent) {
  lv_obj_t *side_panel = ui_card(parent, SPACE_PANEL_WIDTH, detail_card_height(4));
  lv_obj_set_style_border_width(side_panel, 0, 0);
  lv_obj_set_style_pad_all(side_panel, ui_px(16), 0);
  lv_obj_set_flex_flow(side_panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(side_panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(side_panel, ui_px(16), 0);
  return side_panel;
}

static void build_verdict_panel(lv_obj_t *parent) {
  verdict_panel = build_side_panel(parent);
  verdict_glyph = ui_glyph_create(verdict_panel, DONUT_SIZE);
}

static void build_space_panel(lv_obj_t *parent) {
  space_panel = build_side_panel(parent);
  donut = lv_arc_create(space_panel);
  lv_obj_set_size(donut, DONUT_SIZE, DONUT_SIZE);
  lv_obj_remove_style(donut, NULL, LV_PART_KNOB);
  lv_obj_remove_flag(donut, LV_OBJ_FLAG_CLICKABLE);
  lv_arc_set_rotation(donut, 270);
  lv_arc_set_bg_angles(donut, 0, 360);
  lv_arc_set_range(donut, 0, 100);
  lv_obj_set_style_arc_width(donut, DONUT_LINE, LV_PART_MAIN);
  lv_obj_set_style_arc_width(donut, DONUT_LINE, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(donut, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(donut, FREE_OPA, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(donut, 0, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(donut, 0, LV_PART_INDICATOR);
  lv_obj_set_style_pad_all(donut, 0, LV_PART_MAIN);
  donut_percent = ui_text(donut, ui_fonts.title, COLOUR_TEXT_1, "");
  lv_obj_align(donut_percent, LV_ALIGN_CENTER, 0, ui_px(-8));
  lv_obj_t *used = ui_text(donut, ui_fonts.meta, COLOUR_TEXT_3, "used");
  lv_obj_align(used, LV_ALIGN_CENTER, 0, ui_px(18));
  lv_obj_t *legend = build_legend(space_panel);
  recordings_dot = build_legend_item(legend, COLOUR_PRIMARY, LV_OPA_COVER, "Recordings");
  build_legend_item(legend, COLOUR_TEXT_3, FREE_OPA, "Free");
}

static lv_obj_t *build_legend(lv_obj_t *parent) {
  lv_obj_t *legend = lv_obj_create(parent);
  lv_obj_remove_style_all(legend);
  lv_obj_set_size(legend, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(legend, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(legend, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(legend, LEGEND_GAP, 0);
  return legend;
}

static lv_obj_t *build_legend_item(lv_obj_t *parent, uint32_t colour, lv_opa_t opa, const char *text) {
  lv_obj_t *item = lv_obj_create(parent);
  lv_obj_remove_style_all(item);
  lv_obj_set_size(item, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(item, ui_px(8), 0);
  lv_obj_t *dot = lv_obj_create(item);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, LEGEND_DOT_SIZE, LEGEND_DOT_SIZE);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, opa, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(colour), 0);
  ui_text(item, ui_fonts.meta, COLOUR_TEXT_2, text);
  return dot;
}

static struct health_widgets build_health_row(lv_obj_t *parent, int y, int filled) {
  struct health_widgets widgets = {0};
  widgets.row = lv_obj_create(parent);
  lv_obj_remove_style_all(widgets.row);
  lv_obj_set_size(widgets.row, filled ? ROW_SPAN : ROW_SPAN - ui_px(40),
    filled ? HEALTH_ROW_HEIGHT : HEALTH_DETAIL_ROW_HEIGHT);
  lv_obj_set_pos(widgets.row, filled ? ROW_INSET : 0, y);
  lv_obj_set_style_radius(widgets.row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(widgets.row, filled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(widgets.row, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_remove_flag(widgets.row, LV_OBJ_FLAG_SCROLLABLE);
  widgets.label = ui_text(widgets.row, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_align(widgets.label, LV_ALIGN_LEFT_MID, filled ? HEALTH_LABEL_X : 0, 0);
  widgets.value = ui_text(widgets.row, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_obj_align(widgets.value, LV_ALIGN_LEFT_MID, filled ? HEALTH_VALUE_X : HEALTH_DETAIL_VALUE_X, 0);
  widgets.note = ui_text(widgets.row, ui_fonts.meta, COLOUR_TEXT_3, "");
  lv_obj_align(widgets.note, LV_ALIGN_RIGHT_MID,
    -(HEALTH_METER_INSET + HEALTH_METER_WIDTH + HEALTH_NOTE_GAP), 0);
  widgets.dot = filled ? build_attention_dot(widgets.row) : NULL;
  widgets.meter = build_meter(widgets.row);
  widgets.spinner = ui_spinner(widgets.row);
  if (filled) lv_obj_align(widgets.spinner, LV_ALIGN_RIGHT_MID, -HEALTH_METER_INSET, 0);
  else lv_obj_align(widgets.spinner, LV_ALIGN_LEFT_MID, HEALTH_DETAIL_VALUE_X, 0);
  return widgets;
}

static lv_obj_t *build_attention_dot(lv_obj_t *row) {
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, HEALTH_DOT_SIZE, HEALTH_DOT_SIZE);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_WARNING), 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  lv_obj_align(dot, LV_ALIGN_LEFT_MID, ui_px(16), 0);
  return dot;
}

static lv_obj_t *build_meter(lv_obj_t *row) {
  lv_obj_t *meter = lv_bar_create(row);
  lv_obj_set_size(meter, HEALTH_METER_WIDTH, ui_px(6));
  lv_obj_align(meter, LV_ALIGN_RIGHT_MID, -HEALTH_METER_INSET, 0);
  lv_obj_set_style_bg_color(meter, lv_color_white(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(meter, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(meter, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(meter, lv_color_hex(COLOUR_ON_PRIMARY),
    LV_PART_INDICATOR | LV_STATE_USER_1);
  lv_obj_set_style_radius(meter, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(meter, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_bar_set_range(meter, 0, 100);
  return meter;
}

static lv_obj_t *build_view_bar(lv_obj_t *view) {
  return ui_hint_bar(view, ROW_SPAN, CONTENT_HEIGHT - HEALTH_HINT_HEIGHT);
}

static int detail_card_height(int rows) {
  return rows * HEALTH_DETAIL_ROW_HEIGHT + ui_px(24);
}

static void build_chart(lv_obj_t *parent) {
  chart = lv_obj_create(parent);
  lv_obj_remove_style_all(chart);
  lv_obj_set_size(chart, chart_width(), CHART_HEIGHT);
  lv_obj_remove_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < CHART_SCALE_COUNT; i++) chart_scale[i] = build_chart_text(chart, "");
  for (int i = 0; i < UI_TEMPERATURE_HOURS; i++) {
    chart_box_bars[i] = build_chart_bar(chart, COLOUR_BRAND_BLUE, LV_OPA_60);
    chart_bars[i] = build_chart_bar(chart, COLOUR_PRIMARY, LV_OPA_COVER);
  }
  for (int i = 0; i <= CHART_TICKS; i++) chart_ticks[i] = build_chart_text(chart, "");
  lv_obj_t *legend = build_legend(chart);
  lv_obj_set_pos(legend, 0, CHART_LEGEND_Y);
  lv_obj_set_style_radius(build_legend_item(legend, COLOUR_PRIMARY, LV_OPA_COVER, "Disk"),
    LEGEND_SQUARE_RADIUS, 0);
  lv_obj_set_style_radius(build_legend_item(legend, COLOUR_BRAND_BLUE, LV_OPA_60, "Box"),
    LEGEND_SQUARE_RADIUS, 0);
  chart_message = ui_text(chart, ui_fonts.body, COLOUR_TEXT_3, CHART_MESSAGE);
  lv_obj_align(chart_message, LV_ALIGN_CENTER, CHART_AXIS_WIDTH / 2, ui_px(-12));
}

static lv_obj_t *build_chart_block(lv_obj_t *parent, uint32_t colour, int size) {
  lv_obj_t *block = lv_obj_create(parent);
  lv_obj_remove_style_all(block);
  lv_obj_set_style_bg_opa(block, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(block, lv_color_hex(colour), 0);
  if (size) lv_obj_set_size(block, size, size);
  return block;
}

static lv_obj_t *build_chart_bar(lv_obj_t *parent, uint32_t colour, lv_opa_t opa) {
  lv_obj_t *bar = build_chart_block(parent, colour, 0);
  lv_obj_set_style_bg_opa(bar, opa, 0);
  lv_obj_set_style_radius(bar, ui_px(3), 0);
  return bar;
}

static lv_obj_t *build_chart_text(lv_obj_t *parent, const char *text) {
  lv_obj_t *label = ui_text(parent, ui_fonts.meta, COLOUR_TEXT_3, text);
  lv_obj_set_style_text_opa(label, CHART_AXIS_OPA, 0);
  return label;
}

static void show_chart(const struct ui_temperature_history *history) {
  const int enough = history->hours_with_data >= CHART_MINIMUM_HOURS;
  chart_top_celsius = chart_top(history);
  show_chart_scale();
  set_shown(chart_message, !enough);
  const int slot = chart_slot_width();
  for (int i = 0; i < UI_TEMPERATURE_HOURS; i++) {
    const int disk = history->disk_hourly[i];
    const int box = history->box_hourly[i];
    const int left = CHART_AXIS_WIDTH + i * slot;
    set_shown(chart_box_bars[i], enough && box > 0);
    set_shown(chart_bars[i], enough && disk > 0);
    if (enough && box > 0) place_chart_bar(chart_box_bars[i], left, slot, chart_y(box));
    if (enough && disk > 0) place_chart_bar(chart_bars[i], left, slot, chart_y(disk));
  }
  show_chart_ticks();
}

static void place_chart_bar(lv_obj_t *bar, int left, int slot, int top) {
  lv_obj_set_pos(bar, left + CHART_BAR_GAP / 2, top);
  lv_obj_set_size(bar, slot - CHART_BAR_GAP, CHART_PLOT_TOP + CHART_PLOT_HEIGHT - top);
}

static void show_chart_ticks(void) {
  const int slot = chart_slot_width();
  const time_t now = (time_t)latest_status.now;
  for (int i = 0; i <= CHART_TICKS; i++) {
    const int hour = i * CHART_TICK_EVERY_HOURS;
    char text[16] = "Now";
    if (i < CHART_TICKS && now > 0) {
      format_hour(now - (UI_TEMPERATURE_HOURS - hour) * 3600, text, sizeof text);
    }
    if (i < CHART_TICKS && now <= 0) text[0] = 0;
    lv_label_set_text(chart_ticks[i], text);
    lv_obj_update_layout(chart_ticks[i]);
    const int width = lv_obj_get_width(chart_ticks[i]);
    const int x = CHART_AXIS_WIDTH + hour * slot;
    lv_obj_set_pos(chart_ticks[i], i == CHART_TICKS ? x - width : x, CHART_TICKS_Y);
  }
}

static int chart_width(void) {
  return ROW_SPAN - ui_px(40);
}

static void show_chart_scale(void) {
  for (int i = 0; i < CHART_SCALE_COUNT; i++) {
    const int celsius = CHART_LOWEST_CELSIUS + i * CHART_SCALE_STEP;
    set_shown(chart_scale[i], celsius <= chart_top_celsius);
    if (celsius > chart_top_celsius) continue;
    lv_label_set_text_fmt(chart_scale[i], "%d°C", celsius);
    const int y = chart_y(celsius) - CHART_SCALE_LIFT;
    lv_obj_set_pos(chart_scale[i], 0, y < 0 ? 0 : y);
  }
}

static int chart_top(const struct ui_temperature_history *history) {
  int highest = 0;
  for (int i = 0; i < UI_TEMPERATURE_HOURS; i++) {
    if (history->disk_hourly[i] > highest) highest = history->disk_hourly[i];
    if (history->box_hourly[i] > highest) highest = history->box_hourly[i];
  }
  const int rounded = (highest + CHART_TOP_STEP - 1) / CHART_TOP_STEP * CHART_TOP_STEP;
  if (rounded < CHART_LOWEST_TOP_CELSIUS) return CHART_LOWEST_TOP_CELSIUS;
  return rounded > CHART_HIGHEST_TOP_CELSIUS ? CHART_HIGHEST_TOP_CELSIUS : rounded;
}

static int chart_y(int celsius) {
  const int clamped = celsius < CHART_LOWEST_CELSIUS ? CHART_LOWEST_CELSIUS
    : celsius > chart_top_celsius ? chart_top_celsius : celsius;
  return CHART_PLOT_TOP + CHART_PLOT_HEIGHT * (chart_top_celsius - clamped) /
    (chart_top_celsius - CHART_LOWEST_CELSIUS);
}

static int chart_slot_width(void) {
  return (chart_width() - CHART_AXIS_WIDTH) / UI_TEMPERATURE_HOURS;
}

static void format_hour(time_t time, char *out, size_t size) {
  struct tm local;
  localtime_r(&time, &local);
  if (latest_status.clock_24_hour) {
    snprintf(out, size, "%02d:00", local.tm_hour);
    return;
  }
  const int hour = local.tm_hour % 12 ? local.tm_hour % 12 : 12;
  snprintf(out, size, "%d%s", hour, local.tm_hour < 12 ? "am" : "pm");
}

static void describe_and_show(void) {
  ui_health_describe(&latest_status, ui_settings_tv_control(), &health);
  if (focused_row >= health.count) focused_row = 0;
  show_health();
}

static void show_health(void) {
  if (open_detail == NO_DETAIL_OPEN) {
    show_summary();
    return;
  }
  show_detail(&health.details[open_detail]);
}

static void show_summary(void) {
  show_only(summary_view);
  for (int i = 0; i < UI_HEALTH_ROWS; i++) {
    set_shown(summary_rows[i].row, i < health.count);
    if (i >= health.count) continue;
    fill_health_row(&summary_rows[i], &health.rows[i]);
    const int focused = content_focused && i == focused_row;
    ui_style_row(summary_rows[i].row, focused);
    const int reads_signal = health.details[i].shows_signal;
    show_checking(&summary_rows[i],
      reads_signal ? latest_status.signal.checking : latest_status.checking, focused);
  }
  if (focused_row < health.count) {
    ui_scroll_row_into_view(summary_list, summary_rows[focused_row].row);
  }
  set_shown(summary_hint, content_focused && health.count > 0);
  lv_obj_clean(summary_hint);
  if (health.count > 0 && !checking()) ui_key_hint(summary_hint, "OK", "Details");
  ui_key_hint(summary_hint, "Back", "System");
  if (ui_exit_leaves_menu()) ui_key_hint(summary_hint, "Exit", "Watch TV");
  if (!checking()) ui_colour_hint(summary_hint, COLOUR_KEY_GREEN, "Check again");
  ui_page_hint(summary_hint, health.count, SUMMARY_PAGE_ROWS);
}

static void show_detail(const struct ui_health_detail *detail) {
  show_only(detail_view);
  ui_wayfinding_hints(detail_hint, "Status", ui_exit_leaves_menu());
  lv_label_set_text(detail_title, detail->title);
  set_shown(signal_list, detail->shows_signal);
  set_shown(detail_card, !detail->shows_signal);
  if (detail->shows_signal) {
    show_signal(detail);
    return;
  }
  const int rows_top = detail->shows_temperature_chart ? CHART_HEIGHT : 0;
  const int card_height = rows_top + detail_card_height(detail->count);
  const int card_width = shows_side_panel(detail) ? ROW_SPAN - SPACE_PANEL_WIDTH - GAP : ROW_SPAN;
  lv_obj_set_size(detail_card, card_width, card_height);
  show_space(detail, card_height);
  show_verdict(detail, card_height);
  show_footnote(detail, card_height);
  if (detail->shows_speed && latest_status.speed.state != UI_SPEED_TESTING) {
    ui_colour_hint(detail_hint, COLOUR_KEY_GREEN, "Test speed");
  }
  set_shown(chart, detail->shows_temperature_chart);
  if (detail->shows_temperature_chart) show_chart(&latest_status.sensors.temperatures);
  for (int i = 0; i < UI_HEALTH_DETAIL_ROWS; i++) {
    lv_obj_set_y(detail_rows[i].row, rows_top + i * HEALTH_DETAIL_ROW_HEIGHT);
    lv_obj_set_width(detail_rows[i].row, card_width - ui_px(40));
    set_shown(detail_rows[i].row, i < detail->count);
    if (i >= detail->count) continue;
    fill_health_row(&detail_rows[i], &detail->rows[i]);
    lv_obj_set_style_text_color(detail_rows[i].value, lv_color_hex(value_colour(&detail->rows[i])), 0);
    show_busy(&detail_rows[i], detail->rows[i].busy);
  }
}

static void show_busy(const struct health_widgets *widgets, int busy) {
  ui_spinner_show(widgets->spinner, busy);
  lv_obj_align(widgets->value, LV_ALIGN_LEFT_MID,
    HEALTH_DETAIL_VALUE_X + (busy ? BUSY_VALUE_INDENT : 0), 0);
  if (busy) lv_obj_set_style_text_color(widgets->value, lv_color_hex(COLOUR_TEXT_2), 0);
}

static void show_footnote(const struct ui_health_detail *detail, int card_height) {
  lv_label_set_text(detail_footnote, detail->footnote);
  lv_obj_set_pos(detail_footnote, ROW_INSET, DETAIL_TOP + card_height + FOOTNOTE_GAP);
}

static void show_signal(const struct ui_health_detail *detail) {
  show_footnote(detail, 0);
  show_space(detail, 0);
  show_verdict(detail, 0);
  ui_signal_show(&latest_status);
  if (checking() || !latest_status.signal.tuner_free) return;
  ui_colour_hint(detail_hint, COLOUR_KEY_GREEN, "Check again");
}

static void show_checking(const struct health_widgets *widgets, int busy, int focused) {
  ui_spinner_show(widgets->spinner, busy);
  lv_obj_set_style_text_color(widgets->value,
    lv_color_hex(busy ? COLOUR_TEXT_4 : COLOUR_TEXT_1), 0);
  lv_obj_set_style_text_opa(widgets->value, busy && focused ? CHECKING_VALUE_OPA : LV_OPA_COVER, 0);
  if (!busy) return;
  set_shown(widgets->meter, 0);
  lv_obj_set_style_arc_color(widgets->spinner,
    lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(widgets->spinner,
    lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(widgets->spinner, focused ? LV_OPA_20 : LV_OPA_COVER, LV_PART_MAIN);
}

static void show_space(const struct ui_health_detail *detail, int height) {
  set_shown(space_panel, detail->shows_space_chart);
  if (!detail->shows_space_chart) return;
  place_side_panel(space_panel, height);
  lv_arc_set_value(donut, detail->used_percent);
  const uint32_t colour = detail->space_low ? COLOUR_WARNING : COLOUR_PRIMARY;
  lv_obj_set_style_arc_color(donut, lv_color_hex(colour), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(recordings_dot, lv_color_hex(colour), 0);
  lv_label_set_text_fmt(donut_percent, "%d%%", detail->used_percent);
}

static void show_verdict(const struct ui_health_detail *detail, int height) {
  const int shown = detail->disk_verdict != UI_DISK_UNKNOWN;
  set_shown(verdict_panel, shown);
  if (!shown) return;
  place_side_panel(verdict_panel, height);
  const int failing = detail->disk_verdict == UI_DISK_FAILING;
  const int watch = detail->disk_verdict == UI_DISK_WATCH;
  const enum ui_glyph glyph = failing ? UI_GLYPH_DANGER : watch ? UI_GLYPH_WARNING : UI_GLYPH_TICK;
  const uint32_t colour = failing ? COLOUR_RECORD : watch ? COLOUR_WARNING : COLOUR_PRIMARY;
  lv_obj_set_style_text_color(verdict_glyph, lv_color_hex(colour), 0);
  ui_glyph_set(verdict_glyph, glyph, 0);
}

static int shows_side_panel(const struct ui_health_detail *detail) {
  return detail->shows_space_chart || detail->disk_verdict != UI_DISK_UNKNOWN;
}

static void place_side_panel(lv_obj_t *side_panel, int height) {
  lv_obj_set_size(side_panel, SPACE_PANEL_WIDTH, height);
  lv_obj_set_pos(side_panel, ROW_INSET + ROW_SPAN - SPACE_PANEL_WIDTH, DETAIL_TOP);
}

static void fill_health_row(const struct health_widgets *widgets, const struct ui_health_row *row) {
  lv_label_set_text(widgets->label, row->label);
  lv_label_set_text(widgets->value, row->value);
  lv_label_set_text(widgets->note, row->note);
  if (widgets->dot) set_shown(widgets->dot, row->needs_attention);
  set_shown(widgets->meter, row->meter_percent != UI_HEALTH_NO_METER);
  if (row->meter_percent == UI_HEALTH_NO_METER) return;
  lv_bar_set_value(widgets->meter, row->meter_percent, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(widgets->meter,
    lv_color_hex(row->needs_attention ? COLOUR_WARNING : COLOUR_PRIMARY), LV_PART_INDICATOR);
}

static uint32_t value_colour(const struct ui_health_row *row) {
  if (row->failing) return COLOUR_RECORD;
  if (row->needs_attention) return COLOUR_WARNING;
  return row->muted ? COLOUR_TEXT_3 : COLOUR_TEXT_1;
}

static void show_only(lv_obj_t *view) {
  set_shown(summary_view, view == summary_view);
  set_shown(detail_view, view == detail_view);
}

static void set_shown(lv_obj_t *object, int shown) {
  if (shown) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

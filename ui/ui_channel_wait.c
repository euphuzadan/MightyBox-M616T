#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "ui_kids.h"

#define PAGE_MARKER ((void *)(uintptr_t)0x57414954)
#define SPINNER_SIZE ui_px(56)
#define SPINNER_LINE ui_px(5)
#define SPINNER_Y ui_px(136)
#define TITLE_Y ui_px(218)
#define BAR_WIDTH ui_px(360)
#define BAR_HEIGHT ui_px(8)
#define BAR_Y ui_px(270)
#define BAR_MS 600
#define END_MESSAGE_MS 10000
#define STATUS_Y ui_px(296)
#define HINT_Y ui_px(338)
#define STOP_KEY_Y ui_px(394)
#define DETAIL_Y ui_px(264)
#define START_KEY_Y ui_px(346)
#define DETAIL_WIDTH ui_px(800)
#define ABOVE_ROWS_X ui_px(8)
#define ABOVE_ROWS_TITLE_Y ui_px(8)
#define ABOVE_ROWS_BAR_WIDTH ui_px(440)
#define ABOVE_ROWS_BAR_Y ui_px(60)
#define ABOVE_ROWS_STATUS_Y ui_px(86)
#define ABOVE_ROWS_HINT_Y ui_px(128)
#define ABOVE_ROWS_SPINNER_SIZE ui_px(22)
#define ABOVE_ROWS_SPINNER_LINE ui_px(3)
#define ABOVE_ROWS_SPINNER_GAP ui_px(16)
#define PROGRESS_FULL 1000
#define PROGRESS_CHECKED 800
#define PROGRESS_SCANNED 950
#define STEP_COLON ": "
#define STEP_OF " of "
#define NO_SIGNAL_HINT "Check the aerial cable, then scan again. Games, your own videos and streams work without an aerial."

enum page_part {
  PART_SPINNER,
  PART_TITLE,
  PART_BAR,
  PART_STATUS,
  PART_HINT,
  PART_DETAIL,
  PART_START_KEY,
  PART_STOP_KEY,
  PART_FRAME,
};

static int progress;
static int asking_to_stop;
static int was_running;
static struct ui_channel_scan_handlers handlers;

static void show_scan(lv_obj_t *page, const struct ui_channel_scan_status *scan);
static void show_scan_end(lv_obj_t *page, const struct ui_channel_scan_status *scan);
static void show_message(lv_obj_t *page, const char *title, const char *detail);
static void place_in_panel(lv_obj_t *page);
static void place_above_rows(lv_obj_t *page);
static void size_spinner(lv_obj_t *spinner, int size, int line);
static void show_scan_parts(lv_obj_t *page, int scanning);
static int channels_added(const struct ui_channel_scan_status *scan);
static int progress_of(const struct ui_channel_scan_status *scan);
static int part_of(int done, int total);
static void place_status(lv_obj_t *label, const char *words);
static void show_text(lv_obj_t *label, const char *text);
static lv_obj_t *page_of(lv_obj_t *empty);
static lv_obj_t *find_page(lv_obj_t *empty);
static lv_obj_t *build_page(lv_obj_t *parent, int height);
static lv_obj_t *build_line(lv_obj_t *page, const lv_font_t *font, uint32_t colour, int y);
static void build_bar(lv_obj_t *page, int y);
static lv_obj_t *build_key_row(lv_obj_t *page, int y);
static void stop_scan(void);

void ui_set_channel_scan_handlers(const struct ui_channel_scan_handlers *scan_handlers) {
  handlers = *scan_handlers;
}

void ui_channel_wait_show(lv_obj_t *empty) {
  const struct ui_channel_scan_status *scan = &ui_status_latest()->channel_scan;
  lv_obj_t *page = page_of(empty);
  if (ui_settings_channel_scan_running()) {
    show_scan(page, scan);
    return;
  }
  progress = 0;
  if (channels_added(scan)) {
    show_message(page, UI_LOADING_CHANNELS, "");
    lv_obj_add_flag(lv_obj_get_child(page, PART_START_KEY), LV_OBJ_FLAG_HIDDEN);
  }
  else if (scan->stage == UI_CHANNEL_SCAN_IDLE) {
    show_message(page, UI_NO_TV_CHANNELS, NO_TV_CHANNELS_HINT);
  } else show_scan_end(page, scan);
}

void ui_channel_wait_show_above_rows(lv_obj_t *empty) {
  ui_channel_wait_show(empty);
  if (ui_settings_channel_scan_running()) place_above_rows(page_of(empty));
}

void ui_channel_wait_hide(lv_obj_t *empty) {
  lv_obj_t *page = find_page(empty);
  if (!page) return;
  ui_spinner_show(lv_obj_get_child(page, PART_SPINNER), 0);
  lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
}

int ui_channel_scan_stoppable(void) {
  const struct ui_channel_scan_status *scan = &ui_status_latest()->channel_scan;
  const int reads_signals = scan->stage == UI_CHANNEL_SCAN_CHECKING_FREQUENCIES ||
    scan->stage == UI_CHANNEL_SCAN_SCANNING;
  return reads_signals && !scan->weak_checking_hz && !scan->stopping;
}

void ui_channel_scan_start(void) {
  if (handlers.start && !ui_settings_channel_scan_running()) handlers.start();
}

void ui_channel_scan_ask_to_stop(void) {
  if (!ui_channel_scan_stoppable()) return;
  asking_to_stop = 1;
  ui_confirm_show(&(struct ui_confirm){
    .title = "Stop the scan?",
    .detail = ui_status_latest()->channel_scan.channels_before > 0
      ? "Your channels stay as they are. Channels found by this scan are not added."
      : "Channels found so far are not added.",
    .keep = "Keep scanning",
    .action = "Stop scanning",
    .confirmed = stop_scan,
  });
}

void ui_channel_scan_refresh_question(void) {
  if (!asking_to_stop) return;
  if (ui_confirm_open() && ui_channel_scan_stoppable()) return;
  asking_to_stop = 0;
  ui_confirm_hide();
}

void ui_channel_scan_note_end(void) {
  const struct ui_status *status = ui_status_latest();
  const int ended = was_running && status->channel_scan.stage == UI_CHANNEL_SCAN_DONE;
  was_running = ui_settings_channel_scan_running();
  if (!was_running) progress = 0;
  if (!ended || status->channel_scan.channels_before || !channels_added(&status->channel_scan)) return;
  if (ui_install_hold_showing() || ui_kids_in_use() || ui_settings_on_scan_page()) return;
  char message[UI_LONG_TEXT];
  snprintf(message, sizeof message, "%d channels found.%s", status->channel_scan.channels_after,
    status->recordings_wait ? " " UI_RECORDINGS_WAIT : "");
  ui_show_message_for(message, END_MESSAGE_MS);
}

static void stop_scan(void) {
  asking_to_stop = 0;
  if (handlers.stop && ui_channel_scan_stoppable()) handlers.stop();
}

int ui_first_channels_arriving(void) {
  const struct ui_channel_scan_status *scan = &ui_status_latest()->channel_scan;
  return !scan->channels_before &&
    (scan->stage == UI_CHANNEL_SCAN_ADDING_CHANNELS || channels_added(scan));
}

int ui_first_guide_due(void) {
  const struct ui_guide_status *guide = &ui_status_latest()->guide;
  return ui_first_channels_arriving() && (guide->updated_at <= 0 || guide->updating);
}

static void show_scan(lv_obj_t *page, const struct ui_channel_scan_status *scan) {
  const int started = scan->frequencies_checked || scan->muxes_total;
  const int reached = progress_of(scan);
  progress = started ? LV_MAX(progress, reached) : reached;
  lv_obj_t *bar = lv_obj_get_child(page, PART_BAR);
  const int was_scanning = !lv_obj_has_flag(bar, LV_OBJ_FLAG_HIDDEN);
  place_in_panel(page);
  show_scan_parts(page, 1);
  show_text(lv_obj_get_child(page, PART_TITLE), "Scanning for channels");
  lv_bar_set_value(bar, progress, was_scanning ? LV_ANIM_ON : LV_ANIM_OFF);
  place_status(lv_obj_get_child(page, PART_STATUS), ui_settings_channel_scan_words());
  show_text(lv_obj_get_child(page, PART_HINT), ui_games_menu_shown()
    ? "About 5 minutes. You can use Games and Settings during the scan."
    : "About 5 minutes. You can use Settings during the scan.");
}

static void show_scan_end(lv_obj_t *page, const struct ui_channel_scan_status *scan) {
  struct ui_scan_result result;
  ui_settings_scan_result(&result);
  const int no_signal = scan->stage == UI_CHANNEL_SCAN_DONE && scan->no_signal;
  show_message(page, result.title, no_signal ? NO_SIGNAL_HINT : result.detail);
}

static void show_message(lv_obj_t *page, const char *title, const char *detail) {
  place_in_panel(page);
  show_scan_parts(page, 0);
  show_text(lv_obj_get_child(page, PART_TITLE), title);
  ui_set_balanced_text(lv_obj_get_child(page, PART_DETAIL), detail, DETAIL_WIDTH);
}

static void place_in_panel(lv_obj_t *page) {
  lv_obj_t *frame = lv_obj_get_child(page, PART_FRAME);
  if (!lv_obj_has_flag(frame, LV_OBJ_FLAG_HIDDEN)) return;
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_HIDDEN);
  size_spinner(lv_obj_get_child(page, PART_SPINNER), SPINNER_SIZE, SPINNER_LINE);
  lv_obj_set_width(lv_obj_get_child(page, PART_BAR), BAR_WIDTH);
  lv_obj_align(lv_obj_get_child(page, PART_SPINNER), LV_ALIGN_TOP_MID, 0, SPINNER_Y);
  lv_obj_align(lv_obj_get_child(page, PART_TITLE), LV_ALIGN_TOP_MID, 0, TITLE_Y);
  lv_obj_align(lv_obj_get_child(page, PART_BAR), LV_ALIGN_TOP_MID, 0, BAR_Y);
  lv_obj_set_y(lv_obj_get_child(page, PART_STATUS), STATUS_Y);
  lv_obj_align(lv_obj_get_child(page, PART_HINT), LV_ALIGN_TOP_MID, 0, HINT_Y);
  lv_obj_align(lv_obj_get_child(page, PART_STOP_KEY), LV_ALIGN_TOP_MID, 0, STOP_KEY_Y);
}

static void place_above_rows(lv_obj_t *page) {
  lv_obj_t *title = lv_obj_get_child(page, PART_TITLE);
  lv_obj_t *spinner = lv_obj_get_child(page, PART_SPINNER);
  lv_obj_add_flag(lv_obj_get_child(page, PART_FRAME), LV_OBJ_FLAG_HIDDEN);
  size_spinner(spinner, ABOVE_ROWS_SPINNER_SIZE, ABOVE_ROWS_SPINNER_LINE);
  lv_obj_set_width(lv_obj_get_child(page, PART_BAR), ABOVE_ROWS_BAR_WIDTH);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, ABOVE_ROWS_X, ABOVE_ROWS_TITLE_Y);
  lv_obj_update_layout(title);
  lv_obj_align(spinner, LV_ALIGN_TOP_LEFT,
    ABOVE_ROWS_X + lv_obj_get_width(title) + ABOVE_ROWS_SPINNER_GAP,
    ABOVE_ROWS_TITLE_Y + (lv_obj_get_height(title) - ABOVE_ROWS_SPINNER_SIZE) / 2);
  lv_obj_align(lv_obj_get_child(page, PART_BAR), LV_ALIGN_TOP_LEFT, ABOVE_ROWS_X,
    ABOVE_ROWS_BAR_Y);
  lv_obj_set_pos(lv_obj_get_child(page, PART_STATUS), ABOVE_ROWS_X, ABOVE_ROWS_STATUS_Y);
  lv_obj_align(lv_obj_get_child(page, PART_HINT), LV_ALIGN_TOP_LEFT, ABOVE_ROWS_X,
    ABOVE_ROWS_HINT_Y);
  lv_obj_align(lv_obj_get_child(page, PART_STOP_KEY), LV_ALIGN_TOP_RIGHT, -ABOVE_ROWS_X,
    ABOVE_ROWS_TITLE_Y);
}

static void size_spinner(lv_obj_t *spinner, int size, int line) {
  lv_obj_set_size(spinner, size, size);
  lv_obj_set_style_arc_width(spinner, line, LV_PART_MAIN);
  lv_obj_set_style_arc_width(spinner, line, LV_PART_INDICATOR);
}

static void show_scan_parts(lv_obj_t *page, int scanning) {
  ui_spinner_show(lv_obj_get_child(page, PART_SPINNER), scanning);
  for (int part = PART_BAR; part <= PART_HINT; part++) {
    lv_obj_set_flag(lv_obj_get_child(page, part), LV_OBJ_FLAG_HIDDEN, !scanning);
  }
  lv_obj_set_flag(lv_obj_get_child(page, PART_DETAIL), LV_OBJ_FLAG_HIDDEN, scanning);
  lv_obj_set_flag(lv_obj_get_child(page, PART_START_KEY), LV_OBJ_FLAG_HIDDEN, scanning);
  lv_obj_set_flag(lv_obj_get_child(page, PART_STOP_KEY), LV_OBJ_FLAG_HIDDEN,
    !scanning || !ui_channel_scan_stoppable());
}

static int channels_added(const struct ui_channel_scan_status *scan) {
  return scan->stage == UI_CHANNEL_SCAN_DONE && scan->channels_after > scan->channels_before;
}

static int progress_of(const struct ui_channel_scan_status *scan) {
  if (scan->stage == UI_CHANNEL_SCAN_ADDING_CHANNELS) return PROGRESS_SCANNED;
  if (scan->stage == UI_CHANNEL_SCAN_SCANNING) {
    return PROGRESS_CHECKED + part_of(scan->muxes_scanned, scan->muxes_total) *
      (PROGRESS_SCANNED - PROGRESS_CHECKED) / PROGRESS_FULL;
  }
  if (scan->muxes_total) return PROGRESS_CHECKED;
  return part_of(scan->frequencies_checked, scan->frequencies_total) * PROGRESS_CHECKED /
    PROGRESS_FULL;
}

static int part_of(int done, int total) {
  return total > 0 ? LV_CLAMP(0, done, total) * PROGRESS_FULL / total : 0;
}

static void place_status(lv_obj_t *label, const char *words) {
  char widest[UI_LONG_TEXT];
  const char *colon = strstr(words, STEP_COLON);
  const char *total = colon ? strstr(colon, STEP_OF) : NULL;
  if (total) {
    snprintf(widest, sizeof widest, "%.*s" STEP_COLON "%s%s", (int)(colon - words), words,
      total + strlen(STEP_OF), total);
  } else snprintf(widest, sizeof widest, "%s", words);
  lv_point_t size;
  lv_text_get_size(&size, widest, lv_obj_get_style_text_font(label, 0), 0, 0, LV_COORD_MAX,
    LV_TEXT_FLAG_NONE);
  lv_obj_set_x(label, (CONTENT_WIDTH - size.x) / 2);
  show_text(label, words);
}

static void show_text(lv_obj_t *label, const char *text) {
  if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static lv_obj_t *find_page(lv_obj_t *empty) {
  const uint32_t count = lv_obj_get_child_count(empty);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(empty, (int32_t)i);
    if (lv_obj_get_user_data(child) == PAGE_MARKER) return child;
  }
  return NULL;
}

static lv_obj_t *page_of(lv_obj_t *empty) {
  lv_obj_t *page = find_page(empty);
  if (page && !lv_obj_has_flag(page, LV_OBJ_FLAG_HIDDEN)) return page;
  ui_empty_text_set(empty, "", "");
  if (!page) page = build_page(empty, MENU_PANEL_HEIGHT);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_HIDDEN);
  return page;
}

lv_obj_t *ui_channel_scan_panel(lv_obj_t *parent, int height) {
  lv_obj_t *panel = build_page(parent, height);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
  return panel;
}

void ui_channel_scan_panel_show(lv_obj_t *panel) {
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_HIDDEN);
  show_scan(panel, &ui_status_latest()->channel_scan);
  lv_obj_add_flag(lv_obj_get_child(panel, PART_STOP_KEY), LV_OBJ_FLAG_HIDDEN);
}

void ui_channel_scan_panel_hide(lv_obj_t *panel) {
  ui_spinner_show(lv_obj_get_child(panel, PART_SPINNER), 0);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *build_page(lv_obj_t *parent, int height) {
  const int shift = (height - MENU_PANEL_HEIGHT) / 2;
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_set_user_data(page, PAGE_MARKER);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, CONTENT_WIDTH, LV_SIZE_CONTENT);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *spinner = ui_spinner(page);
  lv_obj_set_size(spinner, SPINNER_SIZE, SPINNER_SIZE);
  lv_obj_set_style_arc_width(spinner, SPINNER_LINE, LV_PART_MAIN);
  lv_obj_set_style_arc_width(spinner, SPINNER_LINE, LV_PART_INDICATOR);
  lv_obj_align(spinner, LV_ALIGN_TOP_MID, 0, SPINNER_Y + shift);
  build_line(page, ui_fonts.section, COLOUR_TEXT_1, TITLE_Y + shift);
  build_bar(page, BAR_Y + shift);
  lv_obj_t *status = build_line(page, ui_fonts.body, COLOUR_TEXT_2, STATUS_Y + shift);
  lv_obj_set_align(status, LV_ALIGN_TOP_LEFT);
  build_line(page, ui_fonts.body, COLOUR_TEXT_3, HINT_Y + shift);
  lv_obj_t *detail = build_line(page, ui_fonts.body, COLOUR_TEXT_3, DETAIL_Y + shift);
  lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
  ui_key_hint(build_key_row(page, START_KEY_Y + shift), "OK", "Scan for channels");
  ui_colour_hint(build_key_row(page, STOP_KEY_Y + shift), COLOUR_RECORD, "Stop scanning");
  lv_obj_set_x(ui_menu_frame(page, height), ROW_INSET);
  show_scan_parts(page, 0);
  return page;
}

static lv_obj_t *build_line(lv_obj_t *page, const lv_font_t *font, uint32_t colour, int y) {
  lv_obj_t *label = ui_text(page, font, colour, "");
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

static lv_obj_t *build_key_row(lv_obj_t *page, int y) {
  lv_obj_t *row = ui_hint_bar(page, LV_SIZE_CONTENT, 0);
  lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y);
  return row;
}

static void build_bar(lv_obj_t *page, int y) {
  lv_obj_t *bar = lv_bar_create(page);
  lv_obj_set_size(bar, BAR_WIDTH, BAR_HEIGHT);
  lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, y);
  lv_bar_set_range(bar, 0, PROGRESS_FULL);
  lv_obj_set_style_anim_duration(bar, BAR_MS, 0);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
}

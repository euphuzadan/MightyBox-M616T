#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define WEAK_ROW_WIDTH (CONTENT_WIDTH - ui_px(8))
#define WEAK_ROW_HEIGHT LIST_ROW_HEIGHT
#define WEAK_ROW_GAP LIST_ROW_GAP
#define WEAK_ROW_STEP LIST_ROW_STEP
#define WEAK_ROW_PAD ui_px(24)
#define WEAK_NAME_WIDTH (WEAK_ROW_WIDTH - ui_px(290))
#define WEAK_PAGE_ROWS 5
#define WEAK_LIST_PAD ui_px(4)
#define WEAK_NOTE_GAP ui_px(22)
#define WEAK_SPINNER_GAP ui_px(22)
#define WEAK_NOTE_LINE_GAP ui_px(4)
#define ERRORS_AGE_SECONDS 3600
#define WORD_LIMIT 64
#define WEAK_LINE_TEXT 192

struct weak_row {
  lv_obj_t *row;
  lv_obj_t *name;
  lv_obj_t *detail;
  lv_obj_t *value;
  lv_obj_t *spinner;
};

static const char note_for_many[] = "These were skipped because a weak signal makes the picture "
  "break up. Point the aerial at the transmitter or check its cable, then press "
  "\xe2\x97\x8f to check these channels again.";
static const char note_for_one[] = "This was skipped because a weak signal makes the picture "
  "break up. Point the aerial at the transmitter or check its cable, then press "
  "\xe2\x97\x8f to check this channel group again.";

static struct ui_weak_channels_handlers handlers;
static struct weak_row weak_rows[UI_WEAK_GROUPS];
static lv_obj_t *list;
static lv_obj_t *notes[2];
static int focused_row;
static uint32_t requested_hz;
static int seen_result;
static int result_known;

static struct weak_row build_weak_row(void);
static lv_obj_t *build_note(lv_obj_t *page, const char *text);
static void add_note_dot(lv_obj_t *note);
static const struct ui_channel_scan_status *scan(void);
static uint32_t checking_hz(void);
static int busy(void);
static void ask(void (*action)(uint32_t frequency_hz));
static void show_result(const struct ui_weak_result *result);
static void show_row(const struct weak_row *row, const struct ui_weak_group *group,
  int row_focused);
static void style_weak_row(const struct weak_row *row, int row_focused, int checking);
static void describe_detail(const struct ui_weak_group *group, char *out, size_t size);
static void format_megahertz(uint32_t frequency_hz, char *out, size_t size);
static void place_note(int count);
static void set_shown(lv_obj_t *object, int shown);

void ui_set_weak_channels_handlers(const struct ui_weak_channels_handlers *weak_handlers) {
  handlers = *weak_handlers;
}

void ui_weak_channels_create(lv_obj_t *page, int top) {
  list = lv_obj_create(page);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, 0, top - WEAK_LIST_PAD);
  lv_obj_set_size(list, CONTENT_WIDTH,
    WEAK_PAGE_ROWS * WEAK_ROW_STEP - WEAK_ROW_GAP + 2 * WEAK_LIST_PAD);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, WEAK_ROW_GAP, 0);
  lv_obj_set_style_pad_all(list, WEAK_LIST_PAD, 0);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  for (int i = 0; i < UI_WEAK_GROUPS; i++) weak_rows[i] = build_weak_row();
  notes[0] = build_note(page, note_for_one);
  notes[1] = build_note(page, note_for_many);
  ui_weak_channels_refresh(0);
}

void ui_weak_channels_refresh(int focused) {
  const int count = scan()->weak_count;
  if (focused_row >= count) focused_row = count ? count - 1 : 0;
  for (int i = 0; i < UI_WEAK_GROUPS; i++) {
    set_shown(weak_rows[i].row, i < count);
    if (i < count) show_row(&weak_rows[i], &scan()->weak[i], focused && i == focused_row);
  }
  place_note(count);
  if (count > WEAK_PAGE_ROWS) ui_scroll_row_into_view(list, weak_rows[focused_row].row);
  else ui_scroll_to_y(list, 0);
}

void ui_weak_channels_update(int in_settings) {
  const struct ui_weak_result *result = &scan()->weak_result;
  const int fresh = result_known && result->number != seen_result;
  requested_hz = 0;
  result_known = 1;
  seen_result = result->number;
  if (fresh && in_settings) show_result(result);
}

int ui_weak_channels_count(void) {
  return scan()->weak_count;
}

int ui_weak_channels_page_rows(void) {
  return WEAK_PAGE_ROWS;
}

int ui_weak_channels_handle_key(enum ui_key key) {
  const int count = scan()->weak_count;
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) return 0;
  if (key == UI_KEY_UP) focused_row = ui_step_row(focused_row, count, -1);
  if (key == UI_KEY_DOWN) focused_row = ui_step_row(focused_row, count, 1);
  const int step = ui_page_step(key);
  if (step && count > WEAK_PAGE_ROWS) {
    const struct ui_scroll_rows rows = {.container = list, .count = count};
    focused_row = ui_scroll_page(&rows, focused_row, step);
  }
  if (key == UI_KEY_GREEN) ask(handlers.check_again);
  if (key == UI_KEY_YELLOW) ask(handlers.add_anyway);
  return 1;
}

void ui_weak_channels_hints(lv_obj_t *bar) {
  if (!scan()->weak_count || busy()) return;
  ui_colour_hint(bar, COLOUR_KEY_GREEN, "Check again");
  ui_colour_hint(bar, COLOUR_KEY_YELLOW, "Add anyway");
}

static struct weak_row build_weak_row(void) {
  struct weak_row out;
  out.row = lv_obj_create(list);
  lv_obj_remove_style_all(out.row);
  lv_obj_set_size(out.row, WEAK_ROW_WIDTH, WEAK_ROW_HEIGHT);
  lv_obj_set_style_radius(out.row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(out.row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(out.row, WEAK_ROW_PAD, 0);
  lv_obj_remove_flag(out.row, LV_OBJ_FLAG_SCROLLABLE);
  out.name = ui_text(out.row, ui_fonts.section, COLOUR_TEXT_1, "");
  out.detail = ui_text(out.row, ui_fonts.meta, COLOUR_TEXT_3, "");
  out.value = ui_text(out.row, ui_fonts.body, COLOUR_WARNING, "");
  lv_obj_align(out.value, LV_ALIGN_RIGHT_MID, 0, 0);
  out.spinner = ui_spinner(out.row);
  lv_obj_set_y(out.name, LIST_NAME_TOP);
  lv_obj_set_y(out.detail, LIST_DETAIL_TOP);
  return out;
}

static lv_obj_t *build_note(lv_obj_t *page, const char *text) {
  lv_obj_t *note = lv_obj_create(page);
  lv_obj_remove_style_all(note);
  lv_obj_set_size(note, WEAK_ROW_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(note, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(note, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(note, lv_font_get_glyph_width(ui_fonts.body, ' ', 0), 0);
  lv_obj_set_style_pad_row(note, WEAK_NOTE_LINE_GAP, 0);
  lv_obj_remove_flag(note, LV_OBJ_FLAG_SCROLLABLE);
  const char *at = text;
  while (*at) {
    char word[WORD_LIMIT];
    size_t length = strcspn(at, " ");
    if (at[length] && !strchr(at + length + 1, ' ')) length = strlen(at);
    snprintf(word, sizeof word, "%.*s", (int)length, at);
    if (!strcmp(word, "\xe2\x97\x8f")) add_note_dot(note);
    else ui_text(note, ui_fonts.body, COLOUR_TEXT_2, word);
    at += length;
    if (*at) at++;
  }
  return note;
}

static void add_note_dot(lv_obj_t *note) {
  lv_obj_t *dot = lv_obj_create(note);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, ui_px(12), ui_px(12));
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_KEY_GREEN), 0);
  lv_obj_set_style_translate_y(dot, ui_px(2), 0);
}

static const struct ui_channel_scan_status *scan(void) {
  return &ui_status_latest()->channel_scan;
}

static uint32_t checking_hz(void) {
  return scan()->weak_checking_hz ? scan()->weak_checking_hz : requested_hz;
}

static int busy(void) {
  const enum ui_channel_scan_stage stage = scan()->stage;
  const int scanning = stage != UI_CHANNEL_SCAN_IDLE && stage != UI_CHANNEL_SCAN_DONE &&
    stage != UI_CHANNEL_SCAN_FAILED;
  return scanning || checking_hz();
}

static void ask(void (*action)(uint32_t frequency_hz)) {
  if (busy() || !action || focused_row >= scan()->weak_count) return;
  requested_hz = scan()->weak[focused_row].frequency_hz;
  action(requested_hz);
}

static void show_result(const struct ui_weak_result *result) {
  char message[WEAK_LINE_TEXT];
  const char *name = result->name[0] ? result->name : "Channels";
  const int added = result->channels_added;
  if (result->outcome == UI_WEAK_STILL_WEAK || result->outcome == UI_WEAK_NOTHING) return;
  if (result->outcome == UI_WEAK_STRONG_NOW && added) {
    snprintf(message, sizeof message, "%s: strong signal \xc2\xb7 %d channel%s added", name, added,
      added == 1 ? "" : "s");
  } else if (result->outcome == UI_WEAK_CLEAN_NOW) {
    snprintf(message, sizeof message, "%s added. The picture may break up", name);
  } else if (result->outcome == UI_WEAK_STRONG_NOW) {
    snprintf(message, sizeof message, "%s: strong signal", name);
  } else if (result->outcome == UI_WEAK_ADDED_ANYWAY) {
    snprintf(message, sizeof message, "%s added. Its picture can break up", name);
  } else if (result->outcome == UI_WEAK_RECORDING_NOW) {
    snprintf(message, sizeof message, "A recording is in progress. Scan again after it finishes");
  } else if (result->outcome == UI_WEAK_RECORDING_SOON) {
    snprintf(message, sizeof message,
      "A recording starts before a scan could finish. Scan again after it");
  } else {
    snprintf(message, sizeof message, "The scan did not finish. Try again");
  }
  ui_show_message(message);
}

static void show_row(const struct weak_row *row, const struct ui_weak_group *group,
  int row_focused) {
  const int checking = checking_hz() == group->frequency_hz;
  char text[WEAK_LINE_TEXT];
  char fitted[WEAK_LINE_TEXT];
  if (group->names[0]) snprintf(text, sizeof text, "%s", group->names);
  else format_megahertz(group->frequency_hz, text, sizeof text);
  ui_text_fit(fitted, sizeof fitted, row->name, text, WEAK_NAME_WIDTH, 1);
  lv_label_set_text(row->name, fitted);
  describe_detail(group, text, sizeof text);
  lv_label_set_text(row->detail, text);
  if (checking) lv_label_set_text(row->value, "Checking");
  else {
    lv_label_set_text_fmt(row->value, "%s \xc2\xb7 %d%%",
      group->checked_again ? "Still weak" : "Weak", group->strength_percent);
  }
  style_weak_row(row, row_focused, checking);
}

static void style_weak_row(const struct weak_row *row, int row_focused, int checking) {
  const uint32_t lit = row_focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1;
  lv_obj_set_style_bg_color(row->row,
    lv_color_hex(row_focused ? COLOUR_PRIMARY : COLOUR_SURFACE_1), 0);
  lv_obj_set_style_text_color(row->name, lv_color_hex(lit), 0);
  lv_obj_set_style_text_color(row->detail,
    lv_color_hex(row_focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_2), 0);
  lv_obj_set_style_text_color(row->value,
    lv_color_hex(row_focused || checking ? lit : COLOUR_WARNING), 0);
  lv_obj_set_style_text_font(row->value,
    row_focused && !checking ? ui_body_bold_font() : ui_fonts.body, 0);
  lv_obj_set_style_arc_color(row->spinner,
    lv_color_hex(row_focused ? COLOUR_ON_PRIMARY : COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(row->spinner, row_focused ? LV_OPA_30 : LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_arc_color(row->spinner,
    lv_color_hex(row_focused ? COLOUR_ON_PRIMARY : COLOUR_PRIMARY), LV_PART_INDICATOR);
  ui_spinner_show(row->spinner, checking);
  if (checking) {
    lv_obj_align_to(row->spinner, row->value, LV_ALIGN_OUT_LEFT_MID, -WEAK_SPINNER_GAP, 0);
  }
}

static void describe_detail(const struct ui_weak_group *group, char *out, size_t size) {
  const struct ui_status *latest = ui_status_latest();
  char megahertz[32];
  format_megahertz(group->frequency_hz, megahertz, sizeof megahertz);
  const int64_t age = latest->now - group->checked_at;
  if (age >= ERRORS_AGE_SECONDS) {
    char checked[24];
    ui_guide_format_time(group->checked_at, latest->clock_24_hour, 0, checked, sizeof checked);
    snprintf(out, size, "%s \xc2\xb7 checked %s", megahertz, checked);
  } else if (group->errors == UI_WEAK_UNREADABLE) {
    snprintf(out, size, "%s \xc2\xb7 no reading", megahertz);
  } else if (group->errors) {
    snprintf(out, size, "%s \xc2\xb7 %d error%s in the last hour", megahertz, group->errors,
      group->errors == 1 ? "" : "s");
  } else {
    snprintf(out, size, "%s \xc2\xb7 no errors", megahertz);
  }
}

static void format_megahertz(uint32_t frequency_hz, char *out, size_t size) {
  const unsigned whole = frequency_hz / 1000000;
  const unsigned thousandths = frequency_hz % 1000000 / 1000;
  if (thousandths % 100) snprintf(out, size, "%u.%03u MHz", whole, thousandths);
  else snprintf(out, size, "%u.%u MHz", whole, thousandths / 100);
}

static void place_note(int count) {
  const int shown = count < WEAK_PAGE_ROWS ? count : WEAK_PAGE_ROWS;
  const int y = lv_obj_get_style_y(list, 0) + WEAK_LIST_PAD + shown * WEAK_ROW_STEP -
    WEAK_ROW_GAP + WEAK_NOTE_GAP;
  for (int i = 0; i < 2; i++) {
    lv_obj_set_pos(notes[i], WEAK_LIST_PAD, y);
    set_shown(notes[i], count && i == (count > 1));
  }
}

static void set_shown(lv_obj_t *object, int shown) {
  if (shown) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

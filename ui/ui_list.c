#include <stdint.h>
#include <stdlib.h>
#include "ui_internal.h"

#define ROW_HEIGHT ui_px(79)
#define ROW_GAP ui_px(10)
#define NAME_TOP ui_px(9)
#define NOW_TOP ui_px(38)
#define BAR_TOP ui_px(65)
#define BAR_HEIGHT ui_px(4)
#define TEXT_GAP ui_px(24)
#define WHOLE_ROWS ((CONTENT_HEIGHT + ROW_GAP) / (ROW_HEIGHT + ROW_GAP))
#define LIST_HEIGHT (WHOLE_ROWS * (ROW_HEIGHT + ROW_GAP) - ROW_GAP)
#define BADGE_WIDTH ui_px(64)
#define LOGO_BADGE_WIDTH ui_px(104)
#define LOGO_LEFT ui_px(-8)
#define LIST_MARKER ((void *)(uintptr_t)0x4c495354)
#define NAME_MARKER ((void *)(uintptr_t)0x4e414d45)
#define DETAIL_MARKER ((void *)(uintptr_t)0x4e4f5721)
#define DETAIL_END_MARKER ((void *)(uintptr_t)0x4e455854)
#define DOT_MARKER ((void *)(uintptr_t)0x444f5421)
#define WINDOW_MARK_FLAG LV_OBJ_FLAG_USER_1
#define WINDOW_MARK_SIZE ui_px(24)
#define WINDOW_MARK_GAP ui_px(10)
#define GHOST_MARKER ((void *)(uintptr_t)0x47485354)
#define GHOST_RADIUS ui_px(4)
#define GHOST_ROWS 6
#define STREAM_MARK_FLAG LV_OBJ_FLAG_USER_2
#define STREAM_MARK_SIZE ui_px(19)
#define STREAM_MARK_GAP ui_px(10)

struct ghost_words {
  const char *number;
  const char *name;
  const char *now;
  const char *next;
};

static const struct ghost_words ghost_words[GHOST_ROWS] = {
  {"2", "ABC TV", "Now: ABC News at Seven", "Next: Gardening Australia"},
  {"3", "SBS", "Now: SBS World News", "Next: Mastermind"},
  {"7", "7 Sydney", "Now: Home and Away", "Next: The Chase Australia"},
  {"9", "9HD Sydney", "Now: A Current Affair", "Next: The Block"},
  {"10", "10 HD", "Now: Deal or No Deal", "Next: 10 News"},
  {"20", "ABC HD", "Now: ABC News at Seven", "Next: Gardening Australia"},
};

static int details_expected;
static int ghosts_have_logos;

static lv_obj_t *build_ghosts(lv_obj_t *empty);
static void build_ghost_row(lv_obj_t *ghosts, int slot);
static void add_ghost_details(lv_obj_t *row, int slot);
static void ghost_text(lv_obj_t *row, lv_obj_t *label, uint32_t colour);
static void ghost_bar(lv_obj_t *row);
static void ghost_logo(lv_obj_t *row);
static lv_obj_t *ghost_box(lv_obj_t *row, uint32_t colour);
static lv_obj_t *build_row(lv_obj_t *list, const char *title, const char *detail, const char *badge);
static lv_obj_t *build_line(lv_obj_t *row, const lv_font_t *font, uint32_t colour,
  const char *text);
static void add_badge(lv_obj_t *row, const char *badge);
static void add_detail_end(lv_obj_t *row, const char *text);
static void add_progress_bar(lv_obj_t *row);
static lv_obj_t *progress_bar_of(lv_obj_t *row);
static lv_obj_t *name_of(lv_obj_t *row);
static lv_obj_t *child_marked(lv_obj_t *row, void *marker);
static lv_obj_t *window_mark_of(lv_obj_t *row);
static lv_obj_t *child_flagged(lv_obj_t *row, lv_obj_flag_t flag);
static int name_top_of(lv_obj_t *row);
static int lone_name(lv_obj_t *row);
static void place_name(lv_obj_t *row);
static void colour_progress(lv_obj_t *bar, uint32_t colour);
static int text_x_of(int has_badge);
static int line_width_of(int text_x);
static int next_slot_width(int line_width);
static int now_slot_width(int line_width);
static int clamp_index(int value, int low, int high);

lv_obj_t *ui_list_create(lv_obj_t *screen, const char *empty_title) {
  lv_obj_t *list = ui_panel(screen);
  lv_obj_set_user_data(list, LIST_MARKER);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, ROW_GAP, 0);
  lv_obj_set_style_pad_all(list, ui_px(4), 0);
  lv_obj_set_style_pad_top(list, 0, 0);
  lv_obj_set_style_pad_bottom(list, 0, 0);
  lv_obj_set_height(list, LIST_HEIGHT);
  lv_obj_t *empty = ui_empty_text_create(list);
  ui_empty_text_set(empty, empty_title, "");
  lv_obj_add_flag(empty, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_pos(empty, ui_px(-4), 0);
  return list;
}

void ui_list_set_rows(lv_obj_t *list, int count, const char *const *titles,
  const char *const *details, const char *const *badges, const char *const *detail_ends) {
  lv_obj_t *empty = ui_list_empty_text(list);
  for (int i = (int)lv_obj_get_child_count(list) - 1; i >= 0; i--) {
    lv_obj_t *child = lv_obj_get_child(list, i);
    if (child != empty) lv_obj_delete(child);
  }
  for (int i = 0; i < count; i++) {
    const char *detail = details ? details[i] : "";
    lv_obj_t *row = build_row(list, titles[i], detail, badges ? badges[i] : NULL);
    if (detail_ends && detail_ends[i][0]) add_detail_end(row, detail_ends[i]);
    if (badges) add_progress_bar(row);
    if (badges && details_expected && lone_name(row)) add_ghost_details(row, i);
    place_name(row);
  }
  if (count) lv_obj_add_flag(empty, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(empty, LV_OBJ_FLAG_HIDDEN);
}

int ui_list_count(lv_obj_t *list) {
  if (lv_obj_get_user_data(list) != LIST_MARKER) return 0;
  return (int)lv_obj_get_child_count(list) - 1;
}

void ui_list_set_room(lv_obj_t *list, int room) {
  if (lv_obj_get_style_y(list, 0) == CONTENT_Y + room) return;
  const int whole_rows = (CONTENT_HEIGHT - room + ROW_GAP) / (ROW_HEIGHT + ROW_GAP);
  lv_obj_set_y(list, CONTENT_Y + room);
  lv_obj_set_height(list, whole_rows * (ROW_HEIGHT + ROW_GAP) - ROW_GAP);
}

lv_obj_t *ui_list_empty_text(lv_obj_t *list) {
  return lv_obj_get_child(list, 0);
}

void ui_list_show_ghosts(lv_obj_t *list, int first_slot) {
  lv_obj_t *empty = ui_list_empty_text(list);
  lv_obj_t *ghosts = child_marked(empty, GHOST_MARKER);
  if (ghosts && ghosts_have_logos != ui_logos_shown()) {
    lv_obj_delete(ghosts);
    ghosts = NULL;
  }
  if (!ghosts) ghosts = build_ghosts(empty);
  if (ui_list_count(list)) ui_empty_text_set(empty, "", "");
  lv_obj_remove_flag(empty, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(ghosts, LV_OBJ_FLAG_HIDDEN);
  for (int slot = 0; slot < WHOLE_ROWS; slot++) {
    lv_obj_set_flag(lv_obj_get_child(ghosts, slot), LV_OBJ_FLAG_HIDDEN, slot < first_slot);
  }
}

void ui_list_hide_ghosts(lv_obj_t *list) {
  lv_obj_t *empty = ui_list_empty_text(list);
  lv_obj_t *ghosts = child_marked(empty, GHOST_MARKER);
  if (!ghosts) return;
  lv_obj_add_flag(ghosts, LV_OBJ_FLAG_HIDDEN);
  if (ui_list_count(list)) lv_obj_add_flag(empty, LV_OBJ_FLAG_HIDDEN);
}

void ui_list_expect_details(int expected) {
  details_expected = expected;
}

void ui_list_set_empty_text(lv_obj_t *list, const char *title, const char *detail) {
  ui_empty_text_set(ui_list_empty_text(list), title, detail);
}

void ui_list_focus(lv_obj_t *list, int row, int focused) {
  const int count = ui_list_count(list);
  for (int i = 0; i < count; i++) {
    ui_style_row(lv_obj_get_child(list, i + 1), focused && i == row);
  }
  if (row < count) ui_scroll_row_into_view(list, lv_obj_get_child(list, row + 1));
}

void ui_list_jump_to_row(lv_obj_t *list, int row) {
  if (row < 0 || row >= ui_list_count(list)) return;
  ui_scroll_row_into_view_now(list, lv_obj_get_child(list, row + 1));
}

void ui_list_set_progress(lv_obj_t *list, int row, int64_t elapsed, int64_t length) {
  if (row < 0 || row >= ui_list_count(list)) return;
  lv_obj_t *item = lv_obj_get_child(list, row + 1);
  lv_obj_t *bar = progress_bar_of(item);
  if (!bar) return;
  const int shown = length > 0 && elapsed >= 0;
  if (!shown) {
    lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
    place_name(item);
    return;
  }
  const int width = lv_obj_get_style_width(bar, 0);
  const int64_t clamped = elapsed < length ? elapsed : length;
  lv_bar_set_value(bar, (int32_t)(clamped * width / length), LV_ANIM_OFF);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
  place_name(item);
}

void ui_list_mark_recording(lv_obj_t *list, int row) {
  if (row < 0 || row >= ui_list_count(list)) return;
  lv_obj_t *item = lv_obj_get_child(list, row + 1);
  lv_obj_t *name = name_of(item);
  if (!name) return;
  const int name_x = lv_obj_get_style_x(name, 0);
  const int name_top = name_top_of(item);
  const int shift = RECORD_DOT_SIZE + RECORD_DOT_GAP;
  const int line_height = lv_font_get_line_height(ui_fonts.section);
  lv_obj_t *dot = ui_record_dot(item);
  lv_obj_set_user_data(dot, DOT_MARKER);
  lv_obj_align(dot, LV_ALIGN_TOP_LEFT, name_x, name_top + (line_height - RECORD_DOT_SIZE) / 2);
  lv_obj_set_width(name, lv_obj_get_style_width(name, 0) - shift);
  lv_obj_align(name, LV_ALIGN_TOP_LEFT, name_x + shift, name_top);
  lv_obj_t *bar = progress_bar_of(item);
  if (bar) colour_progress(bar, COLOUR_RECORD);
}

void ui_list_mark_window(lv_obj_t *list, int row) {
  if (row < 0 || row >= ui_list_count(list)) return;
  lv_obj_t *item = lv_obj_get_child(list, row + 1);
  lv_obj_t *name = name_of(item);
  if (!name) return;
  const int name_x = lv_obj_get_style_x(name, 0);
  const int shift = WINDOW_MARK_SIZE + WINDOW_MARK_GAP;
  lv_obj_t *mark = ui_glyph_create(item, WINDOW_MARK_SIZE);
  ui_glyph_set(mark, UI_GLYPH_PIP, 0);
  lv_obj_set_style_text_color(mark, lv_color_hex(COLOUR_TEXT_2), 0);
  lv_obj_set_style_text_color(mark, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  lv_obj_add_flag(mark, WINDOW_MARK_FLAG);
  lv_obj_set_x(mark, name_x);
  lv_obj_set_width(name, lv_obj_get_style_width(name, 0) - shift);
  lv_obj_set_x(name, name_x + shift);
  place_name(item);
}

void ui_list_mark_stream(lv_obj_t *list, int row, const char *title) {
  if (row < 0 || row >= ui_list_count(list)) return;
  lv_obj_t *item = lv_obj_get_child(list, row + 1);
  lv_obj_t *name = name_of(item);
  if (!name) return;
  const int room = lv_obj_get_style_width(name, 0) - STREAM_MARK_SIZE - STREAM_MARK_GAP;
  char fitted[UI_LONG_TEXT * 2];
  ui_text_fit(fitted, sizeof fitted, name, title, room, 1);
  lv_label_set_text(name, fitted);
  lv_point_t size;
  lv_text_get_size(&size, fitted, ui_fonts.section, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_obj_t *mark = ui_glyph_create(item, STREAM_MARK_SIZE);
  ui_glyph_set(mark, UI_GLYPH_GLOBE, 0);
  lv_obj_set_style_text_color(mark, lv_color_hex(COLOUR_TEXT_3), 0);
  lv_obj_set_style_text_color(mark, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  lv_obj_add_flag(mark, STREAM_MARK_FLAG);
  lv_obj_set_x(mark, lv_obj_get_style_x(name, 0) + size.x + STREAM_MARK_GAP);
  place_name(item);
}

static lv_obj_t *build_row(lv_obj_t *list, const char *title, const char *detail, const char *badge) {
  lv_obj_t *row = lv_obj_create(list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, CONTENT_WIDTH - ui_px(8), ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, ui_px(20), 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  ui_style_row(row, 0);
  const int text_x = text_x_of(badge != NULL);
  if (badge) add_badge(row, badge);
  lv_obj_t *name = build_line(row, ui_fonts.section, COLOUR_TEXT_1, title);
  lv_obj_set_user_data(name, NAME_MARKER);
  lv_obj_set_width(name, line_width_of(text_x));
  lv_obj_align(name, LV_ALIGN_TOP_LEFT, text_x, NAME_TOP);
  lv_obj_t *line = build_line(row, ui_fonts.meta, COLOUR_TEXT_2, detail);
  lv_obj_set_user_data(line, DETAIL_MARKER);
  lv_obj_set_width(line, line_width_of(text_x));
  lv_obj_align(line, LV_ALIGN_TOP_LEFT, text_x, NOW_TOP);
  return row;
}

static lv_obj_t *build_ghosts(lv_obj_t *empty) {
  lv_obj_t *ghosts = lv_obj_create(empty);
  lv_obj_remove_style_all(ghosts);
  lv_obj_set_user_data(ghosts, GHOST_MARKER);
  ghosts_have_logos = ui_logos_shown();
  lv_obj_set_size(ghosts, CONTENT_WIDTH, LIST_HEIGHT);
  lv_obj_remove_flag(ghosts, LV_OBJ_FLAG_SCROLLABLE);
  for (int slot = 0; slot < WHOLE_ROWS; slot++) build_ghost_row(ghosts, slot);
  return ghosts;
}

static void build_ghost_row(lv_obj_t *ghosts, int slot) {
  const struct ghost_words *words = &ghost_words[slot % GHOST_ROWS];
  lv_obj_t *row = build_row(ghosts, words->name, words->now, words->number);
  lv_obj_set_pos(row, ui_px(4), slot * (ROW_HEIGHT + ROW_GAP));
  add_detail_end(row, words->next);
  lv_obj_t *labels[] = {lv_obj_get_child(row, 0), name_of(row), child_marked(row, DETAIL_MARKER),
    child_marked(row, DETAIL_END_MARKER)};
  lv_obj_update_layout(row);
  if (ghosts_have_logos) ghost_logo(row);
  else ghost_text(row, labels[0], COLOUR_SURFACE_3);
  for (int i = 1; i < 4; i++) ghost_text(row, labels[i], i == 1 ? COLOUR_SURFACE_3 : COLOUR_SURFACE_2);
  ghost_bar(row);
  for (int i = 0; i < 4; i++) lv_obj_delete(labels[i]);
}

static void add_ghost_details(lv_obj_t *row, int slot) {
  const struct ghost_words *words = &ghost_words[slot % GHOST_ROWS];
  lv_obj_t *now = child_marked(row, DETAIL_MARKER);
  const int line_width = lv_obj_get_style_width(now, 0);
  lv_label_set_text(now, words->now);
  lv_obj_t *bar = progress_bar_of(row);
  lv_obj_move_to_index(bar, 0);
  add_detail_end(row, words->next);
  lv_obj_t *next = child_marked(row, DETAIL_END_MARKER);
  lv_obj_update_layout(row);
  ghost_text(row, now, COLOUR_SURFACE_2);
  ghost_text(row, next, COLOUR_SURFACE_2);
  ghost_bar(row);
  lv_label_set_text(now, "");
  lv_obj_set_width(now, line_width);
  lv_obj_delete(next);
}

static void ghost_text(lv_obj_t *row, lv_obj_t *label, uint32_t colour) {
  const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
  const int at_right = lv_obj_get_style_text_align(label, 0) == LV_TEXT_ALIGN_RIGHT;
  lv_point_t size;
  lv_text_get_size(&size, lv_label_get_text(label), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  const int width = LV_MIN(size.x, lv_obj_get_width(label));
  lv_obj_t *box = ghost_box(row, colour);
  lv_obj_set_size(box, width, ui_capital_height(font));
  lv_obj_set_pos(box, lv_obj_get_x(label) + (at_right ? lv_obj_get_width(label) - width : 0),
    lv_obj_get_y(label) + ui_capital_top(font));
}

static void ghost_logo(lv_obj_t *row) {
  lv_obj_t *box = ghost_box(row, COLOUR_SURFACE_3);
  lv_obj_set_size(box, ui_px(UI_LOGO_ROW_WIDTH), ui_px(UI_LOGO_ROW_HEIGHT));
  lv_obj_align(box, LV_ALIGN_LEFT_MID, LOGO_LEFT, 0);
}

static void ghost_bar(lv_obj_t *row) {
  const int text_x = text_x_of(1);
  lv_obj_t *box = ghost_box(row, COLOUR_SURFACE_2);
  lv_obj_set_style_radius(box, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_size(box, now_slot_width(line_width_of(text_x)), BAR_HEIGHT);
  lv_obj_set_pos(box, text_x, BAR_TOP);
}

static lv_obj_t *ghost_box(lv_obj_t *row, uint32_t colour) {
  lv_obj_t *box = lv_obj_create(row);
  lv_obj_remove_style_all(box);
  lv_obj_set_user_data(box, GHOST_MARKER);
  lv_obj_set_style_radius(box, GHOST_RADIUS, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_20, LV_STATE_USER_1);
  lv_obj_set_style_bg_color(box, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  return box;
}

static lv_obj_t *build_line(lv_obj_t *row, const lv_font_t *font, uint32_t colour,
  const char *text) {
  lv_obj_t *label = ui_text(row, font, colour, text);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(label, lv_font_get_line_height(font));
  return label;
}

static void add_badge(lv_obj_t *row, const char *badge) {
  const lv_image_dsc_t *logo = ui_logo_of(atoi(badge), UI_LOGO_ROW);
  if (!logo) {
    lv_obj_t *number = ui_text(row, ui_fonts.section, COLOUR_PRIMARY, badge);
    lv_obj_align(number, LV_ALIGN_LEFT_MID, 0, 0);
    return;
  }
  lv_obj_t *image = lv_image_create(row);
  lv_image_set_src(image, logo);
  lv_obj_set_size(image, ui_px(UI_LOGO_ROW_WIDTH), ui_px(UI_LOGO_ROW_HEIGHT));
  lv_obj_align(image, LV_ALIGN_LEFT_MID, LOGO_LEFT, 0);
  lv_obj_set_style_image_recolor(image, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, LV_STATE_USER_1);
}

static void add_detail_end(lv_obj_t *row, const char *text) {
  lv_obj_t *line = lv_obj_get_child(row, (int32_t)lv_obj_get_child_count(row) - 1);
  const int line_width = lv_obj_get_style_width(line, 0);
  const int slot_width = next_slot_width(line_width);
  const int right_edge = lv_obj_get_style_x(line, 0) + line_width;
  lv_obj_set_width(line, now_slot_width(line_width));
  lv_obj_t *end = build_line(row, ui_fonts.meta, COLOUR_TEXT_3, text);
  lv_obj_set_user_data(end, DETAIL_END_MARKER);
  lv_obj_set_width(end, slot_width);
  lv_obj_set_style_text_align(end, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(end, LV_ALIGN_TOP_LEFT, right_edge - slot_width, NOW_TOP);
}

static void add_progress_bar(lv_obj_t *row) {
  const int text_x = text_x_of(1);
  const int width = now_slot_width(line_width_of(text_x));
  lv_obj_t *bar = lv_bar_create(row);
  lv_obj_set_size(bar, width, BAR_HEIGHT);
  lv_obj_align(bar, LV_ALIGN_TOP_LEFT, text_x, BAR_TOP);
  lv_bar_set_range(bar, 0, width);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_ON_PRIMARY),
    LV_PART_MAIN | LV_STATE_USER_1);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *progress_bar_of(lv_obj_t *row) {
  const uint32_t count = lv_obj_get_child_count(row);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(row, (int32_t)i);
    if (lv_obj_check_type(child, &lv_bar_class)) return child;
  }
  return NULL;
}

static lv_obj_t *name_of(lv_obj_t *row) {
  return child_marked(row, NAME_MARKER);
}

static lv_obj_t *window_mark_of(lv_obj_t *row) {
  return child_flagged(row, WINDOW_MARK_FLAG);
}

static lv_obj_t *child_flagged(lv_obj_t *row, lv_obj_flag_t flag) {
  const uint32_t count = lv_obj_get_child_count(row);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(row, (int32_t)i);
    if (lv_obj_has_flag(child, flag)) return child;
  }
  return NULL;
}

static lv_obj_t *child_marked(lv_obj_t *row, void *marker) {
  const uint32_t count = lv_obj_get_child_count(row);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(row, (int32_t)i);
    if (lv_obj_get_user_data(child) == marker) return child;
  }
  return NULL;
}

static int name_top_of(lv_obj_t *row) {
  if (!lone_name(row)) return NAME_TOP;
  return (ROW_HEIGHT - lv_font_get_line_height(ui_fonts.section)) / 2;
}

static int lone_name(lv_obj_t *row) {
  lv_obj_t *detail = child_marked(row, DETAIL_MARKER);
  lv_obj_t *bar = progress_bar_of(row);
  const int detail_shown = detail && lv_label_get_text(detail)[0];
  const int bar_shown = bar && !lv_obj_has_flag(bar, LV_OBJ_FLAG_HIDDEN);
  return !detail_shown && !bar_shown && !child_marked(row, DETAIL_END_MARKER) &&
    !child_marked(row, GHOST_MARKER);
}

static void place_name(lv_obj_t *row) {
  lv_obj_t *name = name_of(row);
  if (!name) return;
  const int top = name_top_of(row);
  lv_obj_t *dot = child_marked(row, DOT_MARKER);
  const int line_height = lv_font_get_line_height(ui_fonts.section);
  if (dot) lv_obj_set_y(dot, top + (line_height - RECORD_DOT_SIZE) / 2);
  lv_obj_t *window = window_mark_of(row);
  if (window) lv_obj_set_y(window, top + (line_height - WINDOW_MARK_SIZE) / 2);
  lv_obj_t *stream = child_flagged(row, STREAM_MARK_FLAG);
  const int capital_centre = line_height / 2 + ui_capital_centre_offset(ui_fonts.section);
  if (stream) lv_obj_set_y(stream, top + capital_centre - STREAM_MARK_SIZE / 2);
  lv_obj_set_y(name, top);
}

static void colour_progress(lv_obj_t *bar, uint32_t colour) {
  lv_obj_set_style_bg_color(bar, lv_color_hex(colour), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(bar, lv_color_hex(colour), LV_PART_INDICATOR | LV_STATE_USER_1);
}


static int text_x_of(int has_badge) {
  if (!has_badge) return 0;
  return ui_logos_shown() ? LOGO_BADGE_WIDTH : BADGE_WIDTH;
}

static int line_width_of(int text_x) {
  return CONTENT_WIDTH - ui_px(60) - text_x;
}

static int next_slot_width(int line_width) {
  return line_width * 2 / 5;
}

static int now_slot_width(int line_width) {
  return line_width - next_slot_width(line_width) - TEXT_GAP;
}

int ui_page_step_channel_keys(enum ui_key key) {
  if (key == UI_KEY_CHANNEL_UP) return -1;
  return key == UI_KEY_CHANNEL_DOWN ? 1 : 0;
}

int ui_page_step(enum ui_key key) {
  if (key == UI_KEY_REWIND) return -1;
  if (key == UI_KEY_FAST_FORWARD) return 1;
  return ui_page_step_channel_keys(key);
}

struct ui_page_spot ui_page_turn(struct ui_page_spot at, int count, int shown, int step) {
  if (count <= 0) return at;
  const int last_top = count > shown ? count - shown : 0;
  const int top = clamp_index(at.top + step * shown, 0, last_top);
  if (top == at.top) return (struct ui_page_spot){step > 0 ? count - 1 : 0, top};
  return (struct ui_page_spot){clamp_index(at.row + top - at.top, 0, count - 1), top};
}

int ui_list_page(lv_obj_t *list, int row, int step) {
  const struct ui_scroll_rows rows = {.container = list, .first_child = 1,
    .count = ui_list_count(list)};
  return ui_scroll_page(&rows, row, step);
}

int ui_list_paged(lv_obj_t *list) {
  return ui_list_count(list) > WHOLE_ROWS;
}

static int clamp_index(int value, int low, int high) {
  if (value < low) return low;
  return value > high ? high : value;
}

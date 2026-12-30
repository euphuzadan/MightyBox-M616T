#include <stdio.h>
#include <string.h>
#include "ui_media_internal.h"
#include "ui_radio_rules.h"

#define BLOCK_WIDTH ui_px(600)
#define EDGE_INSET ui_px(96)
#define MARK_WIDTH ui_px(128)
#define MARK_INNER_GAP ui_px(10)
#define NOTE_SIZE ui_px(30)
#define ICON_DROP ui_px(2)
#define MARK_CONTENT_DROP_PX 1
#define MARK_HEIGHT ui_px(56)
#define MARK_GAP ui_px(20)
#define TEXT_WIDTH (BLOCK_WIDTH - MARK_WIDTH - MARK_GAP)
#define REASON_LINES 2
#define LINE_GAP ui_px(6)
#define PROGRESS_HEIGHT ui_px(4)
#define PROGRESS_STEPS 1000
#define FITTED_SIZE 512
#define TICK_MS 1000
#define WINDOW_CLEARANCE ui_px(26)

#define REST_NAME 0xa9b4be
#define REST_TITLE 0x8d9aa7
#define REST_DETAIL 0x5d6873
#define REST_NUMBER 0x3fa08c
#define REST_MARK 0x141c24
#define REST_TRACK 0x1c2630
#define REST_FILL 0x3a8f7e
#define DIM_NAME 0x3a424b
#define DIM_TITLE 0x323941
#define DIM_DETAIL 0x272d33
#define DIM_NUMBER 0x1f4a41
#define DIM_MARK 0x0b0f13
#define DIM_TRACK 0x0f1418
#define DIM_FILL 0x1b3a34
#define LOGO_DIM_OPA LV_OPA_70

struct look_colours {
  uint32_t name;
  uint32_t title;
  uint32_t detail;
  uint32_t number;
  uint32_t mark;
  uint32_t track;
  uint32_t fill;
};

static const struct look_colours rest_colours = {
  REST_NAME, REST_TITLE, REST_DETAIL, REST_NUMBER, REST_MARK, REST_TRACK, REST_FILL,
};
static const struct look_colours dim_colours = {
  DIM_NAME, DIM_TITLE, DIM_DETAIL, DIM_NUMBER, DIM_MARK, DIM_TRACK, DIM_FILL,
};

static lv_obj_t *backdrop;
static lv_obj_t *block;
static lv_obj_t *mark;
static lv_obj_t *mark_number;
static lv_obj_t *mark_logo;
static lv_obj_t *mark_icon;
static lv_obj_t *mark_note;
static lv_obj_t *column;
static lv_obj_t *name;
static lv_obj_t *title;
static lv_obj_t *progress;
static lv_obj_t *next;
static lv_timer_t *tick_timer;
static struct ui_radio_view shown;
static struct ui_radio_timing timing = {
  UI_RADIO_MOVE_EVERY_MINUTE, UI_RADIO_DIM_2_MINUTES, UI_RADIO_BLACK_15_MINUTES,
};
static enum ui_radio_look look = UI_RADIO_LOOK_REST;
static uint32_t idle_since_ms;
static uint32_t moving_since_ms;
static int details_wanted;

static lv_obj_t *build_mark(lv_obj_t *parent);
static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font);
static void tick(lv_timer_t *timer);
static void apply_look(enum ui_radio_look next_look);
static void paint(const struct look_colours *colours, int dimmed);
static void place_block(void);
static struct ui_radio_keep_out window_keep_out(void);
static void draw_backdrop(lv_event_t *event);
static void centre_name_on_mark(void);
static void fit_column_to_text(void);
static int widest_text(void);
static void set_column_width(int width);
static int has_programme_lines(void);
static void build_mark_icon(void);
static void timing_changed(void);
static void repaint(void);
static void fill_texts(void);
static void show_music_mark(int music);
static void set_fitted(lv_obj_t *label, const char *text, int lines);
static void refresh_progress(void);
static int seconds_since(uint32_t then_ms);

void ui_radio_create(lv_obj_t *screen) {
  backdrop = lv_obj_create(screen);
  lv_obj_remove_style_all(backdrop);
  lv_obj_set_size(backdrop, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_add_event_cb(backdrop, draw_backdrop, LV_EVENT_DRAW_MAIN, NULL);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_CLICKABLE);
  block = lv_obj_create(backdrop);
  lv_obj_remove_style_all(block);
  lv_obj_set_size(block, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_remove_flag(block, LV_OBJ_FLAG_SCROLLABLE);
  mark = build_mark(block);
  build_mark_icon();
  column = lv_obj_create(block);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_pos(column, MARK_WIDTH + MARK_GAP, 0);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, LINE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  name = build_line(column, ui_fonts.title);
  title = build_line(column, ui_fonts.body);
  progress = lv_bar_create(column);
  lv_obj_set_size(progress, 1, PROGRESS_HEIGHT);
  lv_bar_set_range(progress, 0, PROGRESS_STEPS);
  lv_obj_set_style_radius(progress, PROGRESS_HEIGHT / 2, 0);
  lv_obj_set_style_radius(progress, PROGRESS_HEIGHT / 2, LV_PART_INDICATOR);
  lv_obj_set_style_anim_duration(progress, 0, 0);
  next = build_line(column, ui_fonts.meta);
  lv_label_set_long_mode(next, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_max_width(next, TEXT_WIDTH, 0);
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  repaint();
}

void ui_radio_show(const struct ui_radio_view *view, int details) {
  const int fresh = lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN) ||
    strcmp(view->number, shown.number) != 0;
  shown = *view;
  if (details && !details_wanted) idle_since_ms = lv_tick_get();
  details_wanted = details;
  fill_texts();
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  if (fresh) {
    idle_since_ms = lv_tick_get();
    moving_since_ms = idle_since_ms;
    look = UI_RADIO_LOOK_BLACK;
    apply_look(UI_RADIO_LOOK_REST);
  }
  if (!tick_timer) tick_timer = lv_timer_create(tick, TICK_MS, NULL);
  tick(NULL);
}

void ui_radio_hide(void) {
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  memset(&shown, 0, sizeof shown);
  if (tick_timer) lv_timer_delete(tick_timer);
  tick_timer = NULL;
}

int ui_radio_showing(void) {
  return !lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

int ui_radio_take_key(void) {
  if (!ui_radio_showing()) return 0;
  const int woke = details_wanted && look != UI_RADIO_LOOK_REST;
  idle_since_ms = lv_tick_get();
  if (woke) apply_look(UI_RADIO_LOOK_REST);
  return woke;
}

enum ui_radio_look ui_radio_look(void) {
  return look;
}

lv_obj_t *ui_radio_name_label(void) {
  return name;
}

lv_obj_t *ui_radio_block(void) {
  return block;
}

lv_obj_t *ui_radio_mark(void) {
  return mark;
}

void ui_set_radio_move(int choice) {
  timing.move = ui_radio_move_checked(choice);
  timing_changed();
}

void ui_set_radio_dim(int choice) {
  timing.dim = ui_radio_dim_checked(choice);
  timing_changed();
}

void ui_set_radio_black(int choice) {
  timing.black = ui_radio_black_checked(choice);
  timing_changed();
}

struct ui_radio_timing ui_radio_timing_now(void) {
  return timing;
}

enum ui_radio_place ui_radio_place_now(void) {
  return ui_radio_place_at(timing, seconds_since(moving_since_ms));
}

static void timing_changed(void) {
  ui_settings_show_radio_timing(timing);
  if (!ui_radio_showing()) return;
  idle_since_ms = lv_tick_get();
  moving_since_ms = idle_since_ms;
  tick(NULL);
}

static lv_obj_t *build_mark(lv_obj_t *parent) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, MARK_WIDTH, MARK_HEIGHT);
  lv_obj_set_style_radius(box, ui_px(10), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(box, MARK_INNER_GAP, 0);
  lv_obj_set_style_pad_top(box, 2 * MARK_CONTENT_DROP_PX, 0);
  mark_number = ui_text(box, ui_fonts.section, REST_NUMBER, "");
  mark_logo = lv_image_create(box);
  lv_obj_add_flag(mark_logo, LV_OBJ_FLAG_HIDDEN);
  return box;
}

static void build_mark_icon(void) {
  mark_icon = ui_radio_icon_create(mark);
  lv_obj_move_to_index(mark_icon, 0);
  const int lift = ui_capital_centre_offset(ui_fonts.section) - ui_radio_icon_body_offset();
  lv_obj_set_style_translate_y(mark_icon, lift + ICON_DROP, 0);
  mark_note = ui_media_icon_create(mark, NOTE_SIZE, REST_NUMBER);
  ui_media_icon_set(mark_note, UI_MEDIA_ICON_MUSIC);
  lv_obj_set_style_translate_y(mark_note, -MARK_CONTENT_DROP_PX, 0);
}

static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font) {
  lv_obj_t *label = ui_text(parent, font, REST_TITLE, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(label, LV_SIZE_CONTENT);
  return label;
}

static void tick(lv_timer_t *timer) {
  (void)timer;
  if (!ui_radio_showing()) return;
  const enum ui_radio_look wanted = details_wanted
    ? ui_radio_look_after(timing, seconds_since(idle_since_ms))
    : UI_RADIO_LOOK_BLACK;
  apply_look(wanted);
  refresh_progress();
  place_block();
}

static void apply_look(enum ui_radio_look next_look) {
  if (next_look == look) return;
  look = next_look;
  if (look == UI_RADIO_LOOK_BLACK) {
    lv_obj_add_flag(block, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(block, LV_OBJ_FLAG_HIDDEN);
  repaint();
}

static void repaint(void) {
  const int dimmed = look == UI_RADIO_LOOK_DIMMED;
  paint(dimmed ? &dim_colours : &rest_colours, dimmed);
}

static void paint(const struct look_colours *colours, int dimmed) {
  lv_obj_set_style_text_color(name, lv_color_hex(colours->name), 0);
  lv_obj_set_style_text_color(title, lv_color_hex(colours->title), 0);
  lv_obj_set_style_text_color(next, lv_color_hex(colours->detail), 0);
  lv_obj_set_style_text_color(mark_number, lv_color_hex(colours->number), 0);
  ui_radio_icon_colour(mark_icon, colours->number);
  lv_obj_set_style_text_color(mark_note, lv_color_hex(colours->number), 0);
  lv_obj_set_style_bg_color(mark, lv_color_hex(colours->mark), 0);
  lv_obj_set_style_bg_color(progress, lv_color_hex(colours->track), 0);
  lv_obj_set_style_bg_opa(progress, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(progress, lv_color_hex(colours->fill), LV_PART_INDICATOR);
  lv_obj_set_style_image_recolor(mark_logo, lv_color_hex(0x000000), 0);
  lv_obj_set_style_image_recolor_opa(mark_logo, dimmed ? LOGO_DIM_OPA : LV_OPA_TRANSP, 0);
}

static void place_block(void) {
  fit_column_to_text();
  centre_name_on_mark();
  lv_obj_update_layout(block);
  const struct ui_radio_frame frame = {
    .screen_width = SCREEN_WIDTH, .screen_height = SCREEN_HEIGHT,
    .block_width = lv_obj_get_width(block), .block_height = lv_obj_get_height(block),
    .side_inset = EDGE_INSET, .top_inset = EDGE_INSET,
    .bottom_limit = SCREEN_HEIGHT - EDGE_INSET,
  };
  const enum ui_radio_place place = ui_radio_place_clear_of(ui_radio_place_now(), frame,
    window_keep_out());
  const struct ui_radio_spot spot = ui_radio_spot_of(place, frame);
  lv_obj_set_pos(block, spot.x, spot.y);
}

int ui_radio_block_area(lv_area_t *area) {
  return ui_object_area(block, area);
}

static struct ui_radio_keep_out window_keep_out(void) {
  lv_area_t window;
  if (!ui_pip_video_area(&window)) return (struct ui_radio_keep_out){0, 0, 0, 0};
  return (struct ui_radio_keep_out){window.x1 - WINDOW_CLEARANCE, window.y1 - WINDOW_CLEARANCE,
    lv_area_get_width(&window) + 2 * WINDOW_CLEARANCE,
    lv_area_get_height(&window) + 2 * WINDOW_CLEARANCE};
}

static void draw_backdrop(lv_event_t *event) {
  lv_area_t area;
  lv_obj_get_coords(lv_event_get_target_obj(event), &area);
  lv_draw_rect_dsc_t fill;
  lv_draw_rect_dsc_init(&fill);
  fill.bg_color = lv_color_black();
  ui_pip_draw_around(lv_event_get_layer(event), &fill, &area);
}

static void fit_column_to_text(void) {
  if (has_programme_lines()) {
    set_column_width(TEXT_WIDTH);
    lv_obj_set_width(block, BLOCK_WIDTH);
    lv_obj_update_layout(block);
    return;
  }
  set_column_width(LV_SIZE_CONTENT);
  lv_obj_set_width(block, LV_SIZE_CONTENT);
  lv_obj_set_width(progress, 1);
  lv_obj_update_layout(column);
  lv_obj_set_width(progress, widest_text());
  lv_obj_update_layout(block);
}

static void set_column_width(int width) {
  lv_obj_t *const parts[] = {column, name, title, next, progress};
  for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) lv_obj_set_width(parts[i], width);
}

static int widest_text(void) {
  lv_obj_t *const lines[] = {name, title, next};
  int widest = 1;
  for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
    if (lv_obj_has_flag(lines[i], LV_OBJ_FLAG_HIDDEN)) continue;
    const int width = lv_obj_get_width(lines[i]);
    if (width > widest) widest = width;
  }
  return widest;
}

static void centre_name_on_mark(void) {
  lv_obj_update_layout(column);
  const int spare = MARK_HEIGHT - lv_obj_get_height(column);
  const int drop = has_programme_lines() || spare < 0 ? 0 : spare / 2;
  lv_obj_set_y(column, drop);
}

static int has_programme_lines(void) {
  return !lv_obj_has_flag(title, LV_OBJ_FLAG_HIDDEN) ||
    !lv_obj_has_flag(next, LV_OBJ_FLAG_HIDDEN) ||
    !lv_obj_has_flag(progress, LV_OBJ_FLAG_HIDDEN);
}

static void fill_texts(void) {
  lv_label_set_text(mark_number, shown.number);
  if (shown.logo) {
    lv_image_set_src(mark_logo, shown.logo);
    lv_obj_remove_flag(mark_logo, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mark_number, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(mark_logo, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(mark_number, LV_OBJ_FLAG_HIDDEN);
  }
  show_music_mark(shown.music);
  set_fitted(name, shown.name, 1);
  set_fitted(title, shown.title, 1);
  set_fitted(next, shown.next, shown.next_is_reason ? REASON_LINES : 1);
  if (shown.title[0]) lv_obj_remove_flag(title, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(title, LV_OBJ_FLAG_HIDDEN);
  if (shown.next[0]) lv_obj_remove_flag(next, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(next, LV_OBJ_FLAG_HIDDEN);
  refresh_progress();
}

static void show_music_mark(int music) {
  if (music) {
    lv_obj_remove_flag(mark_note, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mark_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mark_number, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_add_flag(mark_note, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(mark_icon, LV_OBJ_FLAG_HIDDEN);
}

static void set_fitted(lv_obj_t *label, const char *text, int lines) {
  char fitted[FITTED_SIZE];
  ui_text_fit(fitted, sizeof fitted, label, text, TEXT_WIDTH, lines);
  lv_label_set_text(label, fitted);
}

static void refresh_progress(void) {
  if (shown.music) {
    const int64_t length = LV_MAX(shown.length_seconds, 1);
    const int64_t at = shown.length_seconds > 0 ? LV_MIN(shown.position_seconds, length) : 0;
    lv_obj_remove_flag(progress, LV_OBJ_FLAG_HIDDEN);
    lv_bar_set_value(progress, (int32_t)(at * PROGRESS_STEPS / length), LV_ANIM_OFF);
    return;
  }
  const int64_t length = shown.stop - shown.start;
  const int64_t now = ui_guide_now();
  const int airing = shown.start > 0 && length > 0 && now >= shown.start && now < shown.stop;
  if (!airing) {
    lv_obj_add_flag(progress, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(progress, LV_OBJ_FLAG_HIDDEN);
  lv_bar_set_value(progress, (int32_t)((now - shown.start) * PROGRESS_STEPS / length),
    LV_ANIM_OFF);
}

static int seconds_since(uint32_t then_ms) {
  return (int)(lv_tick_elaps(then_ms) / 1000);
}

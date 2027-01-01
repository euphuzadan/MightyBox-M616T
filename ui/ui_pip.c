#include <stdio.h>
#include "ui_internal.h"

#define WINDOW_WIDTH ui_px(small_window ? UI_PIP_SMALL_WIDTH : UI_PIP_WIDTH)
#define WINDOW_HEIGHT ui_px(small_window ? UI_PIP_SMALL_HEIGHT : UI_PIP_HEIGHT)
#define LABEL_WIDTH ui_px(UI_PIP_WIDTH)
#define OUTLINE_WIDTH ui_px(2)
#define SPAN_GAP ui_px(24)
#define MARK_SIZE ui_px(40)
#define MARK_GLYPH ui_px(28)
#define MARK_INSET ui_px(10)
#define LABEL_GAP ui_px(10)
#define LABEL_PAD ui_px(16)
#define LABEL_ROW_GAP ui_px(10)
#define LABEL_HINT_GAP ui_px(20)
#define LABEL_INNER_WIDTH (LABEL_WIDTH - 2 * LABEL_PAD)
#define HINT_COLUMN_WIDTH ((LABEL_INNER_WIDTH - LABEL_HINT_GAP) / 2)
#define SHADOW_WIDTH ui_px(40)
#define SHADOW_SPREAD ui_px(6)
#define SHADOW_OFFSET ui_px(4)
#define LIGHT_FRAME_OPACITY LV_OPA_60
#define MARK_OPACITY LV_OPA_70
#define SIDE_BARS 2
#define SIDE_BAR_WIDTH ((WINDOW_WIDTH - WINDOW_HEIGHT * 4 / 3) / 2)

static lv_obj_t *side_bars[SIDE_BARS];
static int narrow_picture;
static int small_window;
static lv_obj_t *shadow;
static lv_obj_t *frame;
static lv_obj_t *mark;
static lv_obj_t *mark_glyph;
static lv_obj_t *big_outline;
static lv_obj_t *big_mark;
static lv_obj_t *label;
static lv_obj_t *label_hints;
static struct ui_pip_view shown;
static const char *swap_word = "Swap sizes";
static const char *focus_word = "Focus other";
static int label_wanted;
static enum { NOT_COVERED, COVERED_FOR_WAIT, COVERED_FOR_SWAP } covered;

static void build(lv_obj_t *screen);
static void build_side_bars(lv_obj_t *screen);
static void place_side_bars(void);
static int side_bar_width(void);
static void build_mark(lv_obj_t *screen);
static void build_label(lv_obj_t *screen);
static void build_big_focus(lv_obj_t *screen);
static lv_obj_t *speaker_disc(lv_obj_t *screen, lv_obj_t **glyph);
static void place_big_mark(void);
static int big_focus_drawn(void);
static void place(void);
static void size_window(void);
static int label_x(void);
static void style_frame(void);
static void set_covered(int cover);
static void fill_label(void);
static int frame_drawn(void);
static int outline_drawn(void);
static int outline_marks_focus(void);
static int speaker_follows_focus(void);
static int mark_drawn(void);
static int window_x(void);
static int window_y(void);
static int on_left(void);
static int on_bottom(void);
static void draw_clipped(lv_layer_t *layer, const lv_draw_rect_dsc_t *dsc, const lv_area_t *area,
  lv_area_t band);
static void show_object(lv_obj_t *object, int visible);
static struct ui_pip_edge edge_of(lv_obj_t *object);

void ui_pip_create(lv_obj_t *screen) {
  build(screen);
  ui_pip_refresh(0);
}

void ui_pip_show(const struct ui_pip_view *view) {
  shown = *view;
  fill_label();
  place();
  style_frame();
  ui_pip_refresh(label_wanted);
  ui_pip_changed();
}

void ui_pip_refresh(int labelled) {
  label_wanted = labelled;
  if (!frame) return;
  const int visible = shown.open && ui_watching();
  for (int i = 0; i < SIDE_BARS; i++) show_object(side_bars[i], visible && narrow_picture);
  show_object(shadow, visible && shown.frame == UI_PIP_FRAME_SHADOW);
  show_object(frame, visible && frame_drawn());
  show_object(mark, visible && mark_drawn());
  show_object(label, visible && labelled);
  show_object(big_outline, visible && big_focus_drawn());
  show_object(big_mark, visible && !shown.focused && speaker_follows_focus());
}

void ui_pip_set_window_bars(int narrow) {
  if (narrow_picture == (narrow != 0)) return;
  narrow_picture = narrow != 0;
  ui_pip_refresh(label_wanted);
  lv_obj_invalidate(lv_screen_active());
}

void ui_pip_set_small(int small) {
  if (small_window == (small != 0)) return;
  small_window = small != 0;
  if (!frame) return;
  place();
  ui_pip_refresh(label_wanted);
  ui_pip_changed();
  lv_obj_invalidate(lv_screen_active());
}

void ui_pip_cover_window(void) {
  set_covered(COVERED_FOR_WAIT);
}

void ui_pip_cover_for_swap(void) {
  if (!covered) set_covered(COVERED_FOR_SWAP);
}

void ui_pip_keep_covered(void) {
  if (!covered) set_covered(COVERED_FOR_WAIT);
}

void ui_pip_show_window_picture(void) {
  set_covered(NOT_COVERED);
}

int ui_pip_video_area(lv_area_t *area) {
  if (!shown.open) return 0;
  area->x1 = window_x();
  area->y1 = window_y();
  area->x2 = area->x1 + WINDOW_WIDTH - 1;
  area->y2 = area->y1 + WINDOW_HEIGHT - 1;
  return 1;
}

void ui_pip_set_hint_words(const char *swap, const char *focus) {
  swap_word = swap;
  focus_word = focus;
  if (frame) fill_label();
}

int ui_pip_label_area(lv_area_t *area) {
  if (!shown.open || !label || lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) return 0;
  lv_obj_update_layout(label);
  lv_obj_get_coords(label, area);
  return 1;
}

int ui_pip_side(int bottom) {
  if (!shown.open || on_bottom() != (bottom != 0)) return 0;
  return on_left() ? -1 : 1;
}

int ui_pip_span_shift(int bottom) {
  const int side = ui_pip_side(bottom);
  if (!side) return 0;
  const int span_left = side < 0
    ? window_x() + ui_px(UI_PIP_WIDTH) + OUTLINE_WIDTH + SPAN_GAP
    : SCREEN_PAD;
  return span_left + ui_px(UI_PIP_SPAN_WIDTH) / 2 - SCREEN_WIDTH / 2;
}

int ui_pip_span_width(void) {
  return ui_px(UI_PIP_SPAN_WIDTH);
}

int ui_pip_window_number(void) {
  return shown.open ? shown.channel_number : -1;
}

void ui_pip_draw_around(lv_layer_t *layer, const lv_draw_rect_dsc_t *dsc, const lv_area_t *area) {
  lv_area_t hole;
  if (!ui_pip_video_area(&hole)) {
    lv_draw_rect(layer, dsc, area);
    return;
  }
  hole.x1 += side_bar_width();
  hole.x2 -= side_bar_width();
  const lv_area_t clip = layer->_clip_area;
  draw_clipped(layer, dsc, area, (lv_area_t){clip.x1, clip.y1, clip.x2, hole.y1 - 1});
  draw_clipped(layer, dsc, area, (lv_area_t){clip.x1, hole.y2 + 1, clip.x2, clip.y2});
  draw_clipped(layer, dsc, area, (lv_area_t){clip.x1, hole.y1, hole.x1 - 1, hole.y2});
  draw_clipped(layer, dsc, area, (lv_area_t){hole.x2 + 1, hole.y1, clip.x2, hole.y2});
}

struct ui_pip_edge ui_pip_big_edge(void) {
  return edge_of(big_outline);
}

struct ui_pip_edge ui_pip_window_edge(void) {
  return edge_of(frame);
}

static void build(lv_obj_t *screen) {
  build_big_focus(screen);
  shadow = lv_obj_create(screen);
  lv_obj_remove_style_all(shadow);
  lv_obj_set_style_shadow_width(shadow, SHADOW_WIDTH, 0);
  lv_obj_set_style_shadow_offset_y(shadow, SHADOW_OFFSET, 0);
  lv_obj_set_style_shadow_spread(shadow, SHADOW_SPREAD, 0);
  lv_obj_set_style_shadow_opa(shadow, LV_OPA_COVER, 0);
  lv_obj_set_style_shadow_color(shadow, lv_color_black(), 0);
  lv_obj_remove_flag(shadow, LV_OBJ_FLAG_SCROLLABLE);
  build_side_bars(screen);
  frame = lv_obj_create(screen);
  lv_obj_remove_style_all(frame);
  lv_obj_set_style_border_width(frame, OUTLINE_WIDTH, 0);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(frame, lv_color_hex(COLOUR_BG), 0);
  build_mark(screen);
  build_label(screen);
}

static void build_side_bars(lv_obj_t *screen) {
  for (int i = 0; i < SIDE_BARS; i++) {
    side_bars[i] = lv_obj_create(screen);
    lv_obj_remove_style_all(side_bars[i]);
    lv_obj_set_style_bg_color(side_bars[i], lv_color_black(), 0);
    lv_obj_set_style_bg_opa(side_bars[i], LV_OPA_COVER, 0);
    lv_obj_remove_flag(side_bars[i], LV_OBJ_FLAG_SCROLLABLE);
  }
}

static void place_side_bars(void) {
  lv_obj_set_pos(side_bars[0], window_x(), window_y());
  lv_obj_set_pos(side_bars[1], window_x() + WINDOW_WIDTH - SIDE_BAR_WIDTH, window_y());
}

static int side_bar_width(void) {
  return narrow_picture ? SIDE_BAR_WIDTH : 0;
}

static void build_big_focus(lv_obj_t *screen) {
  big_outline = lv_obj_create(screen);
  lv_obj_remove_style_all(big_outline);
  lv_obj_set_style_border_color(big_outline, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_border_opa(big_outline, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(big_outline, OUTLINE_WIDTH, 0);
  lv_obj_set_pos(big_outline, 0, 0);
  lv_obj_set_size(big_outline, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_remove_flag(big_outline, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *glyph = NULL;
  big_mark = speaker_disc(screen, &glyph);
  ui_glyph_set(glyph, UI_GLYPH_SOUND, 0);
}

static lv_obj_t *speaker_disc(lv_obj_t *screen, lv_obj_t **glyph) {
  lv_obj_t *disc = lv_obj_create(screen);
  lv_obj_remove_style_all(disc);
  lv_obj_set_size(disc, MARK_SIZE, MARK_SIZE);
  lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(disc, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(disc, MARK_OPACITY, 0);
  lv_obj_remove_flag(disc, LV_OBJ_FLAG_SCROLLABLE);
  *glyph = ui_glyph_create(disc, MARK_GLYPH);
  lv_obj_center(*glyph);
  return disc;
}

static void place_big_mark(void) {
  const int mark_y = on_bottom() ? SCREEN_PAD : SCREEN_HEIGHT - SCREEN_PAD - MARK_SIZE;
  lv_obj_set_pos(big_mark, SCREEN_PAD, mark_y);
}

static int big_focus_drawn(void) {
  return !shown.focused && outline_marks_focus();
}

static void build_mark(lv_obj_t *screen) {
  mark = lv_obj_create(screen);
  lv_obj_remove_style_all(mark);
  lv_obj_set_size(mark, MARK_SIZE, MARK_SIZE);
  lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(mark, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(mark, MARK_OPACITY, 0);
  lv_obj_remove_flag(mark, LV_OBJ_FLAG_SCROLLABLE);
  mark_glyph = ui_glyph_create(mark, MARK_GLYPH);
  lv_obj_center(mark_glyph);
}

static void build_label(lv_obj_t *screen) {
  label = ui_card(screen, LABEL_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(label, LABEL_PAD, 0);
  lv_obj_set_style_radius(label, ROW_RADIUS, 0);
  label_hints = lv_obj_create(label);
  lv_obj_remove_style_all(label_hints);
  lv_obj_set_size(label_hints, LABEL_INNER_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(label_hints, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(label_hints, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(label_hints, LABEL_HINT_GAP, 0);
  lv_obj_set_style_pad_row(label_hints, LABEL_ROW_GAP, 0);
}

static void size_window(void) {
  lv_obj_set_size(shadow, WINDOW_WIDTH, WINDOW_HEIGHT);
  lv_obj_set_size(frame, WINDOW_WIDTH + 2 * OUTLINE_WIDTH, WINDOW_HEIGHT + 2 * OUTLINE_WIDTH);
  for (int i = 0; i < SIDE_BARS; i++) {
    lv_obj_set_size(side_bars[i], SIDE_BAR_WIDTH, WINDOW_HEIGHT);
  }
}

static int label_x(void) {
  return on_left() ? SCREEN_PAD : SCREEN_WIDTH - SCREEN_PAD - LABEL_WIDTH;
}

static void place(void) {
  size_window();
  place_big_mark();
  place_side_bars();
  const int x = window_x();
  const int y = window_y();
  lv_obj_set_pos(shadow, x, y);
  lv_obj_set_pos(frame, x - OUTLINE_WIDTH, y - OUTLINE_WIDTH);
  lv_obj_set_pos(mark, x + WINDOW_WIDTH - MARK_INSET - MARK_SIZE,
    y + WINDOW_HEIGHT - MARK_INSET - MARK_SIZE);
  if (!on_bottom()) {
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, label_x(), y + WINDOW_HEIGHT + OUTLINE_WIDTH + LABEL_GAP);
    return;
  }
  lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, label_x(), y - OUTLINE_WIDTH - LABEL_GAP - SCREEN_HEIGHT);
}

static void style_frame(void) {
  const int outlined = outline_drawn();
  const int light = shown.frame == UI_PIP_FRAME_LIGHT;
  const uint32_t colour = outlined ? COLOUR_PRIMARY : light ? COLOUR_TEXT_1 : COLOUR_BG;
  lv_obj_set_style_border_color(frame, lv_color_hex(colour), 0);
  lv_obj_set_style_border_opa(frame, !outlined && light ? LIGHT_FRAME_OPACITY : LV_OPA_COVER, 0);
  const int black = covered == COVERED_FOR_SWAP;
  lv_obj_set_style_bg_color(frame, black ? lv_color_black() : lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(frame, covered ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  const int silent = shown.mark == UI_PIP_MARK_SPEAKER_ALWAYS && !shown.focused;
  ui_glyph_set(mark_glyph, silent ? UI_GLYPH_SOUND_OFF : UI_GLYPH_SOUND, 0);
}

static void set_covered(int cover) {
  if ((int)covered == cover) return;
  covered = cover;
  if (frame) style_frame();
}

static void fill_label(void) {
  lv_obj_clean(label_hints);
  ui_colour_hint(label_hints, COLOUR_KEY_GREEN, swap_word);
  ui_key_hint(label_hints, "OK", focus_word);
  ui_key_hint(label_hints, "\xe2\x80\xb9 \xe2\x80\xba", "Move");
  ui_key_hint(label_hints, "Exit", "Close");
  const uint32_t count = lv_obj_get_child_count(label_hints);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_set_width(lv_obj_get_child(label_hints, (int32_t)i), HINT_COLUMN_WIDTH);
  }
}

static int frame_drawn(void) {
  return outline_drawn() || shown.frame == UI_PIP_FRAME_LIGHT || shown.frame == UI_PIP_FRAME_DARK;
}

static int outline_drawn(void) {
  return shown.focused && outline_marks_focus();
}

static int outline_marks_focus(void) {
  return shown.mark == UI_PIP_MARK_OUTLINE_SPEAKER || shown.mark == UI_PIP_MARK_OUTLINE;
}

static int speaker_follows_focus(void) {
  return shown.mark == UI_PIP_MARK_OUTLINE_SPEAKER || shown.mark == UI_PIP_MARK_SPEAKER;
}

static int mark_drawn(void) {
  if (shown.mark == UI_PIP_MARK_SPEAKER_ALWAYS) return 1;
  return shown.focused && speaker_follows_focus();
}

static int window_x(void) {
  return on_left() ? SCREEN_PAD : SCREEN_WIDTH - SCREEN_PAD - WINDOW_WIDTH;
}

static int window_y(void) {
  return on_bottom() ? SCREEN_HEIGHT - SCREEN_PAD - WINDOW_HEIGHT : SCREEN_PAD;
}

static int on_left(void) {
  return shown.corner == UI_PIP_TOP_LEFT || shown.corner == UI_PIP_BOTTOM_LEFT;
}

static int on_bottom(void) {
  return shown.corner == UI_PIP_BOTTOM_LEFT || shown.corner == UI_PIP_BOTTOM_RIGHT;
}

static void draw_clipped(lv_layer_t *layer, const lv_draw_rect_dsc_t *dsc, const lv_area_t *area,
  lv_area_t band) {
  const lv_area_t clip = layer->_clip_area;
  band.x1 = LV_MAX(band.x1, clip.x1);
  band.y1 = LV_MAX(band.y1, clip.y1);
  band.x2 = LV_MIN(band.x2, clip.x2);
  band.y2 = LV_MIN(band.y2, clip.y2);
  if (band.x1 > band.x2 || band.y1 > band.y2) return;
  layer->_clip_area = band;
  lv_draw_rect(layer, dsc, area);
  layer->_clip_area = clip;
}

static void show_object(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static struct ui_pip_edge edge_of(lv_obj_t *object) {
  if (!object) return (struct ui_pip_edge){0};
  return (struct ui_pip_edge){
    lv_color_to_int(lv_obj_get_style_border_color(object, LV_PART_MAIN)),
    lv_obj_get_style_border_opa(object, LV_PART_MAIN),
    lv_obj_get_style_border_width(object, LV_PART_MAIN),
  };
}

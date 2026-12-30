#include <stdlib.h>
#include "ui_internal.h"
#include "ui_kids.h"

#define POOL_LIMIT 12

static int animated = 1;
static const struct ui_row_pool *pools[POOL_LIMIT];
static int pool_count;
static lv_obj_t *hinted;
static int scroller_covered;

static int scroll_target_y(lv_obj_t *container);
static int clamp(int value, int low, int high);
static int last_scroll_y(lv_obj_t *container);
static int row_top(const struct ui_scroll_rows *rows, int index);
static int row_height(const struct ui_scroll_rows *rows, int index);
static int rows_per_view(const struct ui_scroll_rows *rows, int view_height);
static int first_row_from(const struct ui_scroll_rows *rows, int y);
static int row_nearest(const struct ui_scroll_rows *rows, int y, int view_top, int view_bottom);
static void follow_pool_thumb(const struct ui_row_pool *pool, int from);
static lv_obj_t *front_view(void);
static lv_obj_t *topmost_cover(lv_obj_t *layer);
static int empty(lv_obj_t *object);
static void find_scroller(lv_obj_t *object, lv_obj_t **best, int *best_view);
static const struct ui_row_pool *pool_of(lv_obj_t *holder);
static int modal_tint(lv_obj_t *object);
static int hides_from_view(lv_obj_t *object, lv_obj_t *scroller);
static int overflow_view(lv_obj_t *object);
static void hint(lv_obj_t *scroller);
static void forget_hinted(lv_event_t *event);

void ui_scroll_set_animated(int on) {
  animated = on != 0;
}

void ui_scroll_to_y(lv_obj_t *container, int y) {
  if (scroll_target_y(container) == y) {
    ui_scroll_thumb_adopt(container);
    return;
  }
  const int from = lv_obj_get_scroll_y(container);
  const int view = lv_obj_get_content_height(container);
  const int total = view + last_scroll_y(container);
  lv_obj_scroll_to_y(container, y, animated ? LV_ANIM_ON : LV_ANIM_OFF);
  ui_scroll_thumb_follow(container, (struct ui_scroll_span){from, y, view, total}, animated);
}

void ui_scroll_span_into_view(lv_obj_t *container, int top, int bottom) {
  lv_obj_update_layout(container);
  const int view_height = lv_obj_get_content_height(container);
  const int target = scroll_target_y(container);
  if (top < target) ui_scroll_to_y(container, top);
  else if (bottom > target + view_height) ui_scroll_to_y(container, bottom - view_height);
}

void ui_scroll_row_into_view(lv_obj_t *container, lv_obj_t *row) {
  lv_obj_update_layout(container);
  const int top = lv_obj_get_y(row);
  ui_scroll_span_into_view(container, top, top + lv_obj_get_height(row));
}

void ui_scroll_row_into_view_now(lv_obj_t *container, lv_obj_t *row) {
  const int was_animated = animated;
  lv_obj_stop_scroll_anim(container);
  animated = 0;
  ui_scroll_row_into_view(container, row);
  animated = was_animated;
}

int ui_scroll_page(const struct ui_scroll_rows *rows, int row, int step) {
  if (rows->count <= 0) return row;
  lv_obj_update_layout(rows->container);
  const int view_height = lv_obj_get_content_height(rows->container);
  const int from = scroll_target_y(rows->container);
  const int target = clamp(row + step * rows_per_view(rows, view_height), 0, rows->count - 1);
  const int to = clamp(from + row_top(rows, target) - row_top(rows, row), 0,
    last_scroll_y(rows->container));
  if (to == from) return step > 0 ? rows->count - 1 : 0;
  ui_scroll_to_y(rows->container, to);
  return row_nearest(rows, row_top(rows, row) - from + to, to, to + view_height);
}

void ui_set_hide_scroll_bars(int hide) {
  ui_scroll_thumb_set_hides(hide);
  ui_settings_set_hide_scroll_bars(hide);
  ui_scroll_hint_view();
}

void ui_set_scroll_bar_inset(int design_px) {
  ui_scroll_thumb_set_inset(design_px);
  ui_settings_set_scroll_bar_inset(design_px);
}

void ui_scroll_hint_view(void) {
  if (ui_kids_over_menu()) {
    ui_scroll_thumb_hide();
    return;
  }
  lv_obj_t *view = front_view();
  lv_obj_t *scroller = NULL;
  int scroller_view = 0;
  scroller_covered = 0;
  if (view) find_scroller(view, &scroller, &scroller_view);
  const int hides = ui_scroll_thumb_hides();
  if (scroller == hinted && hides) return;
  ui_scroll_hint_adopt(scroller);
  if (scroller) hint(scroller);
  else if (!hides || scroller_covered) ui_scroll_thumb_hide();
}

void ui_scroll_refit(void) {
  if (!ui_scroll_thumb_hides() && !ui_game_playing()) ui_scroll_hint_view();
}

int ui_scroll_hinted(lv_obj_t *scroller) {
  return scroller && scroller == hinted;
}

void ui_scroll_hint_adopt(lv_obj_t *scroller) {
  if (hinted) lv_obj_remove_event_cb(hinted, forget_hinted);
  hinted = scroller;
  if (hinted) lv_obj_add_event_cb(hinted, forget_hinted, LV_EVENT_DELETE, NULL);
}

void ui_row_pool_create(struct ui_row_pool *pool, lv_obj_t *parent, int rows, int row_height,
  int gap) {
  *pool = (struct ui_row_pool){.rows = rows};
  if (pool_count < POOL_LIMIT) pools[pool_count++] = pool;
  pool->holder = lv_obj_create(parent);
  lv_obj_remove_style_all(pool->holder);
  lv_obj_set_scrollbar_mode(pool->holder, LV_SCROLLBAR_MODE_OFF);
  lv_obj_remove_flag(pool->holder, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM);
  lv_obj_set_style_pad_right(pool->holder, ROW_INSET, 0);
  pool->spacer = lv_obj_create(pool->holder);
  lv_obj_remove_style_all(pool->spacer);
  lv_obj_remove_flag(pool->spacer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_width(pool->spacer, 1);
  ui_row_pool_resize(pool, row_height, gap);
}

void ui_row_pool_resize(struct ui_row_pool *pool, int row_height, int gap) {
  if (pool->pitch == row_height + gap && pool->gap == gap) return;
  pool->pitch = row_height + gap;
  pool->gap = gap;
  lv_obj_set_height(pool->holder, 0);
  lv_obj_set_style_pad_ver(pool->holder, gap / 2, 0);
  lv_obj_set_height(pool->spacer, ui_row_pool_slots(pool) * pool->pitch - gap);
}

void ui_row_pool_place(struct ui_row_pool *pool, int x, int y, int width, int shown_rows) {
  pool->shown = shown_rows;
  const int bleed = pool->gap / 2;
  const int height = shown_rows > 0 ? shown_rows * pool->pitch - pool->gap + 2 * bleed : 0;
  if (lv_obj_get_style_width(pool->holder, 0) == width &&
    lv_obj_get_style_height(pool->holder, 0) == height &&
    lv_obj_get_style_x(pool->holder, 0) == x && lv_obj_get_style_y(pool->holder, 0) == y - bleed) {
    return;
  }
  lv_obj_set_pos(pool->holder, x, y - bleed);
  lv_obj_set_size(pool->holder, width, height);
  lv_obj_update_layout(pool->holder);
  lv_obj_scroll_to_y(pool->holder, pool->pitch, LV_ANIM_OFF);
}

int ui_row_pool_slots(const struct ui_row_pool *pool) {
  return pool->rows + UI_ROW_POOL_SPARE;
}

int ui_row_pool_slot_y(const struct ui_row_pool *pool, int slot) {
  return slot * pool->pitch;
}

int ui_row_pool_index(const struct ui_row_pool *pool, int slot) {
  return pool->top - 1 + slot;
}

void ui_row_pool_glide(struct ui_row_pool *pool) {
  pool->glide = 1;
}

void ui_row_pool_show(struct ui_row_pool *pool, int top) {
  const int moved_rows = top - pool->top;
  const int asked = pool->glide;
  const int glide = asked && animated;
  const int from = (pool->top - 1) * pool->pitch + lv_obj_get_scroll_y(pool->holder);
  pool->glide = 0;
  pool->top = top;
  if (!moved_rows) return;
  if (glide) {
    const int held = lv_obj_get_scroll_y(pool->holder) - moved_rows * pool->pitch;
    lv_obj_scroll_to_y(pool->holder, clamp(held, 0, 2 * pool->pitch), LV_ANIM_OFF);
    lv_obj_scroll_to_y(pool->holder, pool->pitch, LV_ANIM_ON);
  } else {
    lv_obj_scroll_to_y(pool->holder, pool->pitch, LV_ANIM_OFF);
  }
  if (asked) follow_pool_thumb(pool, from);
}

void ui_row_pool_show_list(struct ui_row_pool *pool, int top, int count) {
  pool->count = count;
  ui_row_pool_show(pool, top);
}

static void follow_pool_thumb(const struct ui_row_pool *pool, int from) {
  if (!pool->count) return;
  const struct ui_scroll_span span = {from, pool->top * pool->pitch, pool->shown * pool->pitch,
    pool->count * pool->pitch};
  ui_scroll_thumb_follow(pool->holder, span, animated);
}

static lv_obj_t *front_view(void) {
  lv_obj_t *screen = lv_screen_active();
  lv_obj_update_layout(screen);
  lv_obj_update_layout(lv_layer_top());
  lv_obj_t *cover = topmost_cover(lv_layer_top());
  return cover ? cover : topmost_cover(screen);
}

static lv_obj_t *topmost_cover(lv_obj_t *layer) {
  for (int i = (int)lv_obj_get_child_count(layer) - 1; i >= 0; i--) {
    lv_obj_t *child = lv_obj_get_child(layer, i);
    if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || empty(child)) continue;
    const int wide = lv_obj_get_width(child) >= lv_obj_get_width(layer);
    if (wide && lv_obj_get_height(child) >= lv_obj_get_height(layer)) return child;
  }
  return NULL;
}

static int empty(lv_obj_t *object) {
  return !lv_obj_get_child_count(object) && lv_obj_get_style_bg_opa(object, 0) == LV_OPA_TRANSP;
}

static void find_scroller(lv_obj_t *object, lv_obj_t **best, int *best_view) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return;
  const int covered = hides_from_view(object, *best);
  if (covered) scroller_covered = 1;
  if (modal_tint(object) || covered) {
    *best = NULL;
    *best_view = 0;
  }
  const int view = overflow_view(object);
  if (view > *best_view) {
    *best = object;
    *best_view = view;
  }
  if (pool_of(object)) return;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) find_scroller(lv_obj_get_child(object, i), best, best_view);
}

static int modal_tint(lv_obj_t *object) {
  return lv_obj_get_style_bg_opa(object, 0) == MODAL_TINT_OPA;
}

static int hides_from_view(lv_obj_t *object, lv_obj_t *scroller) {
  if (!scroller || lv_obj_get_style_bg_opa(object, 0) < LV_OPA_COVER) return 0;
  for (lv_obj_t *up = lv_obj_get_parent(object); up; up = lv_obj_get_parent(up)) {
    if (up == scroller) return 0;
  }
  lv_area_t cover;
  lv_area_t under;
  lv_obj_get_coords(object, &cover);
  lv_obj_get_coords(scroller, &under);
  return under.x1 >= cover.x1 && under.y1 >= cover.y1 && under.x2 <= cover.x2 &&
    under.y2 <= cover.y2;
}

static const struct ui_row_pool *pool_of(lv_obj_t *holder) {
  for (int i = 0; i < pool_count; i++) {
    if (pools[i]->holder == holder) return pools[i];
  }
  return NULL;
}

static int overflow_view(lv_obj_t *object) {
  const struct ui_row_pool *pool = pool_of(object);
  if (pool) return pool->count > pool->shown && pool->shown > 0 ? pool->shown * pool->pitch : 0;
  if (lv_obj_check_type(object, &lv_label_class)) return 0;
  if (!lv_obj_has_flag(object, LV_OBJ_FLAG_SCROLLABLE)) return 0;
  if (!(lv_obj_get_scroll_dir(object) & LV_DIR_VER)) return 0;
  const int view = lv_obj_get_content_height(object);
  const int hidden = lv_obj_get_scroll_top(object) + lv_obj_get_scroll_bottom(object);
  return view > 0 && hidden > 0 ? view : 0;
}

static void hint(lv_obj_t *scroller) {
  const struct ui_row_pool *pool = pool_of(scroller);
  if (pool) {
    const int at = pool->top * pool->pitch;
    const struct ui_scroll_span span = {at, at, pool->shown * pool->pitch,
      pool->count * pool->pitch};
    ui_scroll_thumb_follow(scroller, span, animated);
    return;
  }
  const int at = scroll_target_y(scroller);
  const int view = lv_obj_get_content_height(scroller);
  const int total = view + lv_obj_get_scroll_top(scroller) + lv_obj_get_scroll_bottom(scroller);
  ui_scroll_thumb_follow(scroller, (struct ui_scroll_span){at, at, view, total}, animated);
}

static void forget_hinted(lv_event_t *event) {
  if (lv_event_get_target(event) == hinted) hinted = NULL;
}

static int scroll_target_y(lv_obj_t *container) {
  lv_point_t end;
  lv_obj_get_scroll_end(container, &end);
  return end.y;
}

static int last_scroll_y(lv_obj_t *container) {
  const int y = lv_obj_get_scroll_y(container) + lv_obj_get_scroll_bottom(container);
  return y > 0 ? y : 0;
}

static int row_top(const struct ui_scroll_rows *rows, int index) {
  if (rows->top_of) return rows->top_of(index);
  return lv_obj_get_y(lv_obj_get_child(rows->container, rows->first_child + index));
}

static int row_height(const struct ui_scroll_rows *rows, int index) {
  if (rows->top_of) return rows->row_height;
  return lv_obj_get_height(lv_obj_get_child(rows->container, rows->first_child + index));
}

static int first_row_from(const struct ui_scroll_rows *rows, int y) {
  for (int index = 0; index < rows->count; index++) {
    if (row_top(rows, index) >= y) return index;
  }
  return rows->count - 1;
}

static int rows_per_view(const struct ui_scroll_rows *rows, int view_height) {
  const int height = row_height(rows, 0);
  const int pitch = rows->count > 1 ? row_top(rows, 1) - row_top(rows, 0) : height;
  const int shown = (view_height + pitch - height) / pitch;
  return shown > 1 ? shown : 1;
}

static int row_nearest(const struct ui_scroll_rows *rows, int y, int view_top, int view_bottom) {
  int nearest = first_row_from(rows, view_top);
  for (int index = nearest; index < rows->count; index++) {
    const int top = row_top(rows, index);
    if (top + row_height(rows, index) > view_bottom) break;
    if (abs(top - y) < abs(row_top(rows, nearest) - y)) nearest = index;
  }
  return nearest;
}

static int clamp(int value, int low, int high) {
  if (value < low) return low;
  return value > high ? high : value;
}

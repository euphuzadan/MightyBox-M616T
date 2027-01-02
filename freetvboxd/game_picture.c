#include <stdio.h>
#include <string.h>
#include "game_notice.h"
#include "game_picture.h"

typedef uint32_t word;

int ygp_layer_createGraphics(int width, int height, int flags, word *layer);
int ygp_layer_getMemory(word layer, void **buffer, word *pitch);
int ygp_layer_destroyGraphics(word layer);
int ygp_layer_drawFilledRect(word layer, int x, int y, int width, int height, word argb);
int ygp_layer_copySurface(word output, int output_x, int output_y, int output_width,
  int output_height, word source, int source_x, int source_y, int source_width, int source_height);

#define BACKDROP_EVERY_FRAMES 4
#define EDGE_BLACK 0xff000000U

enum notice_column { NOTICE_LEFT, NOTICE_MIDDLE, NOTICE_RIGHT, NOTICE_COLUMNS };

struct surface {
  word handle;
  uint8_t *memory;
  word pitch;
  int width;
  int height;
};

static struct surface frames[2];
static int next_frame, native_failed;
static struct surface backdrop_surface;
static struct surface notice_columns[NOTICE_COLUMNS];
static unsigned notice_version;
static struct game_backdrop backdrop;
static struct game_rect edges_for;
static int edges_with_backdrop;
static int frames_since_backdrop;
static int edges_stale;
static int failed;

static int paint_edges(const struct game_picture_target *target, const struct game_frame *frame,
  const struct game_rect *shown, int with_backdrop);
static int paint_backdrop(const struct game_picture_target *target,
  const struct game_frame *frame);
static int fill_notice_column(struct surface *column, int left, int width,
  const struct ui_board_place *place, const uint32_t *pixels, int stale);
static int copy_notice_middle(uint32_t layer, const struct ui_board_place *place, int side,
  int top);
static int copy_notice_sides(uint32_t layer, const struct ui_board_place *place, int corner,
  int side, int top);
static int fit_surface(struct surface *surface, int width, int height);
static void drop_surface(struct surface *surface);
static int fail(const char *step, int rc);

int game_picture_show(const struct game_picture_target *target, const struct game_frame *frame,
  const struct game_rect *shown, int with_backdrop) {
  if (failed) return 1;
  /* Retain the existing two graphics surfaces and edge painting.
     If the device rejects the ratio, retry the old path immediately. */
  if (!native_failed && !with_backdrop && shown->factor &&
      frame->width > 0 && frame->height > 0 && frame->width <= 640 && frame->height <= 576) {
    struct surface *src = &frames[next_frame];
    if (!fit_surface(src,frame->width,frame->height)) {
      for (int y=0;y<frame->height;y++)
        memcpy(src->memory+(size_t)y*src->pitch,frame->pixels+(size_t)y*frame->width,
               (size_t)frame->width*4);
      if (paint_edges(target,frame,shown,0)) return 1;
      if (!ygp_layer_copySurface(target->layer,shown->x,shown->y,shown->width,shown->height,
                                  src->handle,0,0,frame->width,frame->height)) {
        next_frame = !next_frame;
        return 0;
      }
    }
    native_failed = 1;
    edges_stale = 1;
  }
  const struct game_rect prescale = game_screen_prescale(shown, frame->width, frame->height);
  if (!prescale.factor) return 1;
  struct surface *surface = &frames[next_frame];
  if (fit_surface(surface, prescale.width, prescale.height)) return fail("frame_surface", 0);
  game_screen_scale(surface->memory, surface->pitch, &prescale, frame->pixels, frame->width,
    frame->height);
  if (paint_edges(target, frame, shown, with_backdrop)) return 1;
  const int copied = ygp_layer_copySurface(target->layer, shown->x, shown->y, shown->width,
    shown->height, surface->handle, 0, 0, prescale.width, prescale.height);
  if (copied) return fail("copy_frame", copied);
  next_frame = !next_frame;
  return 0;
}

int game_picture_show_notice(uint32_t layer, const struct ui_board_place *place,
  const uint32_t *pixels, unsigned version, int corner) {
  if (failed) return 1;
  const int side = corner * 2 < place->width ? corner : place->width / 2;
  const int stale = version != notice_version;
  if (fill_notice_column(&notice_columns[NOTICE_LEFT], 0, side, place, pixels, stale) ||
    fill_notice_column(&notice_columns[NOTICE_MIDDLE], side, place->width - side * 2, place,
      pixels, stale) ||
    fill_notice_column(&notice_columns[NOTICE_RIGHT], place->width - side, side, place, pixels,
      stale)) {
    game_picture_drop_notice();
    return 1;
  }
  notice_version = version;
  int top = 0;
  while (top < place->height &&
    game_notice_corner_inset(top, place->height, corner) * 2 >= place->width) top++;
  return copy_notice_middle(layer, place, side, top) ||
    copy_notice_sides(layer, place, corner, side, top);
}

void game_picture_drop_notice(void) {
  for (int i = 0; i < NOTICE_COLUMNS; i++) drop_surface(&notice_columns[i]);
}

void game_picture_repaint_edges(void) {
  edges_stale = 1;
}

void game_picture_release(void) {
  drop_surface(&frames[0]);
  drop_surface(&frames[1]);
  drop_surface(&backdrop_surface);
  game_picture_drop_notice();
  next_frame = 0;
  backdrop.ready = 0;
  edges_for = (struct game_rect){0};
  edges_with_backdrop = 0;
  frames_since_backdrop = 0;
  edges_stale = 0;
  failed = 0;
}

static int paint_edges(const struct game_picture_target *target, const struct game_frame *frame,
  const struct game_rect *shown, int with_backdrop) {
  const int moved = memcmp(&edges_for, shown, sizeof edges_for) ||
    edges_with_backdrop != with_backdrop;
  if (moved) backdrop.ready = 0;
  const int repaint = moved || edges_stale;
  edges_stale = 0;
  edges_for = *shown;
  edges_with_backdrop = with_backdrop;
  if (!with_backdrop) {
    if (!repaint) return 0;
    const int cleared = ygp_layer_drawFilledRect(target->layer, 0, 0, target->width,
      target->height, EDGE_BLACK);
    return cleared ? fail("clear_edges", cleared) : 0;
  }
  if (!repaint && ++frames_since_backdrop < BACKDROP_EVERY_FRAMES) return 0;
  frames_since_backdrop = 0;
  return paint_backdrop(target, frame);
}

static int paint_backdrop(const struct game_picture_target *target,
  const struct game_frame *frame) {
  if (fit_surface(&backdrop_surface, GAME_BACKDROP_SURFACE_WIDTH,
    GAME_BACKDROP_SURFACE_HEIGHT)) {
    return fail("backdrop_surface", 0);
  }
  game_backdrop_update(&backdrop, frame->pixels, frame->width, frame->height);
  game_backdrop_paint(&backdrop, backdrop_surface.memory, backdrop_surface.pitch);
  struct game_rect edges[GAME_EDGE_LIMIT];
  const int count = game_screen_edges(&edges_for, target->width, target->height, edges);
  for (int i = 0; i < count; i++) {
    const struct game_rect source = game_backdrop_source(&edges[i], target->width,
      target->height);
    const int copied = ygp_layer_copySurface(target->layer, edges[i].x, edges[i].y,
      edges[i].width, edges[i].height, backdrop_surface.handle, source.x, source.y, source.width,
      source.height);
    if (copied) return fail("copy_backdrop", copied);
  }
  return 0;
}

static int fill_notice_column(struct surface *column, int left, int width,
  const struct ui_board_place *place, const uint32_t *pixels, int stale) {
  if (column->width != width || column->height != place->height) drop_surface(column);
  if (width <= 0 || (column->handle && !stale)) return 0;
  if (fit_surface(column, width, place->height)) return 1;
  for (int y = 0; y < place->height; y++) {
    memcpy(column->memory + (size_t)y * column->pitch,
      pixels + (size_t)y * (size_t)place->width + left, (size_t)width * sizeof *pixels);
  }
  return 0;
}

static int copy_notice_middle(uint32_t layer, const struct ui_board_place *place, int side,
  int top) {
  const int width = place->width - side * 2;
  const int height = place->height - top * 2;
  if (width <= 0 || height <= 0) return 0;
  return ygp_layer_copySurface(layer, place->x + side, place->y + top, width, height,
    notice_columns[NOTICE_MIDDLE].handle, 0, top, width, height);
}

static int copy_notice_sides(uint32_t layer, const struct ui_board_place *place, int corner,
  int side, int top) {
  int covered = side;
  for (int row = top; row * 2 < place->height && covered; row++) {
    const int inset = game_notice_corner_inset(row, place->height, corner);
    if (inset >= covered) continue;
    covered = inset;
    const int width = side - inset;
    const int height = place->height - row * 2;
    const int left = ygp_layer_copySurface(layer, place->x + inset, place->y + row, width, height,
      notice_columns[NOTICE_LEFT].handle, inset, row, width, height);
    if (left) return left;
    const int right = ygp_layer_copySurface(layer, place->x + place->width - side, place->y + row,
      width, height, notice_columns[NOTICE_RIGHT].handle, 0, row, width, height);
    if (right) return right;
  }
  return 0;
}

static int fit_surface(struct surface *surface, int width, int height) {
  if (surface->handle && surface->width >= width && surface->height >= height) return 0;
  drop_surface(surface);
  word handle = 0;
  if (ygp_layer_createGraphics(width, height, 0, &handle) || !handle) return 1;
  void *memory = NULL;
  word pitch = 0;
  if (ygp_layer_getMemory(handle, &memory, &pitch) || !memory || pitch < (word)width * 4) {
    ygp_layer_destroyGraphics(handle);
    return 1;
  }
  *surface = (struct surface){handle, memory, pitch, width, height};
  return 0;
}

static void drop_surface(struct surface *surface) {
  if (surface->handle) ygp_layer_destroyGraphics(surface->handle);
  *surface = (struct surface){0};
}

static int fail(const char *step, int rc) {
  printf("FREETVBOXD GAME_PICTURE FAILED step=%s rc=%d\n", step, rc);
  failed = 1;
  return 1;
}

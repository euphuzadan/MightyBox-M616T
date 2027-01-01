#ifndef FREETVBOX_SPRITE_CORE_H
#define FREETVBOX_SPRITE_CORE_H

#include <stddef.h>
#include <stdint.h>

#define SPRITE_OPAQUE 0xff000000U
#define SPRITE_FULL_OPACITY 255
#define SPRITE_MIRROR_ACROSS 1
#define SPRITE_MIRROR_DOWN 2

struct sprite_frame {
  uint32_t *pixels;
  int width;
  int height;
  int stride;
};

struct sprite_rect {
  int x;
  int y;
  int width;
  int height;
};

struct sprite_area {
  float x;
  float y;
  float width;
  float height;
};

enum sprite_run_kind { SPRITE_RUN_SOLID, SPRITE_RUN_BLEND };

struct sprite_run {
  uint16_t start;
  uint16_t length;
  uint8_t kind;
};

struct sprite_arc {
  float x;
  float y;
  float outer;
  float width;
  float start_degrees;
  float sweep_degrees;
  int round;
};

struct sprite_turn {
  float x;
  float y;
  float scale;
  float degrees;
};

struct sprite_image {
  uint32_t *pixels;
  int width;
  int height;
  int opaque;
  struct sprite_run *runs;
  uint32_t *row_runs;
};

int sprite_image_make(struct sprite_image *image, int width, int height);
int sprite_image_prepare(struct sprite_image *image);
void sprite_image_free(struct sprite_image *image);
void sprite_fill(const struct sprite_frame *frame, struct sprite_rect rect, uint32_t colour);
void sprite_fill_blend(const struct sprite_frame *frame, struct sprite_rect rect, uint32_t colour,
  int opacity);
void sprite_fill_rounded(const struct sprite_frame *frame, struct sprite_rect rect, int radius,
  uint32_t colour);
void sprite_fill_rounded_blend(const struct sprite_frame *frame, struct sprite_rect rect,
  int radius, uint32_t colour, int opacity);
void sprite_ring_blend(const struct sprite_frame *frame, struct sprite_rect rect, int thickness,
  uint32_t colour, int opacity);
void sprite_fill_rounded_ring(const struct sprite_frame *frame, struct sprite_rect rect,
  int radius, int border, uint32_t colour);
void sprite_copy(const struct sprite_frame *frame, const struct sprite_image *image, int x, int y);
void sprite_copy_area(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect area, int x, int y);
void sprite_blend(const struct sprite_frame *frame, const struct sprite_image *image, int x, int y,
  int opacity);
void sprite_draw(const struct sprite_frame *frame, const struct sprite_image *image, int x, int y,
  int opacity);
void sprite_draw_scaled(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_area area, int opacity);
struct sprite_span {
  float from;
  float to;
};

void sprite_row_span(const struct sprite_frame *frame, int y, const uint32_t *source,
  int source_width, struct sprite_span target, struct sprite_span sampled);
void sprite_row_fit(const struct sprite_frame *frame, int y, const uint32_t *source,
  int source_width, struct sprite_span target);
void sprite_draw_nearest(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_area area, int opacity);
int sprite_image_shade(struct sprite_image *out, const struct sprite_image *from, uint32_t colour,
  int share);
void sprite_draw_mirrored(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect place, int mirror, int opacity);
void sprite_draw_fitted(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect rect, int opacity);
void sprite_tile(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect rect, int origin_x, int origin_y);
void sprite_tile_blend(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect rect, int origin_x, int origin_y, int opacity);
void sprite_strip(const struct sprite_frame *frame, const struct sprite_image *image, int top,
  int offset);
void sprite_line(const struct sprite_frame *frame, float x0, float y0, float x1, float y1,
  int thickness, uint32_t colour);
void sprite_line_blend(const struct sprite_frame *frame, int x0, int y0, int x1, int y1,
  uint32_t colour, int opacity);
void sprite_disc(const struct sprite_frame *frame, float x, float y, float radius, uint32_t colour,
  int opacity);
void sprite_ring(const struct sprite_frame *frame, float x, float y, float outer, float width,
  uint32_t colour, int opacity);
void sprite_segment(const struct sprite_frame *frame, const float ends[4], float width, int round,
  uint32_t colour, int opacity);
void sprite_arc_band(const struct sprite_frame *frame, const struct sprite_arc *arc,
  uint32_t colour, int opacity);
void sprite_box(const struct sprite_frame *frame, const float box[4], float radius,
  uint32_t colour, int opacity);
void sprite_polygon(const struct sprite_frame *frame, const float (*points)[2], int count,
  uint32_t colour, int opacity);
void sprite_draw_turned(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn turn, int opacity);
void sprite_draw_swung(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn turn);
void sprite_draw_turned_within(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn turn, int opacity, const uint8_t *inside);
void sprite_scale(const uint32_t *source, int source_width, int source_height, int source_stride,
  uint32_t *out, int out_width, int out_height);
int sprite_image_mix(struct sprite_image *out, const struct sprite_image *from,
  const struct sprite_image *toward, int share, int top, int rows);
struct sprite_point {
  float x;
  float y;
};

typedef struct sprite_point (*sprite_warp)(const struct sprite_image *from, struct sprite_point at);
int sprite_image_warp(struct sprite_image *out, const struct sprite_image *from, int width,
  int height, sprite_warp source_of);
int sprite_image_rotate(struct sprite_image *out, const struct sprite_image *from, float turns);
int sprite_image_quarter_turn(struct sprite_image *out, const struct sprite_image *from);
int sprite_image_crop(struct sprite_image *out, const struct sprite_image *from,
  struct sprite_rect area);
int sprite_image_tint(struct sprite_image *out, const struct sprite_image *from, uint32_t colour,
  int share);
uint32_t sprite_mix_colour(uint32_t colour, uint32_t toward, int share);
uint32_t sprite_premultiply(uint32_t straight);
uint32_t sprite_mix(uint32_t below, uint32_t premultiplied);

#endif

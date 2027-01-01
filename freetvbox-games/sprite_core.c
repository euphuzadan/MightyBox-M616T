#include "sprite_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SWUNG_ONE 65536.0f
#define SWUNG_EDGE 0.01f
#define CHANNEL_PAIR 0x00ff00ffU
#define PAIR_HALF 0x00800080U
#define SCALED_COLUMNS 2048
#define WEIGHT_ONE 256
#define FULL_TURN 6.2831853f
#define DEGREES_TO_RADIANS 0.017453292f
#define SHAPE_MARGIN 1.0f
#define NO_DISTANCE 1.0e9f

struct span {
  int from;
  int to;
};

struct shape_bounds {
  float left;
  float top;
  float right;
  float bottom;
};

struct disc_shape {
  float x;
  float y;
  float radius;
};

struct ring_shape {
  float x;
  float y;
  float middle;
  float half;
};

struct segment_shape {
  float x;
  float y;
  float along_x;
  float along_y;
  float length;
  float half;
  int round;
};

struct box_shape {
  float x;
  float y;
  float half_width;
  float half_height;
  float radius;
};

struct polygon_shape {
  const float (*points)[2];
  int count;
};

struct arc_shape {
  float x;
  float y;
  float middle;
  float half;
  float start;
  float sweep;
  float ends[2][2];
  int round;
};

typedef float (*shape_distance)(const void *shape, float x, float y);

static struct span clip_span(int x, int length, int limit);
static uint32_t scale_pair(uint32_t pair, uint32_t factor);
static uint32_t scale_pixel(uint32_t pixel, uint32_t factor);
static int count_runs(const struct sprite_image *image);
static void build_runs(struct sprite_image *image);
static int copy_runs(struct sprite_image *out, const struct sprite_image *from);
static enum sprite_run_kind kind_of(uint32_t pixel);
static int alpha_of(uint32_t pixel);
static void blend_run(uint32_t *row, const uint32_t *source, int count, int kind, int opacity);
static void tile_row(uint32_t *row, const uint32_t *source, int source_width, int phase,
  int count, int opaque);
static int wrap(int value, int size);
static int rounded_inset(int row, int height, int radius);
static uint32_t bilinear(const uint32_t *source, int width, int height, int stride, float x,
  float y);
static uint32_t lerp_pixel(uint32_t a, uint32_t b, int weight);
static uint32_t mix_channel(uint32_t colour, uint32_t toward, int shift, int share);
static int sample_place(float destination, float start, float step, int *weight);
static void copy_span(uint32_t *row, int count, const uint32_t *source, int source_width,
  int32_t place, int32_t step);
static uint32_t sample_span(const uint32_t *source, int source_width, float place);
static void blend_span_end(uint32_t *row, int width, int x, float cover, uint32_t pixel);
static void copy_row_part(uint32_t *row, int width, const uint32_t *source, int from, int x,
  int count);
static uint32_t sample_at(const struct sprite_image *image, int x, int y);
static uint32_t lerp_premultiplied(uint32_t a, uint32_t b, int weight);
static uint32_t bilinear_premultiplied(const struct sprite_image *image, int x, int y,
  int across, int down);
static void fill_shape(const struct sprite_frame *frame, struct shape_bounds bounds,
  shape_distance distance, const void *shape, uint32_t colour, int opacity);
static float disc_distance(const void *shape, float x, float y);
static float ring_distance(const void *shape, float x, float y);
static float segment_distance(const void *shape, float x, float y);
static float box_distance(const void *shape, float x, float y);
static float polygon_distance(const void *shape, float x, float y);
static float arc_distance(const void *shape, float x, float y);
static struct shape_bounds arc_bounds(const struct arc_shape *arc, float outer);
static float arc_end_side(const struct arc_shape *arc, int end, float x, float y);
static float rounded_box(float across, float down, float radius);
static float to_segment(float x, float y, const float *from, const float *to);
static int crosses(float x, float y, const float *from, const float *to);
static struct span swung_span(struct span across, float start, float step, float most);
static uint32_t swung_pixel(const struct sprite_image *image, int32_t x, int32_t y);
static uint32_t sample_clear_edge(const struct sprite_image *image, float x, float y);
static uint32_t edge_faded(const struct sprite_image *image, float x, float y);
static int finish_runs(struct sprite_image *image);

int sprite_image_make(struct sprite_image *image, int width, int height) {
  memset(image, 0, sizeof *image);
  if (width <= 0 || height <= 0) return 1;
  image->pixels = malloc((size_t)width * (size_t)height * sizeof image->pixels[0]);
  if (!image->pixels) return 1;
  image->width = width;
  image->height = height;
  return 0;
}

int sprite_image_prepare(struct sprite_image *image) {
  const size_t count = (size_t)image->width * (size_t)image->height;
  image->opaque = 1;
  for (size_t i = 0; i < count; i++) {
    image->pixels[i] = sprite_premultiply(image->pixels[i]);
    if (alpha_of(image->pixels[i]) != SPRITE_FULL_OPACITY) image->opaque = 0;
  }
  free(image->runs);
  free(image->row_runs);
  image->runs = malloc(((size_t)count_runs(image) + 1) * sizeof image->runs[0]);
  image->row_runs = malloc(((size_t)image->height + 1) * sizeof image->row_runs[0]);
  if (!image->runs || !image->row_runs) return 1;
  build_runs(image);
  return 0;
}

void sprite_image_free(struct sprite_image *image) {
  free(image->pixels);
  free(image->runs);
  free(image->row_runs);
  memset(image, 0, sizeof *image);
}

void sprite_fill(const struct sprite_frame *frame, struct sprite_rect rect, uint32_t colour) {
  const struct span across = clip_span(rect.x, rect.width, frame->width);
  const struct span down = clip_span(rect.y, rect.height, frame->height);
  const uint32_t solid = colour | SPRITE_OPAQUE;
  for (int y = down.from; y < down.to; y++) {
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) row[x] = solid;
  }
}

void sprite_fill_blend(const struct sprite_frame *frame, struct sprite_rect rect, uint32_t colour,
  int opacity) {
  if (opacity <= 0) return;
  if (opacity >= SPRITE_FULL_OPACITY) {
    sprite_fill(frame, rect, colour);
    return;
  }
  const struct span across = clip_span(rect.x, rect.width, frame->width);
  const struct span down = clip_span(rect.y, rect.height, frame->height);
  const uint32_t tint = scale_pixel(colour | SPRITE_OPAQUE, (uint32_t)opacity);
  for (int y = down.from; y < down.to; y++) {
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) row[x] = sprite_mix(row[x], tint);
  }
}

void sprite_fill_rounded(const struct sprite_frame *frame, struct sprite_rect rect, int radius,
  uint32_t colour) {
  const int most = (rect.width < rect.height ? rect.width : rect.height) / 2;
  const int corner = radius < most ? radius : most;
  for (int row = 0; row < rect.height; row++) {
    const int inset = rounded_inset(row, rect.height, corner);
    const struct sprite_rect line = {rect.x + inset, rect.y + row, rect.width - 2 * inset, 1};
    sprite_fill(frame, line, colour);
  }
}

void sprite_fill_rounded_blend(const struct sprite_frame *frame, struct sprite_rect rect,
  int radius, uint32_t colour, int opacity) {
  const int most = (rect.width < rect.height ? rect.width : rect.height) / 2;
  const int corner = radius < most ? radius : most;
  for (int row = 0; row < rect.height; row++) {
    const int inset = rounded_inset(row, rect.height, corner);
    const struct sprite_rect line = {rect.x + inset, rect.y + row, rect.width - 2 * inset, 1};
    sprite_fill_blend(frame, line, colour, opacity);
  }
}

void sprite_ring_blend(const struct sprite_frame *frame, struct sprite_rect rect, int thickness,
  uint32_t colour, int opacity) {
  const int most = (rect.width < rect.height ? rect.width : rect.height) / 2;
  if (thickness >= most) {
    sprite_fill_rounded_blend(frame, rect, most, colour, opacity);
    return;
  }
  const struct sprite_rect hole = {rect.x + thickness, rect.y + thickness,
    rect.width - 2 * thickness, rect.height - 2 * thickness};
  for (int row = 0; row < rect.height; row++) {
    const int outer = rounded_inset(row, rect.height, most);
    const int left = rect.x + outer;
    const int right = rect.x + rect.width - outer;
    const int hole_row = rect.y + row - hole.y;
    if (hole_row < 0 || hole_row >= hole.height) {
      sprite_fill_blend(frame, (struct sprite_rect){left, rect.y + row, right - left, 1}, colour,
        opacity);
      continue;
    }
    const int inner = rounded_inset(hole_row, hole.height, most - thickness);
    const int hole_left = hole.x + inner;
    const int hole_right = hole.x + hole.width - inner;
    sprite_fill_blend(frame, (struct sprite_rect){left, rect.y + row, hole_left - left, 1}, colour,
      opacity);
    sprite_fill_blend(frame, (struct sprite_rect){hole_right, rect.y + row, right - hole_right, 1},
      colour, opacity);
  }
}

void sprite_fill_rounded_ring(const struct sprite_frame *frame, struct sprite_rect rect,
  int radius, int border, uint32_t colour) {
  const int most = (rect.width < rect.height ? rect.width : rect.height) / 2;
  const int corner = radius < most ? radius : most;
  const int inner_height = rect.height - 2 * border;
  const int inner_corner = corner > border ? corner - border : 0;
  for (int row = 0; row < rect.height; row++) {
    const int inset = rounded_inset(row, rect.height, corner);
    const int inner_row = row - border;
    const int through = inner_row < 0 || inner_row >= inner_height || rect.width <= 2 * border;
    const int left = rect.x + inset;
    const int right = rect.x + rect.width - inset;
    if (through) {
      sprite_fill(frame, (struct sprite_rect){left, rect.y + row, right - left, 1}, colour);
      continue;
    }
    const int hole = border + rounded_inset(inner_row, inner_height, inner_corner);
    const int hole_left = rect.x + (hole > inset ? hole : inset);
    const int hole_right = rect.x + rect.width - (hole > inset ? hole : inset);
    sprite_fill(frame, (struct sprite_rect){left, rect.y + row, hole_left - left, 1}, colour);
    sprite_fill(frame, (struct sprite_rect){hole_right, rect.y + row, right - hole_right, 1},
      colour);
  }
}

void sprite_copy(const struct sprite_frame *frame, const struct sprite_image *image, int x, int y) {
  const struct span across = clip_span(x, image->width, frame->width);
  const struct span down = clip_span(y, image->height, frame->height);
  if (across.to <= across.from) return;
  const size_t bytes = (size_t)(across.to - across.from) * sizeof frame->pixels[0];
  for (int row = down.from; row < down.to; row++) {
    const uint32_t *source = image->pixels + (size_t)(row - y) * (size_t)image->width +
      (across.from - x);
    memcpy(frame->pixels + (size_t)row * (size_t)frame->stride + across.from, source, bytes);
  }
}

void sprite_copy_area(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect area, int x, int y) {
  const struct span inside_across = clip_span(area.x, area.width, image->width);
  const struct span inside_down = clip_span(area.y, area.height, image->height);
  const int left = x + inside_across.from - area.x;
  const int top = y + inside_down.from - area.y;
  const struct span across = clip_span(left, inside_across.to - inside_across.from, frame->width);
  const struct span down = clip_span(top, inside_down.to - inside_down.from, frame->height);
  if (across.to <= across.from || !image->pixels) return;
  const size_t bytes = (size_t)(across.to - across.from) * sizeof frame->pixels[0];
  for (int row = down.from; row < down.to; row++) {
    const uint32_t *source = image->pixels +
      (size_t)(inside_down.from + row - top) * (size_t)image->width +
      (inside_across.from + across.from - left);
    memcpy(frame->pixels + (size_t)row * (size_t)frame->stride + across.from, source, bytes);
  }
}

void sprite_blend(const struct sprite_frame *frame, const struct sprite_image *image, int x, int y,
  int opacity) {
  if (opacity <= 0 || !image->runs) return;
  const struct span down = clip_span(y, image->height, frame->height);
  for (int row = down.from; row < down.to; row++) {
    const int line = row - y;
    uint32_t *target = frame->pixels + (size_t)row * (size_t)frame->stride;
    const uint32_t *source = image->pixels + (size_t)line * (size_t)image->width;
    for (uint32_t i = image->row_runs[line]; i < image->row_runs[line + 1]; i++) {
      const struct sprite_run run = image->runs[i];
      const struct span kept = clip_span(x + run.start, run.length, frame->width);
      if (kept.to <= kept.from) continue;
      blend_run(target + kept.from, source + (kept.from - x), kept.to - kept.from, run.kind,
        opacity);
    }
  }
}

void sprite_draw(const struct sprite_frame *frame, const struct sprite_image *image, int x, int y,
  int opacity) {
  if (image->opaque && opacity >= SPRITE_FULL_OPACITY) sprite_copy(frame, image, x, y);
  else sprite_blend(frame, image, x, y, opacity);
}

void sprite_draw_scaled(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_area area, int opacity) {
  if (area.width <= 0 || area.height <= 0 || opacity <= 0 || !image->pixels) return;
  const struct span across = clip_span((int)floorf(area.x),
    (int)ceilf(area.x + area.width) - (int)floorf(area.x), frame->width);
  const struct span down = clip_span((int)floorf(area.y),
    (int)ceilf(area.y + area.height) - (int)floorf(area.y), frame->height);
  if (across.to <= across.from || across.to - across.from > SCALED_COLUMNS) return;
  const float step_x = (float)image->width / area.width;
  const float step_y = (float)image->height / area.height;
  static int columns[SCALED_COLUMNS];
  static int column_weights[SCALED_COLUMNS];
  for (int x = across.from; x < across.to; x++) {
    columns[x - across.from] = sample_place((float)x, area.x, step_x,
      &column_weights[x - across.from]);
  }
  for (int y = down.from; y < down.to; y++) {
    int down_weight = 0;
    const int row = sample_place((float)y, area.y, step_y, &down_weight);
    uint32_t *target = frame->pixels + (size_t)y * (size_t)frame->stride;
    const int rows_inside = row >= 0 && row + 1 < image->height;
    const uint32_t *upper = image->pixels + (size_t)(rows_inside ? row : 0) * (size_t)image->width;
    const uint32_t *lower = upper + image->width;
    for (int x = across.from; x < across.to; x++) {
      const int i = x - across.from;
      const int column = columns[i];
      const int inside = rows_inside && column >= 0 && column + 1 < image->width;
      uint32_t pixel = 0;
      if (inside) {
        const uint32_t a = upper[column];
        const uint32_t b = upper[column + 1];
        const uint32_t c = lower[column];
        const uint32_t d = lower[column + 1];
        if (!(a | b | c | d)) continue;
        const int flat = a == b && a == c && a == d;
        pixel = flat ? a : lerp_premultiplied(lerp_premultiplied(a, b, column_weights[i]),
          lerp_premultiplied(c, d, column_weights[i]), down_weight);
      } else {
        pixel = bilinear_premultiplied(image, column, row, column_weights[i], down_weight);
      }
      if (!pixel) continue;
      if (opacity < SPRITE_FULL_OPACITY) pixel = scale_pixel(pixel, (uint32_t)opacity);
      target[x] = pixel >= SPRITE_OPAQUE ? pixel : sprite_mix(target[x], pixel);
    }
  }
}

void sprite_row_span(const struct sprite_frame *frame, int y, const uint32_t *source,
  int source_width, struct sprite_span target, struct sprite_span sampled) {
  if (y < 0 || y >= frame->height || target.to <= target.from || source_width <= 0) return;
  const float step = (sampled.to - sampled.from) / (target.to - target.from);
  uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
  const int whole_from = (int)ceilf(target.from);
  const int whole_to = (int)floorf(target.to);
  const struct span inside = clip_span(whole_from, whole_to - whole_from, frame->width);
  if (inside.to > inside.from) {
    const int32_t step_fixed = (int32_t)lroundf(step * 65536.0f);
    int32_t place = (int32_t)lroundf((sampled.from + ((float)inside.from + 0.5f - target.from) *
      step) * 65536.0f);
    copy_span(row + inside.from, inside.to - inside.from, source, source_width, place, step_fixed);
  }
  const int left = (int)floorf(target.from);
  const int right = (int)floorf(target.to);
  blend_span_end(row, frame->width, left, fminf((float)left + 1, target.to) - target.from,
    sample_span(source, source_width, sampled.from));
  if (right != left && (float)right < target.to) {
    blend_span_end(row, frame->width, right, target.to - (float)right,
      sample_span(source, source_width, sampled.to - 0.5f));
  }
}

void sprite_row_fit(const struct sprite_frame *frame, int y, const uint32_t *source,
  int source_width, struct sprite_span target) {
  if (y < 0 || y >= frame->height || target.to <= target.from || source_width <= 1) return;
  uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
  const int left = (int)ceilf(target.from);
  const int right = (int)floorf(target.to);
  const int half = source_width / 2;
  const int wide = right - left;
  if (wide > 0) {
    const int gap = wide - source_width;
    const int middle = gap < half ? gap : half;
    if (gap > 0) copy_row_part(row, frame->width, source, half - middle / 2, left + half, middle);
    const int left_part = wide >= source_width ? half : wide / 2;
    const int right_part = wide >= source_width ? source_width - half : wide - left_part;
    copy_row_part(row, frame->width, source, 0, left, left_part);
    copy_row_part(row, frame->width, source, source_width - right_part, right - right_part,
      right_part);
  }
  const int first = (int)floorf(target.from);
  blend_span_end(row, frame->width, first, fminf((float)first + 1, target.to) - target.from,
    source[0] | SPRITE_OPAQUE);
  if (right >= first + 1 && (float)right < target.to) {
    blend_span_end(row, frame->width, right, target.to - (float)right,
      source[source_width - 1] | SPRITE_OPAQUE);
  }
}

void sprite_draw_nearest(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_area area, int opacity) {
  if (area.width <= 0 || area.height <= 0 || opacity <= 0 || !image->pixels) return;
  const struct span across = clip_span((int)lroundf(area.x),
    (int)lroundf(area.x + area.width) - (int)lroundf(area.x), frame->width);
  const struct span down = clip_span((int)lroundf(area.y),
    (int)lroundf(area.y + area.height) - (int)lroundf(area.y), frame->height);
  if (across.to <= across.from || across.to - across.from > SCALED_COLUMNS) return;
  const float step_x = (float)image->width / area.width;
  const float step_y = (float)image->height / area.height;
  static int columns[SCALED_COLUMNS];
  for (int x = across.from; x < across.to; x++) {
    const int column = (int)(((float)x + 0.5f - area.x) * step_x);
    columns[x - across.from] = column < image->width ? column : image->width - 1;
  }
  for (int y = down.from; y < down.to; y++) {
    const int line = (int)(((float)y + 0.5f - area.y) * step_y);
    const uint32_t *source = image->pixels +
      (size_t)(line < image->height ? line : image->height - 1) * (size_t)image->width;
    uint32_t *target = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) {
      uint32_t pixel = source[columns[x - across.from] < 0 ? 0 : columns[x - across.from]];
      if (!pixel) continue;
      if (opacity < SPRITE_FULL_OPACITY) pixel = scale_pixel(pixel, (uint32_t)opacity);
      target[x] = pixel >= SPRITE_OPAQUE ? pixel : sprite_mix(target[x], pixel);
    }
  }
}

int sprite_image_shade(struct sprite_image *out, const struct sprite_image *from, uint32_t colour,
  int share) {
  if (sprite_image_make(out, from->width, from->height)) return 1;
  const uint32_t keep = (uint32_t)(SPRITE_FULL_OPACITY - share);
  const uint32_t toward = scale_pixel(colour & 0x00ffffffU, (uint32_t)share);
  const size_t count = (size_t)from->width * (size_t)from->height;
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = from->pixels[i];
    const uint32_t alpha = pixel >> 24;
    const uint32_t colour_part = scale_pixel(pixel, keep) + scale_pixel(toward, alpha);
    out->pixels[i] = (pixel & SPRITE_OPAQUE) | (colour_part & 0x00ffffffU);
  }
  out->opaque = from->opaque;
  return from->runs ? copy_runs(out, from) : 0;
}

void sprite_draw_mirrored(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect place, int mirror, int opacity) {
  if (opacity <= 0 || place.width <= 0 || place.height <= 0 || !image->pixels) return;
  const struct span across = clip_span(place.x, place.width, frame->width);
  const struct span down = clip_span(place.y, place.height, frame->height);
  const float step_x = (float)image->width / (float)place.width;
  const float step_y = (float)image->height / (float)place.height;
  const uint32_t factor = (uint32_t)(opacity < SPRITE_FULL_OPACITY ? opacity
    : SPRITE_FULL_OPACITY);
  for (int y = down.from; y < down.to; y++) {
    const int row = mirror & SPRITE_MIRROR_DOWN ? place.y + place.height - 1 - y : y - place.y;
    const float source_y = ((float)row + 0.5f) * step_y - 0.5f;
    uint32_t *target = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) {
      const int column = mirror & SPRITE_MIRROR_ACROSS ? place.x + place.width - 1 - x
        : x - place.x;
      const float source_x = ((float)column + 0.5f) * step_x - 0.5f;
      uint32_t pixel = bilinear(image->pixels, image->width, image->height, image->width, source_x,
        source_y);
      if (factor < SPRITE_FULL_OPACITY) pixel = scale_pixel(pixel, factor);
      if (pixel >> 24) target[x] = sprite_mix(target[x], pixel);
    }
  }
}

void sprite_draw_fitted(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect rect, int opacity) {
  if (opacity <= 0 || rect.width <= 0 || rect.height <= 0 || !image->pixels) return;
  if (rect.width == image->width && rect.height == image->height) {
    sprite_draw(frame, image, rect.x, rect.y, opacity);
    return;
  }
  const struct span across = clip_span(rect.x, rect.width, frame->width);
  const struct span down = clip_span(rect.y, rect.height, frame->height);
  const float step_x = (float)image->width / (float)rect.width;
  const float step_y = (float)image->height / (float)rect.height;
  for (int y = down.from; y < down.to; y++) {
    const float source_y = ((float)(y - rect.y) + 0.5f) * step_y - 0.5f;
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) {
      const float source_x = ((float)(x - rect.x) + 0.5f) * step_x - 0.5f;
      const uint32_t pixel = bilinear(image->pixels, image->width, image->height, image->width,
        source_x, source_y);
      if (!alpha_of(pixel)) continue;
      const uint32_t shown = opacity >= SPRITE_FULL_OPACITY ? pixel
        : scale_pixel(pixel, (uint32_t)opacity);
      row[x] = sprite_mix(row[x], shown);
    }
  }
}

void sprite_tile(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect rect, int origin_x, int origin_y) {
  const struct span across = clip_span(rect.x, rect.width, frame->width);
  const struct span down = clip_span(rect.y, rect.height, frame->height);
  if (across.to <= across.from || !image->pixels) return;
  for (int y = down.from; y < down.to; y++) {
    const int line = wrap(y - origin_y, image->height);
    const uint32_t *source = image->pixels + (size_t)line * (size_t)image->width;
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride + across.from;
    tile_row(row, source, image->width, wrap(across.from - origin_x, image->width),
      across.to - across.from, image->opaque);
  }
}

void sprite_tile_blend(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_rect rect, int origin_x, int origin_y, int opacity) {
  if (opacity <= 0) return;
  if (opacity >= SPRITE_FULL_OPACITY) {
    sprite_tile(frame, image, rect, origin_x, origin_y);
    return;
  }
  const struct span across = clip_span(rect.x, rect.width, frame->width);
  const struct span down = clip_span(rect.y, rect.height, frame->height);
  if (across.to <= across.from || !image->pixels) return;
  for (int y = down.from; y < down.to; y++) {
    const uint32_t *source = image->pixels + (size_t)wrap(y - origin_y, image->height) *
      (size_t)image->width;
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) {
      const uint32_t pixel = source[wrap(x - origin_x, image->width)];
      if (pixel) row[x] = sprite_mix(row[x], scale_pixel(pixel, (uint32_t)opacity));
    }
  }
}

void sprite_strip(const struct sprite_frame *frame, const struct sprite_image *image, int top,
  int offset) {
  const struct sprite_rect band = {0, top, frame->width, image->height};
  sprite_tile(frame, image, band, -offset, top);
}

void sprite_line(const struct sprite_frame *frame, float x0, float y0, float x1, float y1,
  int thickness, uint32_t colour) {
  const float length = hypotf(x1 - x0, y1 - y0);
  const int steps = (int)ceilf(length) + 1;
  const int half = thickness / 2;
  for (int i = 0; i < steps; i++) {
    const float t = steps > 1 ? (float)i / (float)(steps - 1) : 0.0f;
    const int x = (int)lroundf(x0 + (x1 - x0) * t);
    const int y = (int)lroundf(y0 + (y1 - y0) * t);
    sprite_fill(frame, (struct sprite_rect){x - half, y - half, thickness, thickness}, colour);
  }
}

void sprite_line_blend(const struct sprite_frame *frame, int x0, int y0, int x1, int y1,
  uint32_t colour, int opacity) {
  const int across = abs(x1 - x0);
  const int down = abs(y1 - y0);
  const int steps = across > down ? across : down;
  for (int i = 0; i <= steps; i++) {
    const int x = steps ? x0 + (int)lroundf((float)((x1 - x0) * i) / (float)steps) : x0;
    const int y = steps ? y0 + (int)lroundf((float)((y1 - y0) * i) / (float)steps) : y0;
    sprite_fill_blend(frame, (struct sprite_rect){x, y, 1, 1}, colour, opacity);
  }
}

void sprite_disc(const struct sprite_frame *frame, float x, float y, float radius, uint32_t colour,
  int opacity) {
  const struct disc_shape disc = {x, y, radius};
  const struct shape_bounds bounds = {x - radius, y - radius, x + radius, y + radius};
  fill_shape(frame, bounds, disc_distance, &disc, colour, opacity);
}

void sprite_ring(const struct sprite_frame *frame, float x, float y, float outer, float width,
  uint32_t colour, int opacity) {
  const float half = fminf(width, outer) / 2;
  const struct ring_shape ring = {x, y, outer - half, half};
  const struct shape_bounds bounds = {x - outer, y - outer, x + outer, y + outer};
  fill_shape(frame, bounds, ring_distance, &ring, colour, opacity);
}

void sprite_segment(const struct sprite_frame *frame, const float ends[4], float width, int round,
  uint32_t colour, int opacity) {
  const float length = hypotf(ends[2] - ends[0], ends[3] - ends[1]);
  const int point = length < 1.0e-4f;
  const struct segment_shape segment = {ends[0], ends[1],
    point ? 1.0f : (ends[2] - ends[0]) / length, point ? 0.0f : (ends[3] - ends[1]) / length,
    length, width / 2, round};
  const float reach = width / 2;
  const struct shape_bounds bounds = {fminf(ends[0], ends[2]) - reach,
    fminf(ends[1], ends[3]) - reach, fmaxf(ends[0], ends[2]) + reach,
    fmaxf(ends[1], ends[3]) + reach};
  fill_shape(frame, bounds, segment_distance, &segment, colour, opacity);
}

void sprite_arc_band(const struct sprite_frame *frame, const struct sprite_arc *arc,
  uint32_t colour, int opacity) {
  const float half = fminf(arc->width, arc->outer) / 2;
  const float start = arc->start_degrees * DEGREES_TO_RADIANS;
  const float sweep = fminf(fabsf(arc->sweep_degrees), 360.0f) * DEGREES_TO_RADIANS;
  struct arc_shape shape = {arc->x, arc->y, arc->outer - half, half, start, sweep, {{0}},
    arc->round};
  for (int end = 0; end < 2; end++) {
    const float angle = start + (end ? sweep : 0.0f);
    shape.ends[end][0] = cosf(angle);
    shape.ends[end][1] = sinf(angle);
  }
  fill_shape(frame, arc_bounds(&shape, arc->outer), arc_distance, &shape, colour, opacity);
}

void sprite_box(const struct sprite_frame *frame, const float box[4], float radius,
  uint32_t colour, int opacity) {
  const float most = fminf(box[2], box[3]) / 2;
  const struct box_shape shape = {box[0] + box[2] / 2, box[1] + box[3] / 2, box[2] / 2,
    box[3] / 2, fmaxf(0.0f, fminf(radius, most))};
  const struct shape_bounds bounds = {box[0], box[1], box[0] + box[2], box[1] + box[3]};
  fill_shape(frame, bounds, box_distance, &shape, colour, opacity);
}

void sprite_polygon(const struct sprite_frame *frame, const float (*points)[2], int count,
  uint32_t colour, int opacity) {
  if (count < 3) return;
  struct shape_bounds bounds = {points[0][0], points[0][1], points[0][0], points[0][1]};
  for (int i = 1; i < count; i++) {
    bounds.left = fminf(bounds.left, points[i][0]);
    bounds.top = fminf(bounds.top, points[i][1]);
    bounds.right = fmaxf(bounds.right, points[i][0]);
    bounds.bottom = fmaxf(bounds.bottom, points[i][1]);
  }
  const struct polygon_shape shape = {points, count};
  fill_shape(frame, bounds, polygon_distance, &shape, colour, opacity);
}

void sprite_draw_turned(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn turn, int opacity) {
  sprite_draw_turned_within(frame, image, turn, opacity, NULL);
}

void sprite_draw_turned_within(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn turn, int opacity, const uint8_t *inside) {
  if (opacity <= 0 || turn.scale <= 0 || !image->pixels) return;
  const float angle = turn.degrees * DEGREES_TO_RADIANS;
  const float c = cosf(angle);
  const float s = sinf(angle);
  const float reach = hypotf((float)image->width, (float)image->height) * turn.scale / 2 + 1;
  const float half_width = ((float)image->width + 1) * turn.scale / 2;
  const float half_height = ((float)image->height + 1) * turn.scale / 2;
  const float reach_x = fminf(reach, half_width * fabsf(c) + half_height * fabsf(s) + 1);
  const float reach_y = fminf(reach, half_width * fabsf(s) + half_height * fabsf(c) + 1);
  const struct span across = clip_span((int)floorf(turn.x - reach_x), (int)ceilf(2 * reach_x) + 1,
    frame->width);
  const struct span down = clip_span((int)floorf(turn.y - reach_y), (int)ceilf(2 * reach_y) + 1,
    frame->height);
  for (int y = down.from; y < down.to; y++) {
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    const float dy = (float)y + 0.5f - turn.y;
    for (int x = across.from; x < across.to; x++) {
      const float dx = (float)x + 0.5f - turn.x;
      const float source_x = (c * dx + s * dy) / turn.scale + (float)image->width / 2;
      const float source_y = (c * dy - s * dx) / turn.scale + (float)image->height / 2;
      uint32_t pixel = sample_clear_edge(image, source_x - 0.5f, source_y - 0.5f);
      if (!pixel) continue;
      const int kept = inside ? opacity * inside[(size_t)y * (size_t)frame->width + (size_t)x] /
        SPRITE_FULL_OPACITY : opacity;
      if (kept <= 0) continue;
      if (kept < SPRITE_FULL_OPACITY) pixel = scale_pixel(pixel, (uint32_t)kept);
      row[x] = sprite_mix(row[x], pixel);
    }
  }
}

void sprite_draw_swung(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_turn turn) {
  if (!image->pixels) return;
  const float angle = turn.degrees * DEGREES_TO_RADIANS;
  const float c = cosf(angle);
  const float s = sinf(angle);
  const float half_width = (float)image->width / 2;
  const float half_height = (float)image->height / 2;
  const float reach_x = half_width * fabsf(c) + half_height * fabsf(s);
  const float reach_y = half_width * fabsf(s) + half_height * fabsf(c);
  const struct span wide = clip_span((int)floorf(turn.x - reach_x), (int)ceilf(2 * reach_x) + 1,
    frame->width);
  const struct span down = clip_span((int)floorf(turn.y - reach_y), (int)ceilf(2 * reach_y) + 1,
    frame->height);
  const int32_t step_x = (int32_t)lroundf(c * SWUNG_ONE);
  const int32_t step_y = (int32_t)lroundf(-s * SWUNG_ONE);
  for (int y = down.from; y < down.to; y++) {
    const float dx = 0.5f - turn.x;
    const float dy = (float)y + 0.5f - turn.y;
    const float start_x = c * dx + s * dy + half_width - 0.5f;
    const float start_y = c * dy - s * dx + half_height - 0.5f;
    const struct span middle = swung_span(wide, start_x, c, (float)image->width - 1);
    const struct span across = swung_span(middle, start_y, -s, (float)image->height - 1);
    int32_t x = (int32_t)((start_x + c * (float)across.from) * SWUNG_ONE);
    int32_t from_top = (int32_t)((start_y - s * (float)across.from) * SWUNG_ONE);
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int at = across.from; at < across.to; at++, x += step_x, from_top += step_y) {
      const uint32_t pixel = swung_pixel(image, x, from_top);
      if (pixel) row[at] = sprite_mix(row[at], pixel);
    }
  }
}

static struct span swung_span(struct span across, float start, float step, float most) {
  if (fabsf(step) < 1.0e-4f) {
    if (start < SWUNG_EDGE || start > most - SWUNG_EDGE) across.to = across.from;
    return across;
  }
  const float one = (SWUNG_EDGE - start) / step;
  const float other = (most - SWUNG_EDGE - start) / step;
  const int first = (int)ceilf(fminf(one, other));
  const int last = (int)floorf(fmaxf(one, other)) + 1;
  if (first > across.from) across.from = first;
  if (last < across.to) across.to = last;
  return across;
}

static uint32_t swung_pixel(const struct sprite_image *image, int32_t x, int32_t y) {
  const uint32_t *top = image->pixels + (size_t)(y >> 16) * (size_t)image->width + (x >> 16);
  const uint32_t *low = top + image->width;
  if (!(top[0] | top[1] | low[0] | low[1])) return 0;
  const uint32_t right = (uint32_t)(x & 0xffff) >> 8;
  const uint32_t under = (uint32_t)(y & 0xffff) >> 8;
  const uint32_t d = right * under >> 8;
  const uint32_t weights[4] = {256 - right - under + d, right - d, under - d, d};
  const uint32_t corners[4] = {top[0], top[1], low[0], low[1]};
  uint32_t red_blue = 0;
  uint32_t alpha_green = 0;
  for (int i = 0; i < 4; i++) {
    red_blue += (corners[i] & CHANNEL_PAIR) * weights[i];
    alpha_green += (corners[i] >> 8 & CHANNEL_PAIR) * weights[i];
  }
  return (red_blue >> 8 & CHANNEL_PAIR) | (alpha_green & ~CHANNEL_PAIR);
}

void sprite_scale(const uint32_t *source, int source_width, int source_height, int source_stride,
  uint32_t *out, int out_width, int out_height) {
  const float step_x = (float)source_width / (float)out_width;
  const float step_y = (float)source_height / (float)out_height;
  for (int y = 0; y < out_height; y++) {
    const float source_y = ((float)y + 0.5f) * step_y - 0.5f;
    for (int x = 0; x < out_width; x++) {
      const float source_x = ((float)x + 0.5f) * step_x - 0.5f;
      out[(size_t)y * (size_t)out_width + (size_t)x] = bilinear(source, source_width,
        source_height, source_stride, source_x, source_y);
    }
  }
}

int sprite_image_mix(struct sprite_image *out, const struct sprite_image *from,
  const struct sprite_image *toward, int share, int top, int rows) {
  const int same = from->width == toward->width && from->height == toward->height &&
    out->width == from->width && out->height == from->height;
  if (!same || !out->pixels) return 1;
  const struct span down = clip_span(top, rows, from->height);
  const size_t first = (size_t)down.from * (size_t)from->width;
  const size_t end = down.to > down.from ? (size_t)down.to * (size_t)from->width : first;
  const uint32_t keep = (uint32_t)(SPRITE_FULL_OPACITY - share);
  for (size_t i = first; i < end; i++) {
    const uint32_t a = from->pixels[i];
    const uint32_t b = toward->pixels[i];
    const uint32_t red_blue = scale_pair(a & CHANNEL_PAIR, keep) +
      scale_pair(b & CHANNEL_PAIR, (uint32_t)share);
    const uint32_t green = scale_pair(a >> 8 & 0xffU, keep) + scale_pair(b >> 8 & 0xffU,
      (uint32_t)share);
    out->pixels[i] = red_blue | green << 8 | SPRITE_OPAQUE;
  }
  out->opaque = 1;
  return 0;
}

int sprite_image_rotate(struct sprite_image *out, const struct sprite_image *from, float turns) {
  const int side = (int)ceilf(hypotf((float)from->width, (float)from->height));
  if (sprite_image_make(out, side, side)) return 1;
  const float angle = turns * FULL_TURN;
  const float cosine = cosf(angle);
  const float sine = sinf(angle);
  const float middle = (float)side / 2.0f;
  for (int y = 0; y < side; y++) {
    for (int x = 0; x < side; x++) {
      const float dx = (float)x + 0.5f - middle;
      const float dy = (float)y + 0.5f - middle;
      const float source_x = cosine * dx + sine * dy + (float)from->width / 2.0f - 0.5f;
      const float source_y = -sine * dx + cosine * dy + (float)from->height / 2.0f - 0.5f;
      const int inside = source_x > -1.0f && source_y > -1.0f &&
        source_x < (float)from->width && source_y < (float)from->height;
      out->pixels[(size_t)y * (size_t)side + (size_t)x] = inside
        ? edge_faded(from, source_x, source_y) : 0;
    }
  }
  return finish_runs(out);
}

int sprite_image_warp(struct sprite_image *out, const struct sprite_image *from, int width,
  int height, sprite_warp source_of) {
  if (sprite_image_make(out, width, height)) return 1;
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const struct sprite_point at = source_of(from,
        (struct sprite_point){((float)x + 0.5f) / (float)width, ((float)y + 0.5f) / (float)height});
      const int inside = at.x > -1.0f && at.y > -1.0f && at.x < (float)from->width &&
        at.y < (float)from->height;
      out->pixels[(size_t)y * (size_t)width + (size_t)x] = inside ? edge_faded(from, at.x, at.y)
        : 0;
    }
  }
  return finish_runs(out);
}

int sprite_image_quarter_turn(struct sprite_image *out, const struct sprite_image *from) {
  if (sprite_image_make(out, from->height, from->width)) return 1;
  for (int y = 0; y < from->height; y++) {
    for (int x = 0; x < from->width; x++) {
      out->pixels[(size_t)x * (size_t)out->width + (size_t)(from->height - 1 - y)] =
        from->pixels[(size_t)y * (size_t)from->width + (size_t)x];
    }
  }
  return finish_runs(out);
}

int sprite_image_crop(struct sprite_image *out, const struct sprite_image *from,
  struct sprite_rect area) {
  const struct span across = clip_span(area.x, area.width, from->width);
  const struct span down = clip_span(area.y, area.height, from->height);
  if (sprite_image_make(out, across.to - across.from, down.to - down.from)) return 1;
  for (int y = down.from; y < down.to; y++) {
    memcpy(out->pixels + (size_t)(y - down.from) * (size_t)out->width,
      from->pixels + (size_t)y * (size_t)from->width + across.from,
      (size_t)out->width * sizeof out->pixels[0]);
  }
  return finish_runs(out);
}

int sprite_image_tint(struct sprite_image *out, const struct sprite_image *from, uint32_t colour,
  int share) {
  if (sprite_image_make(out, from->width, from->height)) return 1;
  const size_t count = (size_t)from->width * (size_t)from->height;
  for (size_t i = 0; i < count; i++) {
    out->pixels[i] = sprite_mix_colour(from->pixels[i], colour, share) | SPRITE_OPAQUE;
  }
  out->opaque = 1;
  return 0;
}

uint32_t sprite_mix_colour(uint32_t colour, uint32_t toward, int share) {
  return mix_channel(colour, toward, 16, share) | mix_channel(colour, toward, 8, share) |
    mix_channel(colour, toward, 0, share);
}

uint32_t sprite_premultiply(uint32_t straight) {
  const uint32_t alpha = straight >> 24;
  if (alpha == SPRITE_FULL_OPACITY) return straight;
  if (!alpha) return 0;
  return (straight & SPRITE_OPAQUE) | (scale_pixel(straight, alpha) & 0x00ffffffU);
}

uint32_t sprite_mix(uint32_t below, uint32_t premultiplied) {
  const uint32_t keep = SPRITE_FULL_OPACITY - (premultiplied >> 24);
  const uint32_t red_blue = scale_pair(below & CHANNEL_PAIR, keep);
  const uint32_t green = scale_pair(below >> 8 & 0xffU, keep) << 8;
  return (premultiplied + red_blue + green) | SPRITE_OPAQUE;
}

static void fill_shape(const struct sprite_frame *frame, struct shape_bounds bounds,
  shape_distance distance, const void *shape, uint32_t colour, int opacity) {
  if (opacity <= 0) return;
  const int left = (int)floorf(bounds.left - SHAPE_MARGIN);
  const int top = (int)floorf(bounds.top - SHAPE_MARGIN);
  const int right = (int)ceilf(bounds.right + SHAPE_MARGIN);
  const int bottom = (int)ceilf(bounds.bottom + SHAPE_MARGIN);
  const struct span across = clip_span(left, right - left, frame->width);
  const struct span down = clip_span(top, bottom - top, frame->height);
  const uint32_t solid = colour | SPRITE_OPAQUE;
  const int most = opacity < SPRITE_FULL_OPACITY ? opacity : SPRITE_FULL_OPACITY;
  for (int y = down.from; y < down.to; y++) {
    uint32_t *row = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = across.from; x < across.to; x++) {
      const float cover = 0.5f - distance(shape, (float)x + 0.5f, (float)y + 0.5f);
      if (cover <= 0) continue;
      const int alpha = cover >= 1 ? most : (int)lroundf(cover * (float)most);
      if (alpha >= SPRITE_FULL_OPACITY) row[x] = solid;
      else if (alpha > 0) row[x] = sprite_mix(row[x], scale_pixel(solid, (uint32_t)alpha));
    }
  }
}

static float disc_distance(const void *shape, float x, float y) {
  const struct disc_shape *disc = shape;
  return hypotf(x - disc->x, y - disc->y) - disc->radius;
}

static float ring_distance(const void *shape, float x, float y) {
  const struct ring_shape *ring = shape;
  return fabsf(hypotf(x - ring->x, y - ring->y) - ring->middle) - ring->half;
}

static float segment_distance(const void *shape, float x, float y) {
  const struct segment_shape *segment = shape;
  const float dx = x - segment->x;
  const float dy = y - segment->y;
  const float along = dx * segment->along_x + dy * segment->along_y;
  const float aside = dy * segment->along_x - dx * segment->along_y;
  if (segment->round) {
    const float kept = fminf(fmaxf(along, 0.0f), segment->length);
    return hypotf(along - kept, aside) - segment->half;
  }
  const float half_length = segment->length / 2;
  return rounded_box(fabsf(along - half_length) - half_length, fabsf(aside) - segment->half, 0);
}

static float box_distance(const void *shape, float x, float y) {
  const struct box_shape *box = shape;
  return rounded_box(fabsf(x - box->x) - (box->half_width - box->radius),
    fabsf(y - box->y) - (box->half_height - box->radius), box->radius);
}

static float polygon_distance(const void *shape, float x, float y) {
  const struct polygon_shape *polygon = shape;
  float nearest = NO_DISTANCE;
  int inside = 0;
  for (int i = 0; i < polygon->count; i++) {
    const float *from = polygon->points[i];
    const float *to = polygon->points[(i + 1) % polygon->count];
    nearest = fminf(nearest, to_segment(x, y, from, to));
    inside ^= crosses(x, y, from, to);
  }
  return inside ? -nearest : nearest;
}

static float arc_distance(const void *shape, float x, float y) {
  const struct arc_shape *arc = shape;
  const float dx = x - arc->x;
  const float dy = y - arc->y;
  const float radial = hypotf(dx, dy) - arc->middle;
  const float band_gap = fabsf(radial) - arc->half;
  if (band_gap > SHAPE_MARGIN) return band_gap;
  const float turned = fmodf(atan2f(dy, dx) - arc->start + 2 * FULL_TURN, FULL_TURN);
  const int within = turned <= arc->sweep;
  const float band = fabsf(radial) - arc->half;
  const float past_start = within ? 0.0f : FULL_TURN - turned;
  const float past_end = within ? 0.0f : turned - arc->sweep;
  const int nearer_end = past_end < past_start;
  if (arc->round) {
    float cap = NO_DISTANCE;
    for (int end = 0; end < 2; end++) {
      const float cap_x = arc->ends[end][0] * arc->middle;
      const float cap_y = arc->ends[end][1] * arc->middle;
      cap = fminf(cap, hypotf(dx - cap_x, dy - cap_y) - arc->half);
    }
    return within ? fminf(band, cap) : cap;
  }
  if (!within) return rounded_box(arc_end_side(arc, nearer_end, dx, dy), band, 0);
  return fmaxf(band, fmaxf(arc_end_side(arc, 0, dx, dy), arc_end_side(arc, 1, dx, dy)));
}

static struct shape_bounds arc_bounds(const struct arc_shape *arc, float outer) {
  const float inner = fmaxf(0.0f, arc->middle - arc->half);
  struct shape_bounds bounds = {arc->x, arc->y, arc->x, arc->y};
  for (int end = 0; end < 2; end++) {
    for (int ring = 0; ring < 2; ring++) {
      const float reach = ring ? outer : inner;
      const float x = arc->x + arc->ends[end][0] * reach;
      const float y = arc->y + arc->ends[end][1] * reach;
      bounds = (struct shape_bounds){fminf(bounds.left, x), fminf(bounds.top, y),
        fmaxf(bounds.right, x), fmaxf(bounds.bottom, y)};
    }
  }
  for (int quarter = 0; quarter < 4; quarter++) {
    const float angle = (float)quarter * FULL_TURN / 4;
    const float turned = fmodf(angle - arc->start + 2 * FULL_TURN, FULL_TURN);
    if (turned > arc->sweep) continue;
    const float x = arc->x + cosf(angle) * outer;
    const float y = arc->y + sinf(angle) * outer;
    bounds = (struct shape_bounds){fminf(bounds.left, x), fminf(bounds.top, y),
      fmaxf(bounds.right, x), fmaxf(bounds.bottom, y)};
  }
  const float cap = arc->round ? arc->half : 0.0f;
  return (struct shape_bounds){bounds.left - cap, bounds.top - cap, bounds.right + cap,
    bounds.bottom + cap};
}

static float arc_end_side(const struct arc_shape *arc, int end, float x, float y) {
  const float *towards = arc->ends[end];
  const float side = y * towards[0] - x * towards[1];
  return end ? side : -side;
}

static float rounded_box(float across, float down, float radius) {
  const float outside = hypotf(fmaxf(across, 0.0f), fmaxf(down, 0.0f));
  return outside + fminf(fmaxf(across, down), 0.0f) - radius;
}

static float to_segment(float x, float y, const float *from, const float *to) {
  const float run_x = to[0] - from[0];
  const float run_y = to[1] - from[1];
  const float span = run_x * run_x + run_y * run_y;
  const float t = span > 0 ? fminf(fmaxf(((x - from[0]) * run_x + (y - from[1]) * run_y) / span,
    0.0f), 1.0f) : 0.0f;
  return hypotf(x - from[0] - run_x * t, y - from[1] - run_y * t);
}

static int crosses(float x, float y, const float *from, const float *to) {
  if ((from[1] > y) == (to[1] > y)) return 0;
  const float at = from[0] + (y - from[1]) * (to[0] - from[0]) / (to[1] - from[1]);
  return x < at;
}

static uint32_t sample_clear_edge(const struct sprite_image *image, float x, float y) {
  if (x <= -1.0f || y <= -1.0f || x >= (float)image->width || y >= (float)image->height) return 0;
  const int left = (int)floorf(x);
  const int top = (int)floorf(y);
  const int across = (int)((x - (float)left) * 256);
  const int down = (int)((y - (float)top) * 256);
  uint32_t corners[4];
  for (int i = 0; i < 4; i++) {
    const int cx = left + (i & 1);
    const int cy = top + (i >> 1);
    const int inside = cx >= 0 && cy >= 0 && cx < image->width && cy < image->height;
    corners[i] = inside ? image->pixels[(size_t)cy * (size_t)image->width + (size_t)cx] : 0;
  }
  const int flat = corners[0] == corners[1] && corners[0] == corners[2] &&
    corners[0] == corners[3];
  if (flat) return corners[0];
  return lerp_pixel(lerp_pixel(corners[0], corners[1], across),
    lerp_pixel(corners[2], corners[3], across), down);
}

static struct span clip_span(int x, int length, int limit) {
  const int from = x < 0 ? 0 : x;
  const int end = x + length;
  return (struct span){from, end > limit ? limit : end};
}

static uint32_t scale_pair(uint32_t pair, uint32_t factor) {
  const uint32_t product = pair * factor + PAIR_HALF;
  return ((product + (product >> 8 & CHANNEL_PAIR)) >> 8) & CHANNEL_PAIR;
}

static uint32_t scale_pixel(uint32_t pixel, uint32_t factor) {
  const uint32_t red_blue = scale_pair(pixel & CHANNEL_PAIR, factor);
  return red_blue | scale_pair(pixel >> 8 & CHANNEL_PAIR, factor) << 8;
}

static int count_runs(const struct sprite_image *image) {
  int count = 0;
  for (int y = 0; y < image->height; y++) {
    const uint32_t *row = image->pixels + (size_t)y * (size_t)image->width;
    for (int x = 0; x < image->width; x++) {
      const int clear = !alpha_of(row[x]);
      const int starts = !clear && (x == 0 || !alpha_of(row[x - 1]) ||
        kind_of(row[x - 1]) != kind_of(row[x]));
      count += starts;
    }
  }
  return count;
}

static void build_runs(struct sprite_image *image) {
  uint32_t count = 0;
  for (int y = 0; y < image->height; y++) {
    image->row_runs[y] = count;
    const uint32_t *row = image->pixels + (size_t)y * (size_t)image->width;
    int x = 0;
    while (x < image->width) {
      if (!alpha_of(row[x])) {
        x++;
        continue;
      }
      const enum sprite_run_kind kind = kind_of(row[x]);
      const int start = x;
      while (x < image->width && alpha_of(row[x]) && kind_of(row[x]) == kind) x++;
      image->runs[count++] = (struct sprite_run){(uint16_t)start, (uint16_t)(x - start),
        (uint8_t)kind};
    }
  }
  image->row_runs[image->height] = count;
}

static enum sprite_run_kind kind_of(uint32_t pixel) {
  return alpha_of(pixel) == SPRITE_FULL_OPACITY ? SPRITE_RUN_SOLID : SPRITE_RUN_BLEND;
}

static int alpha_of(uint32_t pixel) {
  return (int)(pixel >> 24);
}

static void blend_run(uint32_t *row, const uint32_t *source, int count, int kind, int opacity) {
  if (kind == SPRITE_RUN_SOLID && opacity >= SPRITE_FULL_OPACITY) {
    memcpy(row, source, (size_t)count * sizeof row[0]);
    return;
  }
  if (opacity >= SPRITE_FULL_OPACITY) {
    for (int i = 0; i < count; i++) row[i] = sprite_mix(row[i], source[i]);
    return;
  }
  for (int i = 0; i < count; i++) {
    row[i] = sprite_mix(row[i], scale_pixel(source[i], (uint32_t)opacity));
  }
}

static void tile_row(uint32_t *row, const uint32_t *source, int source_width, int phase,
  int count, int opaque) {
  int done = 0;
  while (done < count) {
    const int left_in_tile = source_width - phase;
    const int piece = left_in_tile < count - done ? left_in_tile : count - done;
    if (opaque) {
      memcpy(row + done, source + phase, (size_t)piece * sizeof row[0]);
    } else {
      for (int i = 0; i < piece; i++) {
        const uint32_t pixel = source[phase + i];
        if (pixel) row[done + i] = sprite_mix(row[done + i], pixel);
      }
    }
    done += piece;
    phase = 0;
  }
}

static int wrap(int value, int size) {
  const int rest = value % size;
  return rest < 0 ? rest + size : rest;
}

static int rounded_inset(int row, int height, int radius) {
  if (radius <= 0) return 0;
  const int from_edge = row < radius ? row : height - 1 - row;
  if (from_edge >= radius) return 0;
  const float rise = (float)radius - (float)from_edge - 0.5f;
  return radius - (int)lroundf(sqrtf((float)(radius * radius) - rise * rise));
}

static uint32_t bilinear(const uint32_t *source, int width, int height, int stride, float x,
  float y) {
  const float clamped_x = fminf(fmaxf(x, 0), (float)(width - 1));
  const float clamped_y = fminf(fmaxf(y, 0), (float)(height - 1));
  const int left = (int)clamped_x;
  const int top = (int)clamped_y;
  const int right = left + 1 < width ? left + 1 : left;
  const int bottom = top + 1 < height ? top + 1 : top;
  const int across = (int)((clamped_x - (float)left) * 256);
  const int down = (int)((clamped_y - (float)top) * 256);
  const uint32_t *upper = source + (size_t)top * (size_t)stride;
  const uint32_t *lower = source + (size_t)bottom * (size_t)stride;
  return lerp_pixel(lerp_pixel(upper[left], upper[right], across),
    lerp_pixel(lower[left], lower[right], across), down);
}

static uint32_t lerp_pixel(uint32_t a, uint32_t b, int weight) {
  uint32_t mixed = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    const int from = (int)(a >> shift & 0xff);
    const int to = (int)(b >> shift & 0xff);
    mixed |= (uint32_t)((from * 256 + (to - from) * weight + 128) >> 8) << shift;
  }
  return mixed;
}

static uint32_t mix_channel(uint32_t colour, uint32_t toward, int shift, int share) {
  const uint32_t from = colour >> shift & 0xffU;
  const uint32_t to = toward >> shift & 0xffU;
  const uint32_t mixed = (to * (uint32_t)share + from * (uint32_t)(SPRITE_FULL_OPACITY - share)) *
    0x8081U >> 23;
  return mixed << shift;
}

static int sample_place(float destination, float start, float step, int *weight) {
  const float source = (destination + 0.5f - start) * step - 0.5f;
  const float whole = floorf(source);
  *weight = (int)((source - whole) * WEIGHT_ONE);
  return (int)whole;
}

static uint32_t sample_at(const struct sprite_image *image, int x, int y) {
  if (x < 0 || y < 0 || x >= image->width || y >= image->height) return 0;
  return image->pixels[(size_t)y * (size_t)image->width + (size_t)x];
}

static uint32_t lerp_premultiplied(uint32_t a, uint32_t b, int weight) {
  const uint32_t keep = (uint32_t)(WEIGHT_ONE - weight);
  const uint32_t take = (uint32_t)weight;
  const uint32_t red_blue = ((a & CHANNEL_PAIR) * keep + (b & CHANNEL_PAIR) * take) >> 8;
  const uint32_t alpha_green = ((a >> 8 & CHANNEL_PAIR) * keep + (b >> 8 & CHANNEL_PAIR) * take) >>
    8;
  return (red_blue & CHANNEL_PAIR) | (alpha_green & CHANNEL_PAIR) << 8;
}

static uint32_t bilinear_premultiplied(const struct sprite_image *image, int x, int y,
  int across, int down) {
  const uint32_t upper = lerp_premultiplied(sample_at(image, x, y), sample_at(image, x + 1, y),
    across);
  const uint32_t lower = lerp_premultiplied(sample_at(image, x, y + 1),
    sample_at(image, x + 1, y + 1), across);
  return lerp_premultiplied(upper, lower, down);
}

static void copy_span(uint32_t *row, int count, const uint32_t *source, int source_width,
  int32_t place, int32_t step) {
  const int32_t limit = (int32_t)source_width - 1;
  const int64_t last = (int64_t)place + (int64_t)step * (count - 1);
  if (place >= 0 && last >= 0 && last >> 16 <= limit) {
    for (int i = 0; i < count; i++, place += step) row[i] = source[place >> 16] | SPRITE_OPAQUE;
    return;
  }
  for (int i = 0; i < count; i++, place += step) {
    int32_t index = place >> 16;
    index = index < 0 ? 0 : index > limit ? limit : index;
    row[i] = source[index] | SPRITE_OPAQUE;
  }
}

static uint32_t sample_span(const uint32_t *source, int source_width, float place) {
  const int index = (int)place;
  return source[index < 0 ? 0 : index >= source_width ? source_width - 1 : index] | SPRITE_OPAQUE;
}

static void blend_span_end(uint32_t *row, int width, int x, float cover, uint32_t pixel) {
  if (x < 0 || x >= width || cover <= 0) return;
  if (cover >= 0.999f) {
    row[x] = pixel;
    return;
  }
  row[x] = sprite_mix(row[x], scale_pixel(pixel, (uint32_t)(cover * 255)));
}

static void copy_row_part(uint32_t *row, int width, const uint32_t *source, int from, int x,
  int count) {
  if (x < 0) {
    from -= x;
    count += x;
    x = 0;
  }
  if (x + count > width) count = width - x;
  if (count > 0) memcpy(row + x, source + from, (size_t)count * sizeof row[0]);
}

static int copy_runs(struct sprite_image *out, const struct sprite_image *from) {
  const size_t rows = (size_t)from->height + 1;
  const size_t runs = (size_t)from->row_runs[from->height] + 1;
  out->runs = malloc(runs * sizeof out->runs[0]);
  out->row_runs = malloc(rows * sizeof out->row_runs[0]);
  if (!out->runs || !out->row_runs) return 1;
  memcpy(out->runs, from->runs, runs * sizeof out->runs[0]);
  memcpy(out->row_runs, from->row_runs, rows * sizeof out->row_runs[0]);
  return 0;
}

static uint32_t edge_faded(const struct sprite_image *image, float x, float y) {
  const uint32_t pixel = bilinear(image->pixels, image->width, image->height, image->width, x, y);
  const float outside_x = x < 0 ? -x : x > (float)(image->width - 1) ? x - (float)(image->width - 1)
    : 0.0f;
  const float outside_y = y < 0 ? -y : y > (float)(image->height - 1)
    ? y - (float)(image->height - 1) : 0.0f;
  const float kept = (1.0f - outside_x) * (1.0f - outside_y);
  return kept >= 1.0f ? pixel : scale_pixel(pixel, (uint32_t)lroundf(kept * 255.0f));
}

static int finish_runs(struct sprite_image *image) {
  const size_t count = (size_t)image->width * (size_t)image->height;
  image->opaque = 1;
  for (size_t i = 0; i < count && image->opaque; i++) {
    image->opaque = alpha_of(image->pixels[i]) == SPRITE_FULL_OPACITY;
  }
  image->runs = malloc(((size_t)count_runs(image) + 1) * sizeof image->runs[0]);
  image->row_runs = malloc(((size_t)image->height + 1) * sizeof image->row_runs[0]);
  if (!image->runs || !image->row_runs) return 1;
  build_runs(image);
  return 0;
}

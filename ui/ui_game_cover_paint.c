#include <string.h>
#include "ui_game_cover_paint.h"
#include "ui_game_cover_rows.h"

#define ROW_LIMIT 2400

struct scaled_columns {
  uint32_t at[ROW_LIMIT];
  uint32_t pixels[ROW_LIMIT];
};

static void paint_scaled(const struct cover_canvas *canvas, const struct cover_image *image,
  struct cover_area place, struct cover_area area, int opacity, const struct cover_tint *tint);
static const uint32_t *read_scaled_row(const struct cover_image *image, int height, int row,
  int count, struct scaled_columns *columns);
static struct cover_row_look look_at(int y, int opacity, const struct cover_tint *tint);
static uint32_t *row_of(const struct cover_canvas *canvas, int y);

struct cover_area cover_area_shared(struct cover_area a, struct cover_area b) {
  return (struct cover_area){a.left > b.left ? a.left : b.left, a.top > b.top ? a.top : b.top,
    a.right < b.right ? a.right : b.right, a.bottom < b.bottom ? a.bottom : b.bottom};
}

int cover_area_empty(struct cover_area area) {
  return area.right <= area.left || area.bottom <= area.top;
}

void cover_paint_plate(const struct cover_canvas *canvas, const struct cover_image *plate) {
  const struct cover_area whole = {0, 0, plate->width, plate->height};
  const struct cover_area area = cover_area_shared(canvas->clip, whole);
  if (cover_area_empty(area)) return;
  const size_t bytes = (size_t)(area.right - area.left) * sizeof *plate->pixels;
  for (int y = area.top; y < area.bottom; y++) {
    memcpy(row_of(canvas, y) + area.left, plate->pixels + y * plate->width + area.left, bytes);
  }
}

void cover_paint_picture(const struct cover_canvas *canvas, const struct cover_image *image,
  struct cover_area place, int opacity, const struct cover_tint *tint) {
  const struct cover_area area = cover_area_shared(canvas->clip, place);
  if (cover_area_empty(area) || opacity <= 0) return;
  const int same_size = place.right - place.left == image->width &&
    place.bottom - place.top == image->height;
  if (!same_size) {
    paint_scaled(canvas, image, place, area, opacity, tint);
    return;
  }
  for (int y = area.top; y < area.bottom; y++) {
    const struct cover_row_look look = look_at(y, opacity, tint);
    const uint32_t *in = image->pixels + (y - place.top) * image->width + area.left - place.left;
    cover_row_paint(row_of(canvas, y) + area.left, in, area.right - area.left, &look);
  }
}

void cover_paint_shine(const struct cover_canvas *canvas, const struct cover_image *logo,
  const struct cover_image *band, int logo_left, int logo_top, int band_left) {
  const struct cover_area on_logo = {logo_left, logo_top, logo_left + logo->width,
    logo_top + logo->height};
  const int left = logo_left + band_left;
  const struct cover_area on_band = {left, logo_top, left + band->width, logo_top + band->height};
  const struct cover_area area = cover_area_shared(canvas->clip,
    cover_area_shared(on_logo, on_band));
  for (int y = area.top; y < area.bottom; y++) {
    const uint32_t *shape = logo->pixels + (y - logo_top) * logo->width - logo_left;
    const uint32_t *light = band->pixels + (y - logo_top) * band->width - left;
    uint32_t *row = row_of(canvas, y);
    for (int x = area.left; x < area.right; x++) {
      const uint32_t share = cover_share_of(shape[x] >> 24, light[x] >> 24);
      if (share) row[x] = cover_mix(row[x], light[x], share);
    }
  }
}

static void paint_scaled(const struct cover_canvas *canvas, const struct cover_image *image,
  struct cover_area place, struct cover_area area, int opacity, const struct cover_tint *tint) {
  const int width = place.right - place.left;
  const int height = place.bottom - place.top;
  const int count = area.right - area.left;
  if (count > ROW_LIMIT) return;
  struct scaled_columns columns;
  const uint32_t step = ((uint32_t)image->width << 16) / (uint32_t)width;
  uint32_t source = (uint32_t)(area.left - place.left) * step + step / 2;
  for (int i = 0; i < count; i++, source += step) columns.at[i] = source >> 16;
  for (int y = area.top; y < area.bottom; y++) {
    const struct cover_row_look look = look_at(y, opacity, tint);
    const uint32_t *in = read_scaled_row(image, height, y - place.top, count, &columns);
    cover_row_paint(row_of(canvas, y) + area.left, in, count, &look);
  }
}

static const uint32_t *read_scaled_row(const struct cover_image *image, int height, int row,
  int count, struct scaled_columns *columns) {
  const int at = (int)(((int64_t)(row * 2 + 1) * image->height * 128) / height) - 128;
  const int clamped = at < 0 ? 0 : at;
  const int upper = clamped >> 8;
  const int lower = upper + 1 < image->height ? upper + 1 : upper;
  const uint32_t part = (uint32_t)clamped & 0xff;
  const uint32_t *a = image->pixels + upper * image->width;
  const uint32_t *b = image->pixels + lower * image->width;
  const uint32_t *nearer = part < 128 ? a : b;
  for (int i = 0; i < count; i++) {
    const uint32_t above = a[columns->at[i]];
    const uint32_t below = b[columns->at[i]];
    const int both_solid = (above & below) >= COVER_SOLID;
    columns->pixels[i] = both_solid ? cover_mix(above, below, part) : nearer[columns->at[i]];
  }
  return columns->pixels;
}

static struct cover_row_look look_at(int y, int opacity, const struct cover_tint *tint) {
  if (!tint || y < tint->from_y) return (struct cover_row_look){opacity, 0, 0};
  const int reach = tint->to_y - tint->from_y;
  const int share = reach > 0 ? tint->share * (y - tint->from_y) / reach : tint->share;
  return (struct cover_row_look){opacity, tint->colour, share};
}

static uint32_t *row_of(const struct cover_canvas *canvas, int y) {
  return canvas->pixels + (y - canvas->top) * canvas->row_pixels - canvas->left;
}

#ifndef FREETVBOX_UI_GAME_COVER_PAINT_H
#define FREETVBOX_UI_GAME_COVER_PAINT_H

#include <stdint.h>

struct cover_area {
  int left;
  int top;
  int right;
  int bottom;
};

struct cover_canvas {
  uint32_t *pixels;
  int row_pixels;
  int left;
  int top;
  struct cover_area clip;
};

struct cover_image {
  const uint32_t *pixels;
  int width;
  int height;
};

struct cover_tint {
  uint32_t colour;
  int share;
  int from_y;
  int to_y;
};

struct cover_area cover_area_shared(struct cover_area a, struct cover_area b);
int cover_area_empty(struct cover_area area);
void cover_paint_plate(const struct cover_canvas *canvas, const struct cover_image *plate);
void cover_paint_picture(const struct cover_canvas *canvas, const struct cover_image *image,
  struct cover_area place, int opacity, const struct cover_tint *tint);
void cover_paint_shine(const struct cover_canvas *canvas, const struct cover_image *logo,
  const struct cover_image *band, int logo_left, int logo_top, int band_left);

#endif

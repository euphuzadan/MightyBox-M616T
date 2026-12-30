#include "ui.h"
#include "ui_game_cover_rows.h"
#include "ui_layer_rows.h"

#define OPAQUE 0xff000000U

void ui_layer_copy_rows(const struct ui_layer *layer, const lv_area_t *area, const uint8_t *pixels,
  size_t row_bytes, const lv_area_t *skipped) {
  const uint32_t opaque = ui_shows_video() ? 0 : OPAQUE;
  const int width = lv_area_get_width(area);
  for (int y = area->y1; y <= area->y2; y++) {
    uint32_t *target = (uint32_t *)(void *)(layer->memory + (size_t)y * layer->pitch) + area->x1;
    const uint32_t *source = (const uint32_t *)(const void *)(pixels +
      (size_t)(y - area->y1) * row_bytes);
    const int skips = skipped && y >= skipped->y1 && y <= skipped->y2;
    if (!skips) {
      cover_row_copy(target, source, width, opaque);
      continue;
    }
    for (int x = 0; x < width; x++) {
      if (area->x1 + x >= skipped->x1 && area->x1 + x <= skipped->x2) continue;
      target[x] = source[x] | opaque;
    }
  }
}

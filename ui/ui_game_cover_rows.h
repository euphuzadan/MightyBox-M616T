#ifndef FREETVBOX_UI_GAME_COVER_ROWS_H
#define FREETVBOX_UI_GAME_COVER_ROWS_H

#include <stdint.h>

#define COVER_SOLID 0xff000000U
#define COVER_FULL 255

struct cover_row_look {
  int opacity;
  uint32_t tint;
  int tint_share;
};

void cover_row_paint(uint32_t *out, const uint32_t *in, int count,
  const struct cover_row_look *look);
void cover_row_paint_plainly(uint32_t *out, const uint32_t *in, int count,
  const struct cover_row_look *look);
void cover_row_copy(uint32_t *out, const uint32_t *in, int count, uint32_t bits);
uint32_t cover_mix(uint32_t below, uint32_t above, uint32_t share);
uint32_t cover_share_of(uint32_t share, uint32_t whole);

#endif

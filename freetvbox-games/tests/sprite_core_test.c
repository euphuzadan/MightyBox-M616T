#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sprite_core.h"
#include "sprite_sheet.h"

#define FRAME_SIDE 8
#define SWING_SIDE 64
#define BACKGROUND 0xff102030U
#define RED 0xffff0000U

static int failures;
static uint32_t pixels[FRAME_SIDE * FRAME_SIDE];
static const struct sprite_frame frame = {pixels, FRAME_SIDE, FRAME_SIDE, FRAME_SIDE};

static void test_fill_clips(void);
static void test_copy_clips(void);
static void test_fill_blend(void);
static void test_runs_skip_clear(void);
static void test_blend_mixes(void);
static void test_blend_opacity(void);
static void test_tile_wraps(void);
static void test_tile_blend(void);
static void test_strip_offset(void);
static void test_scale_keeps_flat(void);
static void test_layout_parse(void);
static void test_sheet_cut(void);
static void test_rounded_blend(void);
static void test_copy_area(void);
static void test_image_mix(void);
static void test_mix_colour(void);
static void test_image_tint(void);
static void test_draw_scaled(void);
static void test_image_shade(void);
static void test_draw_nearest(void);
static void test_row_span(void);
static void test_row_fit(void);
static void test_ring_blend(void);
static void test_line_blend(void);
static void test_draw_mirrored(void);
static void test_disc(void);
static void test_ring(void);
static void test_segment_caps(void);
static void test_arc_band(void);
static void test_box(void);
static void test_polygon(void);
static void test_draw_turned(void);
static void test_draw_turned_within(void);
static void test_draw_swung(void);
static int near_red(uint32_t pixel);
static void test_draw_fitted(void);
static void test_rounded_ring(void);
static void test_rotate_and_crop(void);
static void test_quarter_turn(void);
static void clear_frame(void);
static uint32_t at(int x, int y);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_quarter_turn();
  test_fill_clips();
  test_copy_clips();
  test_fill_blend();
  test_runs_skip_clear();
  test_blend_mixes();
  test_blend_opacity();
  test_tile_wraps();
  test_tile_blend();
  test_strip_offset();
  test_scale_keeps_flat();
  test_layout_parse();
  test_sheet_cut();
  test_rounded_blend();
  test_copy_area();
  test_image_mix();
  test_mix_colour();
  test_image_tint();
  test_draw_scaled();
  test_image_shade();
  test_draw_nearest();
  test_row_span();
  test_row_fit();
  test_ring_blend();
  test_line_blend();
  test_draw_mirrored();
  test_disc();
  test_ring();
  test_segment_caps();
  test_arc_band();
  test_box();
  test_polygon();
  test_draw_turned();
  test_draw_turned_within();
  test_draw_swung();
  test_draw_fitted();
  test_rounded_ring();
  test_rotate_and_crop();
  if (failures) {
    fprintf(stderr, "sprite_core_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("sprite_core_test: ok\n");
  return 0;
}

static void test_fill_clips(void) {
  const char *test = "fill";
  clear_frame();
  sprite_fill(&frame, (struct sprite_rect){-2, 6, 4, 5}, 0x00ff00);
  expect(at(0, 6) == 0xff00ff00U, test, "the fill reaches the left edge and is opaque");
  expect(at(1, 7) == 0xff00ff00U, test, "the fill is clipped at the bottom edge");
  expect(at(2, 6) == BACKGROUND, test, "the fill stops at its right side");
  expect(at(0, 5) == BACKGROUND, test, "the fill starts at its top");
}

static void test_fill_blend(void) {
  const char *test = "fill blend";
  clear_frame();
  sprite_fill_blend(&frame, (struct sprite_rect){0, 0, 2, 1}, 0xffffff, 128);
  sprite_fill_blend(&frame, (struct sprite_rect){2, 0, 1, 1}, 0xffffff, 0);
  expect((at(0, 0) >> 8 & 0xff) == 0x90 && (at(0, 0) >> 24) == 0xff, test,
    "half opacity mixes half of the colour and stays opaque");
  expect(at(2, 0) == BACKGROUND, test, "opacity 0 leaves the frame");
}

static void test_copy_clips(void) {
  const char *test = "copy";
  struct sprite_image image;
  sprite_image_make(&image, 3, 3);
  for (int i = 0; i < 9; i++) image.pixels[i] = 0xff000000U | (uint32_t)i;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_copy(&frame, &image, 6, -1);
  expect(image.opaque, test, "an image with no alpha is opaque");
  expect(at(6, 0) == 0xff000003U, test, "the row above the frame is skipped");
  expect(at(7, 1) == 0xff000007U, test, "the copy is clipped at the right edge");
  expect(at(5, 0) == BACKGROUND, test, "nothing is written left of the image");
  sprite_image_free(&image);
}

static void test_runs_skip_clear(void) {
  const char *test = "runs";
  struct sprite_image image;
  sprite_image_make(&image, 4, 1);
  image.pixels[0] = 0;
  image.pixels[1] = RED;
  image.pixels[2] = 0x80ff0000U;
  image.pixels[3] = 0;
  sprite_image_prepare(&image);
  expect(!image.opaque, test, "an image with clear pixels is not opaque");
  expect(image.row_runs[1] == 2, test, "the row has a solid run and a blend run");
  expect(image.runs[0].start == 1 && image.runs[0].kind == SPRITE_RUN_SOLID, test,
    "the solid run starts after the clear pixel");
  expect(image.runs[1].start == 2 && image.runs[1].kind == SPRITE_RUN_BLEND, test,
    "the half-clear pixel is a blend run");
  expect(image.pixels[2] == 0x80800000U, test, "the colour is premultiplied by its alpha");
  sprite_image_free(&image);
}

static void test_blend_mixes(void) {
  const char *test = "blend";
  struct sprite_image image;
  sprite_image_make(&image, 3, 1);
  image.pixels[0] = 0;
  image.pixels[1] = RED;
  image.pixels[2] = 0x80ffffffU;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_blend(&frame, &image, 0, 0, SPRITE_FULL_OPACITY);
  expect(at(0, 0) == BACKGROUND, test, "a clear pixel leaves the frame");
  expect(at(1, 0) == RED, test, "a solid pixel is copied");
  const uint32_t half = at(2, 0);
  expect((half >> 24) == 0xff, test, "a blended pixel is opaque in the frame");
  expect((half >> 16 & 0xff) == 0x88 && (half & 0xff) == 0x98, test,
    "a half-clear white pixel lies halfway between white and the frame");
  sprite_image_free(&image);
}

static void test_blend_opacity(void) {
  const char *test = "opacity";
  struct sprite_image image;
  sprite_image_make(&image, 1, 1);
  image.pixels[0] = 0xffffffffU;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_draw(&frame, &image, 0, 0, 0);
  expect(at(0, 0) == BACKGROUND, test, "opacity 0 draws nothing");
  sprite_draw(&frame, &image, 1, 0, 128);
  const uint32_t dimmed = at(1, 0);
  expect((dimmed >> 8 & 0xff) == 0x90, test, "opacity 128 mixes half of the sprite");
  sprite_draw(&frame, &image, 2, 0, SPRITE_FULL_OPACITY);
  expect(at(2, 0) == 0xffffffffU, test, "full opacity copies an opaque sprite");
  sprite_image_free(&image);
}

static void test_tile_wraps(void) {
  const char *test = "tile";
  struct sprite_image image;
  sprite_image_make(&image, 3, 2);
  for (int i = 0; i < 6; i++) image.pixels[i] = 0xff000000U | (uint32_t)i;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_tile(&frame, &image, (struct sprite_rect){1, 1, 7, 3}, 0, 0);
  expect(at(1, 1) == 0xff000004U, test, "the tile phase comes from the origin");
  expect(at(3, 1) == 0xff000003U, test, "the tile wraps across");
  expect(at(1, 2) == 0xff000001U, test, "the tile wraps down");
  expect(at(0, 1) == BACKGROUND && at(1, 4) == BACKGROUND, test, "the tile stays in its rect");
  sprite_image_free(&image);
}

static void test_tile_blend(void) {
  const char *test = "tile blend";
  struct sprite_image image;
  sprite_image_make(&image, 2, 1);
  image.pixels[0] = 0xffffffffU;
  image.pixels[1] = 0;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_tile_blend(&frame, &image, (struct sprite_rect){0, 0, 4, 2}, 0, 0, 128);
  expect((at(0, 0) >> 8 & 0xff) == 0x90 && (at(2, 1) >> 8 & 0xff) == 0x90, test,
    "opacity 128 mixes half of each tile");
  expect(at(1, 0) == BACKGROUND && at(0, 2) == BACKGROUND, test,
    "clear pixels and pixels outside the rect stay");
  sprite_tile_blend(&frame, &image, (struct sprite_rect){4, 0, 2, 1}, 4, 0, 0);
  expect(at(4, 0) == BACKGROUND, test, "opacity 0 draws nothing");
  sprite_tile_blend(&frame, &image, (struct sprite_rect){4, 0, 2, 1}, 4, 0, SPRITE_FULL_OPACITY);
  expect(at(4, 0) == 0xffffffffU, test, "full opacity tiles like sprite_tile");
  sprite_image_free(&image);
}

static void test_strip_offset(void) {
  const char *test = "strip";
  struct sprite_image image;
  sprite_image_make(&image, 5, 1);
  for (int i = 0; i < 5; i++) image.pixels[i] = 0xff000000U | (uint32_t)i;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_strip(&frame, &image, 3, 2);
  expect(at(0, 3) == 0xff000002U, test, "the strip starts at its offset");
  expect(at(3, 3) == 0xff000000U, test, "the strip wraps to its start");
  expect(at(7, 3) == 0xff000004U, test, "the strip fills the frame width");
  expect(at(0, 2) == BACKGROUND && at(0, 4) == BACKGROUND, test, "the strip is one row tall");
  sprite_image_free(&image);
}

static void test_scale_keeps_flat(void) {
  const char *test = "scale";
  uint32_t source[16];
  uint32_t out[4];
  for (int i = 0; i < 16; i++) source[i] = 0x80406080U;
  sprite_scale(source, 4, 4, 4, out, 2, 2);
  expect(out[0] == 0x80406080U && out[3] == 0x80406080U, test,
    "a flat picture keeps its colour and alpha");
}

static void test_layout_parse(void) {
  const char *test = "layout";
  static struct sprite_layout layout;
  expect(!sprite_layout_parse("alpha 4\nhero 0 0 2 2\ncoin-1 2 0 2 2\n", &layout), test,
    "a layout parses");
  expect(layout.alpha_top == 4 && layout.count == 2, test, "the alpha row and cells are read");
  expect(!strcmp(layout.cells[1].name, "coin-1") && layout.cells[1].x == 2, test,
    "each cell keeps its name and place");
  expect(sprite_layout_parse("hero 0 0 2 2\n", &layout), test, "a layout with no alpha fails");
}

static void test_sheet_cut(void) {
  const char *test = "sheet";
  static struct sprite_layout layout;
  static struct sprite_sheet sheet;
  uint32_t atlas[4 * 4];
  for (int i = 0; i < 8; i++) atlas[i] = 0xff0000ffU;
  for (int i = 8; i < 16; i++) atlas[i] = i % 4 < 2 ? 0xffffffffU : 0xff000000U;
  sprite_layout_parse("alpha 2\nsolid 0 0 2 2\nclear 2 0 2 2\n", &layout);
  expect(!sprite_sheet_cut(&sheet, atlas, 4, 4, &layout, 1.0f), test, "the sheet cuts");
  const struct sprite_image *solid = sprite_sheet_find(&sheet, "solid");
  const struct sprite_image *clear = sprite_sheet_find(&sheet, "clear");
  expect(solid && solid->opaque && solid->pixels[0] == 0xff0000ffU, test,
    "white alpha gives an opaque cell");
  expect(clear && clear->pixels[0] == 0 && clear->row_runs[2] == 0, test,
    "black alpha gives a clear cell with no runs");
  expect(!sprite_sheet_find(&sheet, "missing"), test, "a missing name finds nothing");
  sprite_sheet_free(&sheet);
}

static void test_rounded_blend(void) {
  const char *test = "rounded blend";
  clear_frame();
  sprite_fill_rounded_blend(&frame, (struct sprite_rect){0, 0, 8, 8}, 3, 0xffffff, 128);
  expect(at(0, 0) == BACKGROUND, test, "the rounded corner keeps the background");
  expect(at(4, 4) != BACKGROUND && at(4, 4) != 0xffffffffU, test,
    "the middle mixes the colour with the background");
  expect(at(0, 4) == at(4, 4), test, "the straight edge is filled like the middle");
  uint32_t solid[FRAME_SIDE * FRAME_SIDE];
  sprite_fill_rounded_blend(&frame, (struct sprite_rect){0, 0, 8, 8}, 3, 0x00ff00, 255);
  memcpy(solid, pixels, sizeof solid);
  clear_frame();
  sprite_fill_rounded(&frame, (struct sprite_rect){0, 0, 8, 8}, 3, 0x00ff00);
  expect(!memcmp(solid, pixels, sizeof solid), test, "full opacity matches the solid fill");
}

static void test_copy_area(void) {
  const char *test = "copy area";
  uint32_t source[4 * 4];
  for (int i = 0; i < 16; i++) source[i] = 0xff000000U | (uint32_t)i;
  const struct sprite_image image = {source, 4, 4, 1, NULL, NULL};
  clear_frame();
  sprite_copy_area(&frame, &image, (struct sprite_rect){1, 1, 2, 2}, 3, 2);
  expect(at(3, 2) == (0xff000000U | 5) && at(4, 3) == (0xff000000U | 10), test,
    "the area lands with its own corner at the spot");
  expect(at(5, 2) == BACKGROUND && at(3, 4) == BACKGROUND, test, "nothing past the area is copied");
  clear_frame();
  sprite_copy_area(&frame, &image, (struct sprite_rect){2, 0, 3, 2}, -1, 7);
  expect(at(0, 7) == (0xff000000U | 3) && at(1, 7) == BACKGROUND, test,
    "the area is clipped by the frame and by the image");
}

static void test_image_mix(void) {
  const char *test = "image mix";
  uint32_t dark[4] = {0xff000000U, 0xff000000U, 0xff000000U, 0xff204060U};
  uint32_t light[4] = {0xffffffffU, 0xffffffffU, 0xffffffffU, 0xff204060U};
  uint32_t mixed[4];
  const struct sprite_image from = {dark, 2, 2, 1, NULL, NULL};
  const struct sprite_image toward = {light, 2, 2, 1, NULL, NULL};
  struct sprite_image out = {mixed, 2, 2, 0, NULL, NULL};
  expect(!sprite_image_mix(&out, &from, &toward, 0, 0, 2) && mixed[0] == 0xff000000U, test,
    "share 0 keeps the first image");
  sprite_image_mix(&out, &from, &toward, 255, 0, 2);
  expect(mixed[0] == 0xffffffffU && mixed[3] == 0xff204060U, test,
    "share 255 gives the second image");
  sprite_image_mix(&out, &from, &toward, 128, 0, 2);
  expect(mixed[1] == 0xff808080U && out.opaque, test, "share 128 gives the middle, opaque");
  sprite_image_mix(&out, &from, &toward, 0, 1, 5);
  expect(mixed[1] == 0xff808080U && mixed[2] == 0xff000000U, test,
    "a row range mixes only those rows and stops at the bottom");
  const struct sprite_image narrow = {light, 1, 2, 1, NULL, NULL};
  expect(sprite_image_mix(&out, &from, &narrow, 128, 0, 2), test,
    "images of different sizes fail");
}

static void test_mix_colour(void) {
  const char *test = "mix colour";
  expect(sprite_mix_colour(0x102030, 0xffffff, 0) == 0x102030, test, "share 0 keeps the colour");
  expect(sprite_mix_colour(0x102030, 0xffffff, 255) == 0xffffff, test,
    "share 255 gives the other colour");
  expect(sprite_mix_colour(0x102030, 0x000000, 128) == 0x070f17, test,
    "a half share rounds down as LVGL does");
}

static void test_quarter_turn(void) {
  const char *test = "quarter turn";
  struct sprite_image strip;
  struct sprite_image turned;
  expect(!sprite_image_make(&strip, 3, 2), test, "a strip is made");
  for (int i = 0; i < 6; i++) strip.pixels[i] = 0xff000000U | (uint32_t)i;
  expect(!sprite_image_quarter_turn(&turned, &strip), test, "the strip turns");
  expect(turned.width == 2 && turned.height == 3, test, "a turn swaps width and height");
  expect(turned.pixels[0] == (0xff000000U | 3) && turned.pixels[1] == 0xff000000U, test,
    "the left column of the strip becomes the top row, read bottom to top");
  expect(turned.pixels[5] == (0xff000000U | 2) && turned.opaque, test,
    "the top right corner moves to the bottom right");
  sprite_image_free(&strip);
  sprite_image_free(&turned);
}

static void test_image_tint(void) {
  const char *test = "image tint";
  uint32_t source[2] = {0xff102030U, 0xffffffffU};
  const struct sprite_image from = {source, 2, 1, 1, NULL, NULL};
  struct sprite_image out;
  expect(!sprite_image_tint(&out, &from, 0x000000, 128), test, "a tinted copy is made");
  expect(out.width == 2 && out.height == 1 && out.opaque && out.pixels != source, test,
    "the copy has the same size and its own pixels");
  expect(out.pixels[0] == (0xff000000U | 0x070f17U), test,
    "each pixel mixes toward the tint as the colour mix does");
  expect(source[1] == 0xffffffffU, test, "the source keeps its pixels");
  sprite_image_free(&out);
}

static void test_draw_scaled(void) {
  const char *test = "draw scaled";
  struct sprite_image image;
  sprite_image_make(&image, 4, 4);
  for (int i = 0; i < 16; i++) image.pixels[i] = i % 2 ? 0xff0000ffU : 0x80800000U;
  uint32_t blended[FRAME_SIDE * FRAME_SIDE];
  clear_frame();
  sprite_image_prepare(&image);
  sprite_blend(&frame, &image, 2, 1, SPRITE_FULL_OPACITY);
  memcpy(blended, pixels, sizeof blended);
  clear_frame();
  sprite_draw_scaled(&frame, &image, (struct sprite_area){2, 1, 4, 4}, SPRITE_FULL_OPACITY);
  expect(!memcmp(blended, pixels, sizeof blended), test,
    "at its own size and a whole pixel it matches the plain blend");
  uint32_t solid[2 * 2] = {0xff00ff00U, 0xff00ff00U, 0xff00ff00U, 0xff00ff00U};
  const struct sprite_image green = {solid, 2, 2, 1, NULL, NULL};
  clear_frame();
  sprite_draw_scaled(&frame, &green, (struct sprite_area){1, 1, 4, 4}, SPRITE_FULL_OPACITY);
  expect(at(2, 2) == 0xff00ff00U && at(3, 3) == 0xff00ff00U, test,
    "a doubled image keeps its colour inside");
  expect(at(0, 0) == BACKGROUND && at(5, 5) == BACKGROUND, test, "nothing lands outside the area");
  clear_frame();
  sprite_draw_scaled(&frame, &green, (struct sprite_area){1.5f, 1, 2, 2}, SPRITE_FULL_OPACITY);
  expect(at(1, 1) != BACKGROUND && at(1, 1) != 0xff00ff00U && at(2, 1) == 0xff00ff00U, test,
    "a half-pixel offset gives a half-covered edge pixel");
  clear_frame();
  sprite_draw_scaled(&frame, &green, (struct sprite_area){0, 0, 2, 2}, 0);
  expect(at(0, 0) == BACKGROUND, test, "opacity 0 draws nothing");
  sprite_image_free(&image);
}

static void test_image_shade(void) {
  const char *test = "image shade";
  uint32_t source[3] = {0xff804020U, 0x80400000U, 0};
  const struct sprite_image from = {source, 3, 1, 0, NULL, NULL};
  struct sprite_image out;
  expect(!sprite_image_shade(&out, &from, 0x000000, 128), test, "a shaded copy is made");
  expect(out.pixels[0] >> 24 == 0xff && out.pixels[1] >> 24 == 0x80, test, "alpha is kept");
  expect((out.pixels[0] & 0xff0000U) == 0x400000U, test, "black lowers the colour by the share");
  sprite_image_free(&out);
  sprite_image_shade(&out, &from, 0x0000ff, 255);
  expect(out.pixels[0] == 0xff0000ffU && out.pixels[1] == 0x80000080U, test,
    "a full share gives the colour, kept within the alpha");
  expect(out.pixels[2] == 0, test, "clear pixels stay clear");
  sprite_image_free(&out);
  struct sprite_image prepared = {0};
  sprite_image_make(&prepared, 3, 1);
  memcpy(prepared.pixels, source, sizeof source);
  sprite_image_prepare(&prepared);
  expect(!sprite_image_shade(&out, &prepared, 0x000000, 128) && out.runs &&
    out.row_runs[1] == prepared.row_runs[1] && out.runs[0].length == prepared.runs[0].length,
    test, "a prepared image gives a shaded copy with the same runs");
  sprite_image_free(&out);
  sprite_image_free(&prepared);
}

static void test_draw_nearest(void) {
  const char *test = "draw nearest";
  uint32_t source[2 * 2] = {0xffff0000U, 0xff00ff00U, 0xff0000ffU, 0};
  const struct sprite_image image = {source, 2, 2, 0, NULL, NULL};
  clear_frame();
  sprite_draw_nearest(&frame, &image, (struct sprite_area){1, 1, 4, 4}, SPRITE_FULL_OPACITY);
  expect(at(1, 1) == 0xffff0000U && at(2, 2) == 0xffff0000U && at(3, 1) == 0xff00ff00U, test,
    "each source pixel covers its share of the area");
  expect(at(1, 3) == 0xff0000ffU && at(4, 4) == BACKGROUND, test, "clear pixels leave the frame");
  expect(at(0, 0) == BACKGROUND && at(5, 1) == BACKGROUND, test, "nothing lands outside the area");
}

static void test_row_span(void) {
  const char *test = "row span";
  const uint32_t source[4] = {0xffff0000U, 0xff00ff00U, 0xff0000ffU, 0xffffffffU};
  clear_frame();
  sprite_row_span(&frame, 2, source, 4, (struct sprite_span){2, 6}, (struct sprite_span){0, 4});
  expect(at(2, 2) == 0xffff0000U && at(5, 2) == 0xffffffffU, test,
    "a whole-pixel span copies the source one to one");
  expect(at(1, 2) == BACKGROUND && at(6, 2) == BACKGROUND && at(3, 1) == BACKGROUND, test,
    "nothing lands outside the span or the row");
  clear_frame();
  sprite_row_span(&frame, 0, source, 4, (struct sprite_span){0.5f, 4.5f},
    (struct sprite_span){0, 4});
  expect(at(0, 0) != BACKGROUND && at(0, 0) != 0xffff0000U, test,
    "a half-covered first pixel blends with the frame");
  expect(at(4, 0) != BACKGROUND && at(4, 0) != 0xffffffffU, test,
    "a half-covered last pixel blends too");
  clear_frame();
  sprite_row_span(&frame, 1, source, 4, (struct sprite_span){0, 8}, (struct sprite_span){-2, 6});
  expect(at(0, 1) == 0xffff0000U && at(7, 1) == 0xffffffffU, test,
    "samples past the source repeat its end pixels");
}

static void test_row_fit(void) {
  const char *test = "row fit";
  const uint32_t source[4] = {0xffff0000U, 0xff00ff00U, 0xff0000ffU, 0xffffffffU};
  clear_frame();
  sprite_row_fit(&frame, 3, source, 4, (struct sprite_span){1, 7});
  expect(at(1, 3) == 0xffff0000U && at(6, 3) == 0xffffffffU, test,
    "the source ends sit on the span ends");
  expect(at(3, 3) != BACKGROUND && at(4, 3) != BACKGROUND, test, "a wider span fills its middle");
  expect(at(0, 3) == BACKGROUND && at(7, 3) == BACKGROUND, test, "nothing lands outside the span");
  clear_frame();
  sprite_row_fit(&frame, 3, source, 4, (struct sprite_span){1.5f, 4.5f});
  expect(at(1, 3) != BACKGROUND && at(1, 3) != 0xffff0000U, test,
    "a half-covered end pixel blends with the frame");
  expect(at(2, 3) == 0xffff0000U && at(3, 3) == 0xffffffffU, test,
    "a narrower span keeps both ends of the source");
}

static void test_ring_blend(void) {
  const char *test = "ring blend";
  clear_frame();
  sprite_ring_blend(&frame, (struct sprite_rect){0, 0, 8, 8}, 2, 0xffffff, 255);
  expect(at(0, 0) == BACKGROUND && at(7, 7) == BACKGROUND, test, "the round corners stay clear");
  expect(at(0, 4) == 0xffffffffU && at(1, 4) == 0xffffffffU && at(4, 7) == 0xffffffffU, test,
    "the band is as thick as asked on each side");
  expect(at(3, 3) == BACKGROUND && at(4, 4) == BACKGROUND && at(2, 4) == BACKGROUND, test,
    "the hole keeps the background");
  clear_frame();
  sprite_ring_blend(&frame, (struct sprite_rect){0, 0, 8, 8}, 2, 0xffffff, 128);
  expect(at(0, 4) != BACKGROUND && at(0, 4) != 0xffffffffU && at(4, 4) == BACKGROUND, test,
    "part opacity mixes the band and leaves the hole");
  uint32_t filled[FRAME_SIDE * FRAME_SIDE];
  clear_frame();
  sprite_ring_blend(&frame, (struct sprite_rect){0, 0, 6, 6}, 3, 0x00ff00, 255);
  memcpy(filled, pixels, sizeof filled);
  clear_frame();
  sprite_fill_rounded(&frame, (struct sprite_rect){0, 0, 6, 6}, 3, 0x00ff00);
  expect(!memcmp(filled, pixels, sizeof filled), test, "a band of half the size fills the circle");
  clear_frame();
  sprite_ring_blend(&frame, (struct sprite_rect){-4, 5, 8, 8}, 1, 0xffffff, 255);
  expect(at(1, 5) == 0xffffffffU && at(0, 7) == BACKGROUND, test,
    "a ring past the frame edge is clipped");
}

static void test_line_blend(void) {
  const char *test = "line blend";
  clear_frame();
  sprite_line_blend(&frame, 0, 0, 7, 7, 0xffffff, 128);
  const uint32_t once = at(3, 3);
  expect(once != BACKGROUND && once != 0xffffffffU && at(0, 0) == once && at(7, 7) == once, test,
    "each pixel of a diagonal is mixed once, ends included");
  expect(at(1, 0) == BACKGROUND && at(0, 1) == BACKGROUND, test, "the line is one pixel wide");
  clear_frame();
  sprite_line_blend(&frame, 6, 1, 0, 4, 0xffffff, 255);
  int lit = 0;
  for (int x = 0; x < FRAME_SIDE; x++) {
    for (int y = 0; y < FRAME_SIDE; y++) lit += at(x, y) == 0xffffffffU;
  }
  expect(lit == 7 && at(6, 1) == 0xffffffffU && at(0, 4) == 0xffffffffU, test,
    "a shallow line lights one pixel a column from end to end");
  clear_frame();
  sprite_line_blend(&frame, -3, 2, 10, 2, 0xffffff, 255);
  expect(at(0, 2) == 0xffffffffU && at(7, 2) == 0xffffffffU, test, "a line past the edges clips");
}

static void test_draw_mirrored(void) {
  const char *test = "draw mirrored";
  uint32_t source[2 * 2] = {RED, 0xff00ff00U, 0, 0x80000080U};
  const struct sprite_image image = {source, 2, 2, 0, NULL, NULL};
  clear_frame();
  sprite_draw_mirrored(&frame, &image, (struct sprite_rect){0, 0, 4, 4}, 0, 255);
  expect(at(0, 0) == RED && at(3, 0) == 0xff00ff00U, test, "a doubled image keeps its corners");
  expect(at(0, 3) == BACKGROUND, test, "a clear source pixel keeps the background");
  expect(at(3, 3) != BACKGROUND && at(3, 3) != 0xff000080U, test,
    "a half-clear source pixel mixes with the background");
  clear_frame();
  sprite_draw_mirrored(&frame, &image, (struct sprite_rect){0, 0, 2, 2}, SPRITE_MIRROR_ACROSS, 255);
  expect(at(0, 0) == 0xff00ff00U && at(1, 0) == RED, test, "mirror across swaps left and right");
  clear_frame();
  sprite_draw_mirrored(&frame, &image, (struct sprite_rect){0, 0, 2, 2}, SPRITE_MIRROR_DOWN, 255);
  expect(at(0, 1) == RED && at(0, 0) == BACKGROUND, test, "mirror down swaps top and bottom");
  clear_frame();
  sprite_draw_mirrored(&frame, &image, (struct sprite_rect){0, 0, 2, 2}, 0, 128);
  expect(at(0, 0) != RED && at(0, 0) != BACKGROUND, test, "part opacity mixes the image");
  clear_frame();
  sprite_draw_mirrored(&frame, &image, (struct sprite_rect){7, 7, 4, 4}, 0, 255);
  expect(at(7, 7) == RED, test, "an image past the frame edge is clipped");
}

static void test_disc(void) {
  const char *test = "disc";
  clear_frame();
  sprite_disc(&frame, 4, 4, 3, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(4, 4) == RED, test, "the centre is solid");
  expect(at(0, 0) == BACKGROUND, test, "a corner outside the radius is left");
  const uint32_t edge = at(1, 2);
  expect(edge != RED && edge != BACKGROUND, test, "a pixel on the rim is partly covered");
  clear_frame();
  sprite_disc(&frame, 4, 4, 3, 0xff0000, 0);
  expect(at(4, 4) == BACKGROUND, test, "opacity 0 leaves the frame");
}

static void test_ring(void) {
  const char *test = "ring";
  clear_frame();
  sprite_ring(&frame, 4, 4, 4, 2, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(4, 4) == BACKGROUND, test, "the hole in the middle is left");
  expect(at(4, 1) == RED, test, "the band inside the outer radius is solid");
  expect(at(4, 3) == BACKGROUND, test, "inside the band width is left");
}

static void test_segment_caps(void) {
  const char *test = "segment";
  const float ends[4] = {2, 4, 6, 4};
  clear_frame();
  sprite_segment(&frame, ends, 2, 0, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(3, 3) == RED && at(5, 4) == RED, test, "the body is solid");
  expect(at(1, 4) == BACKGROUND && at(6, 4) == BACKGROUND, test, "a flat end stops at the ends");
  clear_frame();
  sprite_segment(&frame, ends, 2, 1, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(1, 3) != BACKGROUND && at(6, 3) != BACKGROUND, test,
    "a round end reaches past the ends");
  const float point[4] = {4, 4, 4, 4};
  clear_frame();
  sprite_segment(&frame, point, 4, 1, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(3, 3) == RED, test, "a zero-length round segment draws a dot");
}

static void test_arc_band(void) {
  const char *test = "arc";
  const struct sprite_arc arc = {4, 4, 4, 2, 0, 90, 0};
  clear_frame();
  sprite_arc_band(&frame, &arc, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(5, 6) == RED, test, "the quarter below and right of the centre is drawn");
  expect(at(2, 1) == BACKGROUND, test, "the opposite quarter is left");
  expect(at(4, 4) == BACKGROUND, test, "the centre is left");
  const struct sprite_arc capped = {4, 4, 4, 2, 0, 90, 1};
  clear_frame();
  sprite_arc_band(&frame, &capped, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(7, 3) != BACKGROUND, test, "a round end reaches back past the start angle");
}

static void test_box(void) {
  const char *test = "box";
  const float box[4] = {1, 1, 6, 6};
  clear_frame();
  sprite_box(&frame, box, 0, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(1, 1) == RED && at(6, 6) == RED, test, "a square box fills its corners");
  expect(at(0, 0) == BACKGROUND && at(7, 7) == BACKGROUND, test, "nothing outside the box");
  clear_frame();
  sprite_box(&frame, box, 2, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(1, 1) != RED, test, "a rounded box cuts its corners");
  expect(at(4, 1) == RED, test, "a rounded box keeps its straight sides");
}

static void test_polygon(void) {
  const char *test = "polygon";
  const float triangle[3][2] = {{0, 0}, {8, 0}, {0, 8}};
  clear_frame();
  sprite_polygon(&frame, triangle, 3, 0xff0000, SPRITE_FULL_OPACITY);
  expect(at(1, 1) == RED, test, "a pixel inside is solid");
  expect(at(6, 6) == BACKGROUND, test, "a pixel past the slanted side is left");
  const uint32_t edge = at(3, 4);
  expect(edge != RED && edge != BACKGROUND, test, "a pixel on the slanted side is partly covered");
}

static void test_draw_turned(void) {
  const char *test = "draw turned";
  struct sprite_image image;
  sprite_image_make(&image, 4, 2);
  for (int i = 0; i < 8; i++) image.pixels[i] = RED;
  sprite_image_prepare(&image);
  clear_frame();
  sprite_draw_turned(&frame, &image, (struct sprite_turn){4, 4, 1, 0}, SPRITE_FULL_OPACITY);
  expect(at(2, 3) == RED && at(5, 4) == RED, test, "no turn keeps the image in place");
  expect(at(4, 1) == BACKGROUND, test, "no turn leaves the rows above");
  clear_frame();
  sprite_draw_turned(&frame, &image, (struct sprite_turn){4, 4, 1, 90}, SPRITE_FULL_OPACITY);
  expect(near_red(at(3, 2)) && near_red(at(4, 5)), test, "a quarter turn stands the image up");
  expect(at(2, 3) == BACKGROUND, test, "a quarter turn leaves the old ends");
  clear_frame();
  sprite_draw_turned(&frame, &image, (struct sprite_turn){4, 4, 2, 0}, SPRITE_FULL_OPACITY);
  expect(at(1, 3) == RED && at(6, 4) == RED, test, "a scale of 2 doubles the size");
  expect(at(0, 0) == BACKGROUND, test, "a scale of 2 stops past the doubled edge");
  sprite_image_free(&image);
}

static void test_draw_turned_within(void) {
  const char *test = "draw turned within";
  struct sprite_image image;
  sprite_image_make(&image, 4, 2);
  for (int i = 0; i < 8; i++) image.pixels[i] = RED;
  sprite_image_prepare(&image);
  uint8_t inside[FRAME_SIDE * FRAME_SIDE];
  for (int i = 0; i < FRAME_SIDE * FRAME_SIDE; i++) inside[i] = i % FRAME_SIDE < 4 ? 255 : 0;
  clear_frame();
  sprite_draw_turned_within(&frame, &image, (struct sprite_turn){4, 4, 1, 0}, SPRITE_FULL_OPACITY,
    inside);
  expect(at(2, 3) == RED, test, "pixels inside the mask are drawn");
  expect(at(5, 4) == BACKGROUND, test, "pixels outside the mask are left");
  sprite_image_free(&image);
}

static int near_red(uint32_t pixel) {
  return (pixel >> 16 & 0xff) >= 0xf0 && (pixel & 0xff) < 0x10;
}

static void test_draw_fitted(void) {
  const char *test = "draw fitted";
  uint32_t red[4] = {RED, RED, RED, RED};
  struct sprite_image image = {red, 2, 2, 1, NULL, NULL};
  clear_frame();
  sprite_draw_fitted(&frame, &image, (struct sprite_rect){1, 1, 4, 4}, SPRITE_FULL_OPACITY);
  expect(at(1, 1) == RED && at(4, 4) == RED, test, "the image fills the whole larger rectangle");
  expect(at(0, 0) == BACKGROUND && at(5, 5) == BACKGROUND, test, "nothing is drawn outside it");
  clear_frame();
  sprite_draw_fitted(&frame, &image, (struct sprite_rect){6, 6, 4, 4}, SPRITE_FULL_OPACITY);
  expect(at(7, 7) == RED && at(5, 5) == BACKGROUND, test, "a rectangle past the edge is clipped");
  clear_frame();
  sprite_draw_fitted(&frame, &image, (struct sprite_rect){0, 0, 1, 1}, 128);
  expect((at(0, 0) >> 16 & 0xff) == 0x88 && (at(0, 0) >> 24) == 0xff, test,
    "a smaller copy blends at the given opacity and stays opaque");
  uint32_t edge[2] = {sprite_premultiply(0x80ffffffU), 0};
  struct sprite_image soft = {edge, 2, 1, 0, NULL, NULL};
  clear_frame();
  sprite_draw_fitted(&frame, &soft, (struct sprite_rect){0, 0, 4, 1}, SPRITE_FULL_OPACITY);
  expect(at(0, 0) != BACKGROUND && at(3, 0) == BACKGROUND, test,
    "clear pixels leave the frame and soft pixels blend");
  clear_frame();
  sprite_draw_fitted(&frame, &image, (struct sprite_rect){0, 0, 0, 3}, SPRITE_FULL_OPACITY);
  expect(at(0, 0) == BACKGROUND, test, "an empty rectangle draws nothing");
}

static void test_rounded_ring(void) {
  const char *test = "rounded ring";
  clear_frame();
  sprite_fill_rounded_ring(&frame, (struct sprite_rect){0, 0, 8, 8}, 0, 2, 0x00ff00);
  expect(at(0, 0) == 0xff00ff00U && at(1, 4) == 0xff00ff00U && at(7, 6) == 0xff00ff00U, test,
    "the border covers each side");
  expect(at(2, 2) == BACKGROUND && at(5, 5) == BACKGROUND, test, "the middle keeps the frame");
  clear_frame();
  sprite_fill_rounded_ring(&frame, (struct sprite_rect){0, 0, 8, 8}, 3, 1, 0x00ff00);
  expect(at(0, 0) == BACKGROUND && at(7, 7) == BACKGROUND, test, "rounded corners stay clear");
  expect(at(0, 4) == 0xff00ff00U && at(4, 0) == 0xff00ff00U, test, "the sides are drawn");
  expect(at(4, 4) == BACKGROUND, test, "the inside stays clear");
  clear_frame();
  sprite_fill_rounded_ring(&frame, (struct sprite_rect){0, 0, 3, 3}, 0, 2, 0x00ff00);
  expect(at(1, 1) == 0xff00ff00U, test, "a border wider than the hole fills the rectangle");
}

static void test_rotate_and_crop(void) {
  const char *test = "rotate and crop";
  uint32_t source[8] = {RED, RED, RED, RED, 0, 0, 0, 0};
  const struct sprite_image image = {source, 4, 2, 0, NULL, NULL};
  struct sprite_image turned;
  expect(!sprite_image_rotate(&turned, &image, 0.25f) && turned.width == 5 &&
    turned.height == 5 && turned.runs, test, "a turned copy fits its diagonal and has runs");
  expect(turned.pixels[0] == 0 && turned.pixels[2 * 5 + 2] != 0, test,
    "the corners are clear and the middle is drawn");
  struct sprite_image half;
  expect(!sprite_image_rotate(&half, &image, 0.5f) && (half.pixels[3 * 5 + 2] >> 24) &&
    half.pixels[1 * 5 + 2] == 0, test, "half a turn moves the red row below the middle");
  sprite_image_free(&half);
  sprite_image_free(&turned);
  struct sprite_image piece;
  expect(!sprite_image_crop(&piece, &image, (struct sprite_rect){2, 0, 4, 1}) &&
    piece.width == 2 && piece.height == 1 && piece.pixels[1] == RED && piece.opaque, test,
    "a crop keeps the pixels inside the image and is opaque when they are");
  sprite_image_free(&piece);
}

static void test_draw_swung(void) {
  const char *test = "draw swung";
  static uint32_t turned_pixels[SWING_SIDE * SWING_SIDE];
  static uint32_t swung_pixels[SWING_SIDE * SWING_SIDE];
  const struct sprite_frame turned = {turned_pixels, SWING_SIDE, SWING_SIDE, SWING_SIDE};
  const struct sprite_frame swung = {swung_pixels, SWING_SIDE, SWING_SIDE, SWING_SIDE};
  struct sprite_image image;
  expect(!sprite_image_make(&image, 30, 40), test, "the image is made");
  for (int i = 0; i < 30 * 40; i++) {
    const int x = i % 30;
    const int y = i / 30;
    const int inside = x > 2 && x < 27 && y > 2 && y < 37;
    image.pixels[i] = inside ? 0xff000000U | (uint32_t)(x * 8) << 16 | (uint32_t)(y * 6) : 0;
  }
  sprite_image_prepare(&image);
  int furthest = 0;
  for (int degrees = -45; degrees <= 45; degrees += 5) {
    for (int i = 0; i < SWING_SIDE * SWING_SIDE; i++) {
      turned_pixels[i] = swung_pixels[i] = BACKGROUND;
    }
    const struct sprite_turn turn = {31.3f, 5.0f + (float)(degrees + 45) / 2, 1, (float)degrees};
    sprite_draw_turned(&turned, &image, turn, SPRITE_FULL_OPACITY);
    sprite_draw_swung(&swung, &image, turn);
    for (int i = 0; i < SWING_SIDE * SWING_SIDE; i++) {
      for (int shift = 0; shift < 24; shift += 8) {
        const int apart = abs((int)(turned_pixels[i] >> shift & 0xff) -
          (int)(swung_pixels[i] >> shift & 0xff));
        if (apart > furthest) furthest = apart;
      }
    }
  }
  expect(furthest <= 4, test, "a swung image matches a turned one at every angle and frame edge");
  sprite_image_free(&image);
}

static void clear_frame(void) {
  for (int i = 0; i < FRAME_SIDE * FRAME_SIDE; i++) pixels[i] = BACKGROUND;
}

static uint32_t at(int x, int y) {
  return pixels[y * FRAME_SIDE + x];
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}

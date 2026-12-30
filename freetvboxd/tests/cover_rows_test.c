#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_game_cover_crew.h"
#include "ui_game_cover_paint.h"
#include "ui_game_cover_rows.h"

#define ROW 67
#define ROUNDS 4000
#define SIDE 24

static int failures;

static void expect(int passed, const char *what) {
  if (passed) return;
  failures++;
  printf("FAIL cover_rows_test: %s\n", what);
}

static uint32_t next_random(void) {
  static uint32_t state = 2463534242U;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

static uint32_t random_pixel(void) {
  const uint32_t alphas[] = {0, 0xff, next_random() & 0xff};
  return alphas[next_random() % 3] << 24 | (next_random() & 0xffffff);
}

static void test_wide_and_plain_rows_match(void) {
  int differences = 0;
  for (int round = 0; round < ROUNDS; round++) {
    uint32_t in[ROW];
    uint32_t wide[ROW];
    uint32_t plain[ROW];
    const uint32_t run = next_random() % 4 ? 0 : next_random() % 2 ? 0xff000000U : 1;
    for (int x = 0; x < ROW; x++) {
      in[x] = run == 1 ? 0 : run | random_pixel();
      wide[x] = plain[x] = 0xff000000U | next_random();
    }
    const struct cover_row_look look = {next_random() % 2 ? 255 : (int)(next_random() % 256),
      next_random() & 0xffffff, next_random() % 2 ? 0 : (int)(next_random() % 256)};
    const int count = (int)(next_random() % (ROW + 1));
    cover_row_paint(wide, in, count, &look);
    cover_row_paint_plainly(plain, in, count, &look);
    differences += memcmp(wide, plain, sizeof wide) != 0;
  }
  expect(!differences, "the wide and the plain row paint give the same pixels");
}

static void test_mix_ends(void) {
  expect(cover_mix(0xff102030U, 0xff405060U, 0) == 0xff102030U, "share 0 keeps the pixel below");
  expect(cover_mix(0xff102030U, 0xff405060U, 255) == 0xff405060U, "share 255 is the pixel above");
  expect(cover_mix(0, 0xffffffU, 128) == 0xff808080U, "share 128 is half");
}

static void test_clip(void) {
  uint32_t image_pixels[SIDE * SIDE];
  uint32_t out[SIDE * SIDE];
  for (int i = 0; i < SIDE * SIDE; i++) image_pixels[i] = 0xffffffffU;
  memset(out, 0, sizeof out);
  const struct cover_image image = {image_pixels, SIDE, SIDE};
  const struct cover_canvas canvas = {out, SIDE, 100, 200, {104, 206, 110, 209}};
  cover_paint_picture(&canvas, &image, (struct cover_area){90, 190, 90 + SIDE, 190 + SIDE}, 255,
    NULL);
  cover_paint_picture(&canvas, &image, (struct cover_area){96, 200, 128, 220}, 255, NULL);
  int inside = 0;
  int outside = 0;
  for (int i = 0; i < SIDE * SIDE; i++) {
    const int x = i % SIDE + 100;
    const int y = i / SIDE + 200;
    const int in_clip = x >= 104 && x < 110 && y >= 206 && y < 209;
    inside += in_clip && out[i];
    outside += !in_clip && out[i];
  }
  expect(inside == 18 && !outside, "a picture stays inside the redrawn area, also when it is squashed");
}

static int parts_done[37];

static void note_part(const void *context, int index) {
  if (context == parts_done) __atomic_add_fetch(&parts_done[index], 1, __ATOMIC_RELAXED);
}

static void test_crew_does_each_part_once(void) {
  int wrong = 0;
  for (int round = 1; round <= ROUNDS; round++) {
    const int count = (int)(next_random() % 38);
    memset(parts_done, 0, sizeof parts_done);
    cover_crew_run(note_part, parts_done, count);
    for (int i = 0; i < 37; i++) wrong += parts_done[i] != (i < count);
  }
  expect(!wrong, "two threads do each part once, and all parts before the call returns");
}

static void test_copy(void) {
  uint32_t in[ROW];
  uint32_t out[ROW + 1];
  int wrong = 0;
  for (int count = 0; count <= ROW; count++) {
    memset(out, 0, sizeof out);
    for (int x = 0; x < ROW; x++) in[x] = next_random();
    cover_row_copy(out, in, count, 0xff000000U);
    for (int x = 0; x <= ROW; x++) wrong += out[x] != (x < count ? in[x] | 0xff000000U : 0);
  }
  expect(!wrong, "a row copies in full and not a pixel more");
}

int main(void) {
  test_crew_does_each_part_once();
  test_copy();
  test_wide_and_plain_rows_match();
  test_mix_ends();
  test_clip();
  if (!failures) printf("cover_rows_test: ok\n");
  return failures != 0;
}

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "bt_pad_report.h"
#include "game_screen.h"
#include "game_shared.h"

#define SHARED_BYTES 18101176
#define FRAME_SERIAL_AT 28
#define BOARD_AT 1507408

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void test_buttons(void) {
  expect(game_button_of(GAME_SYSTEM_NES, UI_KEY_OK) == GAME_BUTTON_A, "OK is A");
  expect(game_button_of(GAME_SYSTEM_NES, UI_KEY_GREEN) == GAME_BUTTON_B, "Green is B");
  expect(game_button_of(GAME_SYSTEM_GB, UI_KEY_PLAY_PAUSE) == GAME_BUTTON_START,
    "Play/Pause is Start");
  expect(game_button_of(GAME_SYSTEM_GBC, UI_KEY_YELLOW) == GAME_BUTTON_SELECT,
    "Yellow is Select");
  expect(game_button_of(GAME_SYSTEM_NES, UI_KEY_BACK) == 0, "Back is not a game button");
  expect(game_button_of(GAME_SYSTEM_NES, UI_KEY_RED) == 0, "NES has no shoulder buttons");
  expect(game_button_of(GAME_SYSTEM_SNES, UI_KEY_RED) == GAME_BUTTON_L, "SNES Red is L");
  expect(game_button_of(GAME_SYSTEM_GBA, UI_KEY_BLUE) == GAME_BUTTON_R, "GBA Blue is R");
  expect(game_button_of(GAME_SYSTEM_MEGA_DRIVE, UI_KEY_OK) == GAME_BUTTON_B, "Mega Drive OK is B");
  expect(game_button_of(GAME_SYSTEM_MASTER_SYSTEM, UI_KEY_OK) == GAME_BUTTON_B,
    "Master System OK is button 1");
  expect(game_button_of(GAME_SYSTEM_MASTER_SYSTEM, UI_KEY_YELLOW) == 0,
    "Master System Yellow does not reset the console");
  expect(game_button_of(GAME_SYSTEM_PLAYSTATION, UI_KEY_DIGIT_7) == GAME_BUTTON_L2,
    "PlayStation 7 is L2");
  expect(game_button_of(GAME_SYSTEM_ATARI_2600, UI_KEY_OK) == GAME_BUTTON_B, "Atari fire");
  expect(game_button_of(GAME_SYSTEM_NONE, UI_KEY_OK) == 0, "no layout without a system");
}

static uint32_t pad(enum bt_pad_button position) {
  return 1u << position;
}

static void test_pad_buttons(void) {
  expect(game_pad_buttons(GAME_SYSTEM_NES, pad(BT_PAD_EAST)) == GAME_BUTTON_A, "NES east is A");
  expect(game_pad_buttons(GAME_SYSTEM_NES, pad(BT_PAD_SOUTH)) == GAME_BUTTON_B, "NES south is B");
  expect(game_pad_buttons(GAME_SYSTEM_NES, pad(BT_PAD_START) | pad(BT_PAD_SELECT)) ==
    (GAME_BUTTON_START | GAME_BUTTON_SELECT), "NES Plus and Minus are Start and Select");
  expect(game_pad_buttons(GAME_SYSTEM_NES, pad(BT_PAD_UP) | pad(BT_PAD_LEFT)) ==
    (GAME_BUTTON_UP | GAME_BUTTON_LEFT), "a diagonal holds two directions");
  expect(game_pad_buttons(GAME_SYSTEM_NES, pad(BT_PAD_L1) | pad(BT_PAD_HOME)) == 0,
    "NES has no shoulders and Home is not a game button");
  expect(game_pad_buttons(GAME_SYSTEM_SNES, pad(BT_PAD_NORTH) | pad(BT_PAD_WEST)) ==
    (GAME_BUTTON_X | GAME_BUTTON_Y), "SNES north is X and west is Y");
  expect(game_pad_buttons(GAME_SYSTEM_GBA, pad(BT_PAD_R1)) == GAME_BUTTON_R, "GBA R");
  expect(game_pad_buttons(GAME_SYSTEM_GBA, pad(BT_PAD_L2)) == 0, "GBA has no ZL");
  expect(game_pad_buttons(GAME_SYSTEM_MEGA_DRIVE, pad(BT_PAD_WEST)) == GAME_BUTTON_Y,
    "Mega Drive west is A");
  expect(game_pad_buttons(GAME_SYSTEM_MEGA_DRIVE, pad(BT_PAD_EAST)) == GAME_BUTTON_A,
    "Mega Drive east is C");
  expect(game_pad_buttons(GAME_SYSTEM_MASTER_SYSTEM, pad(BT_PAD_SELECT)) == 0,
    "Master System Minus does not reset the console");
  expect(game_pad_buttons(GAME_SYSTEM_GAME_GEAR, pad(BT_PAD_SOUTH)) == GAME_BUTTON_B,
    "Game Gear south is button 1");
  expect(game_pad_buttons(GAME_SYSTEM_PLAYSTATION, pad(BT_PAD_L2) | pad(BT_PAD_R2)) ==
    (GAME_BUTTON_L2 | GAME_BUTTON_R2), "PlayStation ZL and ZR are L2 and R2");
  expect(game_pad_buttons(GAME_SYSTEM_ATARI_2600, pad(BT_PAD_NORTH)) == GAME_BUTTON_B,
    "every Atari face button is fire");
  expect(game_pad_buttons(GAME_SYSTEM_NONE, pad(BT_PAD_EAST)) == 0, "no layout without a system");
}

static void test_second_player(void) {
  static const enum game_system for_two[] = {GAME_SYSTEM_NES, GAME_SYSTEM_SNES,
    GAME_SYSTEM_MEGA_DRIVE, GAME_SYSTEM_MASTER_SYSTEM, GAME_SYSTEM_PLAYSTATION,
    GAME_SYSTEM_ATARI_2600};
  static const enum game_system for_one[] = {GAME_SYSTEM_GB, GAME_SYSTEM_GBC, GAME_SYSTEM_GBA,
    GAME_SYSTEM_GAME_GEAR, GAME_SYSTEM_NONE};
  for (size_t i = 0; i < sizeof for_two / sizeof for_two[0]; i++) {
    expect(game_system_second_player(for_two[i]), "a console with a second pad");
  }
  for (size_t i = 0; i < sizeof for_one / sizeof for_one[0]; i++) {
    expect(!game_system_second_player(for_one[i]), "a console with one pad");
  }
}

static void test_shared_memory_layout(void) {
  expect(GAME_SHARED_MAGIC == 0x46544256U && sizeof(struct game_shared) == SHARED_BYTES &&
    offsetof(struct game_shared, frame_serial) == FRAME_SERIAL_AT &&
    offsetof(struct game_shared, board) == BOARD_AT &&
    offsetof(struct game_shared, quick_notice) == 18100880 &&
    offsetof(struct game_shared, core_mhz) == 18101172,
    "a new layout of the shared memory needs a new magic number");
}

static void test_pad_newly_pressed(void) {
  uint32_t held = 0;
  const uint32_t l1 = pad(BT_PAD_L1);
  const uint32_t up = pad(BT_PAD_UP);
  expect(!game_pad_newly_pressed(0, &held), "a pad at rest is no press");
  expect(game_pad_newly_pressed(l1, &held), "a button with no menu key is a press");
  expect(!game_pad_newly_pressed(l1, &held), "a held button is no new press");
  expect(game_pad_newly_pressed(l1 | up, &held), "a second button is a press");
  expect(!game_pad_newly_pressed(up, &held), "a release is no press");
  expect(game_pad_newly_pressed(l1 | up, &held), "the same button again is a press");
  expect(!game_pad_newly_pressed(0, &held), "a pad that goes away is no press");
}

static void test_controllers(void) {
  const enum game_system remote_only[] = {GAME_SYSTEM_NES, GAME_SYSTEM_GB, GAME_SYSTEM_GBC,
    GAME_SYSTEM_MEGA_DRIVE, GAME_SYSTEM_MASTER_SYSTEM, GAME_SYSTEM_GAME_GEAR,
    GAME_SYSTEM_ATARI_2600};
  for (size_t i = 0; i < sizeof remote_only / sizeof remote_only[0]; i++) {
    expect(!game_needs_controller(remote_only[i]), "remote is enough");
  }
  expect(game_needs_controller(GAME_SYSTEM_SNES), "SNES needs a controller");
  expect(game_controller_buttons_missing(GAME_SYSTEM_GBA) == (GAME_BUTTON_L | GAME_BUTTON_R),
    "GBA misses only L and R");
  expect(game_controller_buttons_missing(GAME_SYSTEM_PLAYSTATION) & GAME_BUTTON_R2,
    "PlayStation misses R2");
}

static void test_blend(void) {
  const uint32_t previous[2] = {0xff000000U, 0xffffffffU};
  const uint32_t current[2] = {0xffffffffU, 0xff204060U};
  uint32_t out[2];
  game_screen_blend(out, previous, current, 2);
  expect(out[0] == 0xff7f7f7fU, "black and white blend to grey");
  expect(out[1] == 0xff8f9fafU, "colours average per channel");
}

static void test_rects(void) {
  const struct game_rect nes = game_screen_rect(1920, 1080, 256, 240, 1, 1);
  expect(nes.factor == 4 && nes.x == 448 && nes.y == 60, "NES 4x at 1080");
  const struct game_rect gb = game_screen_rect(1920, 1080, 160, 144, 1, 1);
  expect(gb.factor == 7 && gb.width == 1120 && gb.height == 1008, "Game Boy 7x at 1080");
  const struct game_rect small = game_screen_rect(1280, 720, 160, 144, 0, 0);
  expect(small.factor == 5 && small.x == 240 && small.y == 0, "Game Boy 5x at 720");
  const struct game_rect none = game_screen_rect(100, 100, 256, 240, 1, 1);
  expect(none.factor == 0, "too small a screen gives no picture");
  const struct game_rect atari = game_screen_rect(1920, 1080, 160, 210, 2, 1);
  expect(atari.factor == 5 && atari.across == 10 && atari.down == 5 && atari.width == 1600,
    "Atari pixels are twice as wide");
  const struct game_rect tall = game_screen_rect(1920, 1080, 640, 240, 1, 2);
  expect(tall.factor == 2 && tall.down == 4 && tall.height == 960, "interlaced rows doubled");
}

static void test_scale(void) {
  enum { WIDTH = 20, HEIGHT = 12 };
  uint32_t layer[WIDTH * HEIGHT] = {0};
  const uint32_t pixels[4] = {1, 2, 3, 4};
  const struct game_rect rect = game_screen_rect(WIDTH, HEIGHT, 2, 2, 1, 1);
  game_screen_scale((uint8_t *)layer, WIDTH * 4, &rect, pixels, 2, 2);
  expect(rect.factor == 6 && rect.x == 4 && rect.y == 0, "rect for the scale test");
  expect(layer[4] == 1 && layer[9] == 1 && layer[10] == 2 && layer[15] == 2, "first row");
  expect(layer[5 * WIDTH + 4] == 1 && layer[6 * WIDTH + 4] == 3, "rows repeat by the factor");
  expect(layer[11 * WIDTH + 15] == 4 && layer[3] == 0 && layer[16] == 0, "edges untouched");
}

static void test_fill_rects(void) {
  const struct game_rect snes = game_screen_fill_rect(1920, 1080, 256, 224, 1, 1);
  expect(snes.width == 1234 && snes.height == 1080 && snes.x == 343 && snes.y == 0,
    "Super Nintendo fills the height with square pixels");
  expect(snes.factor == 4 && snes.across == 4 && snes.down == 4, "Super Nintendo prescale 4x");
  const struct game_rect gb = game_screen_fill_rect(1920, 1080, 160, 144, 1, 1);
  expect(gb.width == 1200 && gb.x == 360 && gb.factor == 7, "Game Boy fills to 1200 wide");
  const struct game_rect gba = game_screen_fill_rect(1920, 1080, 240, 160, 1, 1);
  expect(gba.width == 1620 && gba.x == 150 && gba.factor == 6, "Game Boy Advance 3:2");
  const struct game_rect atari = game_screen_fill_rect(1920, 1080, 160, 210, 2, 1);
  expect(atari.width == 1646 && atari.across == 10 && atari.down == 5,
    "Atari keeps its wide pixels");
  const struct game_rect wide = game_screen_fill_rect(1920, 1080, 400, 100, 1, 1);
  expect(wide.width == 1920 && wide.height == 480 && wide.y == 300 && wide.factor == 4,
    "a wide picture fills the width");
  const struct game_rect small = game_screen_fill_rect(1280, 720, 160, 144, 1, 1);
  expect(small.width == 800 && small.height == 720 && small.x == 240, "Game Boy fills 720");
  const struct game_rect none = game_screen_fill_rect(1920, 1080, 0, 144, 1, 1);
  expect(none.factor == 0, "no frame gives no picture");
}

static void test_prescale(void) {
  const struct game_rect fill = game_screen_fill_rect(1920, 1080, 160, 144, 1, 1);
  const struct game_rect gb = game_screen_prescale(&fill, 160, 144);
  expect(gb.x == 0 && gb.y == 0 && gb.width == 1120 && gb.height == 1008,
    "Game Boy prescale is the whole-number part");
  const struct game_rect sharp = game_screen_rect(1920, 1080, 256, 240, 1, 1);
  const struct game_rect nes = game_screen_prescale(&sharp, 256, 240);
  expect(nes.width == sharp.width && nes.height == sharp.height, "sharp prescale is 1:1");
  const struct game_rect empty = {0};
  expect(game_screen_prescale(&empty, 256, 240).factor == 0, "no rect gives no prescale");
}

static void test_edges(void) {
  struct game_rect edges[GAME_EDGE_LIMIT];
  const struct game_rect fill = game_screen_fill_rect(1920, 1080, 256, 224, 1, 1);
  expect(game_screen_edges(&fill, 1920, 1080, edges) == 2, "a filled picture has two side edges");
  expect(edges[0].x == 0 && edges[0].width == 343 && edges[0].height == 1080, "left edge");
  expect(edges[1].x == 1577 && edges[1].width == 343, "right edge");
  const struct game_rect sharp = game_screen_rect(1920, 1080, 256, 240, 1, 1);
  expect(game_screen_edges(&sharp, 1920, 1080, edges) == 4, "a sharp picture has four edges");
  expect(edges[0].y == 0 && edges[0].height == 60 && edges[0].width == 1920, "top edge");
  expect(edges[1].y == 1020 && edges[1].height == 60, "bottom edge");
  expect(edges[2].y == 60 && edges[2].height == 960 && edges[2].width == 448, "side edge");
  const struct game_rect whole = {0, 0, 1920, 1080, 1, 1, 1};
  expect(game_screen_edges(&whole, 1920, 1080, edges) == 0, "a full picture has no edges");
  const struct game_rect left_edge = {.width = 343, .height = 1080};
  const struct game_rect left = game_backdrop_source(&left_edge, 1920, 1080);
  expect(left.x == 0 && left.width == 43 && left.y == 0 && left.height == 135,
    "the left edge takes the first 43 backdrop columns");
  const struct game_rect right_edge = {.x = 1577, .width = 343, .height = 1080};
  const struct game_rect right = game_backdrop_source(&right_edge, 1920, 1080);
  expect(right.x == 197 && right.width == 43, "the right edge takes the last 43 columns");
  const struct game_rect corner = {.x = 1919, .y = 1079, .width = 1, .height = 1};
  const struct game_rect sliver = game_backdrop_source(&corner, 1920, 1080);
  expect(sliver.x == 239 && sliver.width == 1 && sliver.y == 134 && sliver.height == 1,
    "a one-pixel edge still takes one cell");
}

static void fill_frame(uint32_t *pixels, int width, int height, uint32_t left, uint32_t right) {
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) pixels[y * width + x] = x < width / 2 ? left : right;
  }
}

static void test_backdrop(void) {
  enum { WIDTH = 64, HEIGHT = 36 };
  static uint32_t pixels[WIDTH * HEIGHT];
  struct game_backdrop backdrop = {0};
  fill_frame(pixels, WIDTH, HEIGHT, 0xff808080U, 0xff808080U);
  game_backdrop_update(&backdrop, pixels, WIDTH, HEIGHT);
  expect(backdrop.ready && backdrop.cells[0][0][0] == 57 && backdrop.cells[17][31][2] == 57,
    "grey darkens to 45%");
  fill_frame(pixels, WIDTH, HEIGHT, 0xffffffffU, 0xffffffffU);
  game_backdrop_update(&backdrop, pixels, WIDTH, HEIGHT);
  expect(backdrop.cells[9][16][1] == 71, "a new picture blends in by a quarter");
  for (int i = 0; i < 40; i++) game_backdrop_update(&backdrop, pixels, WIDTH, HEIGHT);
  expect(backdrop.cells[9][16][1] >= 112 && backdrop.cells[9][16][1] <= 114,
    "repeated pictures settle");
  struct game_backdrop split = {0};
  fill_frame(pixels, WIDTH, HEIGHT, 0xff000000U, 0xffffffffU);
  game_backdrop_update(&split, pixels, WIDTH, HEIGHT);
  const int left = split.cells[9][0][0];
  const int middle_left = split.cells[9][15][0];
  const int middle_right = split.cells[9][16][0];
  const int right = split.cells[9][31][0];
  expect(left < middle_left && middle_left < middle_right && middle_right < right,
    "the blur makes a smooth ramp");
  static uint32_t surface[GAME_BACKDROP_SURFACE_HEIGHT][GAME_BACKDROP_SURFACE_WIDTH + 8];
  game_backdrop_paint(&split, (uint8_t *)surface, sizeof surface[0]);
  int rising = 1;
  for (int x = 1; x < GAME_BACKDROP_SURFACE_WIDTH; x++) {
    rising = rising && (surface[67][x] & 0xff) >= (surface[67][x - 1] & 0xff);
  }
  expect(rising, "the painted backdrop rises smoothly from dark to light");
  expect((surface[67][0] & 0xff) == (uint32_t)left && (surface[67][239] & 0xff) == (uint32_t)right,
    "the painted ends match the end cells");
  expect(surface[134][0] >> 24 == 0xff && surface[0][239] >> 24 == 0xff, "every pixel is opaque");
  struct game_backdrop grey = {0};
  fill_frame(pixels, WIDTH, HEIGHT, 0xff808080U, 0xff808080U);
  game_backdrop_update(&grey, pixels, WIDTH, HEIGHT);
  game_backdrop_paint(&grey, (uint8_t *)surface, sizeof surface[0]);
  expect(surface[0][0] == 0xff393939U && surface[100][200] == 0xff393939U,
    "a flat backdrop paints flat");
}

int main(void) {
  test_buttons();
  test_pad_buttons();
  test_second_player();
  test_shared_memory_layout();
  test_pad_newly_pressed();
  test_controllers();
  test_blend();
  test_rects();
  test_scale();
  test_fill_rects();
  test_prescale();
  test_edges();
  test_backdrop();
  if (failures) return 1;
  printf("game_screen_test passed\n");
  return 0;
}

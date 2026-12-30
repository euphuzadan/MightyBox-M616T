#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "golf_board.h"

#define WIDTH 500
#define HEIGHT 300
#define FRAME_MS 20
#define ROLL_FRAMES 1500
#define BALL_REACH 26.0f
#define SETTLE_MS 2800
#define EDGE_REACH 30.0f
#define EDGE_LEFT_BEHIND 150.0f
#define SHOT_LIMIT 4
#define HARD_NOTCH 36
#define SOFT_NOTCH 14

struct sequence {
  const char *name;
  int hole;
  int aims[SHOT_LIMIT];
  int notches[SHOT_LIMIT];
  int settle_ms;
};

static const struct sequence sequences[] = {
  {"two hard shots off the edges", 1, {90, 90}, {HARD_NOTCH, HARD_NOTCH}, 0},
  {"a soft shot, then a hard one", 1, {60, 200}, {SOFT_NOTCH, HARD_NOTCH}, 0},
  {"a hard shot, then a soft one", 1, {200, 60}, {HARD_NOTCH, SOFT_NOTCH}, 0},
  {"an edge, then the tunnel", 2, {80, 0}, {HARD_NOTCH, HARD_NOTCH}, 0},
  {"the tunnel, then an edge", 2, {0, 120}, {HARD_NOTCH, HARD_NOTCH}, 0},
  {"sand, then an edge", 4, {30, 300}, {HARD_NOTCH, HARD_NOTCH}, SETTLE_MS},
  {"bumpers, twice", 6, {0, 180, 0}, {HARD_NOTCH, HARD_NOTCH, HARD_NOTCH}, 0},
  {"water, twice", 10, {335, 335}, {HARD_NOTCH, HARD_NOTCH}, SETTLE_MS},
};
static int failures;
static uint32_t *shown_pixels;
static uint32_t *fresh_pixels;

static void expect(int condition, const char *name, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL golf board: %s: %s\n", name, what);
}

static struct sprite_frame frame_on(uint32_t *pixels) {
  return (struct sprite_frame){pixels, WIDTH, HEIGHT, WIDTH};
}

static void step(void) {
  const struct sprite_frame frame = frame_on(shown_pixels);
  golf_board_advance(FRAME_MS);
  golf_board_draw(&frame, FRAME_MS);
}

static void draw_fresh(struct golf_game state) {
  const struct sprite_frame frame = frame_on(fresh_pixels);
  golf_board_start_hole(state.hole);
  *golf_board_stage() = state;
  golf_board_draw(&frame, 0);
}

static int marks_left(void) {
  const struct golf_game state = *golf_board_game();
  draw_fresh(state);
  const float ball_x = state.ball_x * WIDTH / GOLF_WIDTH;
  const float ball_y = state.ball_y * WIDTH / GOLF_WIDTH;
  const float reach = BALL_REACH * WIDTH / GOLF_WIDTH;
  int left = 0;
  for (int y = 0; y < HEIGHT; y++) {
    for (int x = 0; x < WIDTH; x++) {
      if (hypotf((float)x - ball_x, (float)y - ball_y) < reach) continue;
      left += shown_pixels[y * WIDTH + x] != fresh_pixels[y * WIDTH + x];
    }
  }
  return left;
}

static int marks_at(struct golf_spot spot) {
  draw_fresh(*golf_board_game());
  const float scale = WIDTH / GOLF_WIDTH;
  int left = 0;
  for (int y = 0; y < HEIGHT; y++) {
    for (int x = 0; x < WIDTH; x++) {
      if (hypotf((float)x - spot.x * scale, (float)y - spot.y * scale) > EDGE_REACH * scale) {
        continue;
      }
      left += shown_pixels[y * WIDTH + x] != fresh_pixels[y * WIDTH + x];
    }
  }
  return left;
}

static void hit(int aim, int notch) {
  while (golf_power_notch(golf_board_game()) != notch) step();
  golf_board_stage()->aim_degrees = aim;
  golf_board_press();
}

static void play(const struct sequence *sequence, int shots) {
  golf_board_start_hole(sequence->hole);
  step();
  for (int shot = 0; shot < shots; shot++) {
    hit(sequence->aims[shot], sequence->notches[shot]);
    for (int i = 0; i < ROLL_FRAMES && golf_board_game()->phase == GOLF_ROLLING; i++) step();
  }
}

static void check_no_trail(void) {
  for (int frames = 1; frames < ROLL_FRAMES; frames++) {
    golf_board_start_hole(1);
    step();
    hit(80, HARD_NOTCH);
    for (int i = 0; i < frames; i++) step();
    if (golf_board_game()->phase != GOLF_ROLLING) return;
    if (!marks_left()) continue;
    expect(0, "a rolling ball", "nothing is drawn behind the ball");
    return;
  }
}

static void check_nothing_stays(void) {
  for (size_t i = 0; i < sizeof sequences / sizeof sequences[0]; i++) {
    const struct sequence *sequence = &sequences[i];
    for (int shots = 1; shots <= SHOT_LIMIT && sequence->notches[shots - 1]; shots++) {
      play(sequence, shots);
      if (golf_board_game()->phase != GOLF_AIMING) continue;
      for (int spent = 0; spent < sequence->settle_ms; spent += FRAME_MS) step();
      expect(!marks_left(), sequence->name, "no mark stays on the course when the ball rests");
    }
  }
}

static void check_edge_shows_no_mark(void) {
  for (int aim = 60; aim <= 120; aim += 30) {
    golf_board_start_hole(1);
    golf_board_stage()->impact_x = 0;
    step();
    hit(aim, HARD_NOTCH);
    const struct golf_game *game = golf_board_game();
    for (int i = 0; i < ROLL_FRAMES && !(game->impact_x > 0); i++) step();
    const struct golf_spot edge = {game->impact_x, game->impact_y};
    for (int i = 0; i < ROLL_FRAMES && hypotf(game->ball_x - edge.x, game->ball_y - edge.y) <
      EDGE_LEFT_BEHIND && game->phase == GOLF_ROLLING; i++) step();
    expect(game->phase == GOLF_ROLLING && !marks_at(edge), "an edge",
      "nothing stays at the edge after the ball leaves it");
  }
}

static void check_next_hole_is_clean(void) {
  golf_board_restart();
  step();
  struct golf_game *game = golf_board_stage();
  game->ball_x = game->course->cup.x - 40;
  game->ball_y = game->course->cup.y;
  hit(0, 10);
  for (int i = 0; i < ROLL_FRAMES && game->phase != GOLF_PROGRESS; i++) step();
  expect(game->dropped, "a holed ball", "the ball drops");
  golf_board_press();
  step();
  expect(game->hole == 1 && !marks_left(), "a holed ball", "the next hole starts with no marks");
}

int main(void) {
  shown_pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *shown_pixels);
  fresh_pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *fresh_pixels);
  if (!shown_pixels || !fresh_pixels || golf_board_start(WIDTH, HEIGHT, NULL)) return 1;
  check_nothing_stays();
  check_edge_shows_no_mark();
  check_no_trail();
  check_next_hole_is_clean();
  golf_board_stop();
  free(shown_pixels);
  free(fresh_pixels);
  if (failures) return 1;
  printf("golf board: all passed\n");
  return 0;
}

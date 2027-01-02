#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_art.h"
#include "game_art_pack_files.h"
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
#define SETTLE_FRAMES 30
#define FLAG_REACH 12.0f
#define HARD_NOTCH 36
#define SOFT_NOTCH 14
#define AWAY_AIM 180
#define BALL_INSIDE 8.5f
#define CLOTH_MIDDLE -44.0f
#define CLOTH_REACH 2.0f
#define CLOTH_TIP 34.0f
#define CLOTH_TIP_DOWN -45.0f
#define PAINTED_FOOT_ABOVE_CUP 7.0f
#define POST_TOUCH (GOLF_POST_RADIUS + GOLF_BALL_RADIUS)
#define NAME_LIMIT 64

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
static int differs_within(struct golf_spot spot, const uint32_t *before, float reach);
static uint32_t *shown_pixels;
static uint32_t *fresh_pixels;
static int ball_shown;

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

static int blue_at(struct golf_spot spot) {
  const float scale = WIDTH / GOLF_WIDTH;
  const int x = (int)(spot.x * scale);
  const int y = (int)(spot.y * scale);
  const uint32_t pixel = shown_pixels[y * WIDTH + x];
  const int red = (int)(pixel >> 16 & 0xff);
  const int blue = (int)(pixel & 0xff);
  return blue - red > 90;
}

static int white_at(struct golf_spot spot) {
  const float scale = WIDTH / GOLF_WIDTH;
  const uint32_t pixel = shown_pixels[(int)(spot.y * scale) * WIDTH + (int)(spot.x * scale)];
  return (pixel >> 16 & 0xff) > 180 && (pixel >> 8 & 0xff) > 180 && (pixel & 0xff) > 180;
}

static struct golf_spot ball_of(int player) {
  const struct golf_game *game = &golf_board_match()->games[player];
  return (struct golf_spot){game->ball_x, game->ball_y};
}

static void step_until_turn_of(int player) {
  for (int i = 0; i < ROLL_FRAMES && golf_match_player_to_play(golf_board_match()) != player; i++) {
    step();
  }
  for (int i = 0; i < SETTLE_FRAMES; i++) step();
}

static struct golf_spot beside(struct golf_spot spot, float right, float down) {
  return (struct golf_spot){spot.x + right, spot.y + down};
}

static void show_balls(int hole, const struct golf_spot *in_play, const struct golf_spot *waiting,
  uint32_t *pixels) {
  const struct sprite_frame frame = frame_on(pixels);
  golf_board_start_hole(hole);
  struct golf_match *match = (struct golf_match *)golf_board_match();
  struct golf_game *game = &match->games[match->turn];
  struct golf_game *other = &match->games[!match->turn];
  game->aim_degrees = AWAY_AIM;
  game->ball_x = in_play->x;
  game->ball_y = in_play->y;
  if (waiting) {
    other->ball_x = waiting->x;
    other->ball_y = waiting->y;
    other->strokes[hole] = 1;
  }
  golf_board_draw(&frame, 0);
  golf_board_draw(&frame, SETTLE_MS);
}

static int course_over_ball(struct golf_spot ball) {
  const float scale = WIDTH / GOLF_WIDTH;
  int covered = 0;
  ball_shown = 0;
  for (int y = 0; y < HEIGHT; y++) {
    for (int x = 0; x < WIDTH; x++) {
      const float away = hypotf((float)x + 0.5f - ball.x * scale, (float)y + 0.5f - ball.y * scale);
      if (away > BALL_INSIDE * scale) continue;
      const int same = shown_pixels[y * WIDTH + x] == fresh_pixels[y * WIDTH + x];
      covered += same;
      ball_shown += !same;
    }
  }
  return covered;
}

static void expect_behind(struct golf_spot ball, int behind, const char *name, const char *what) {
  expect((course_over_ball(ball) > 0) == behind, name, what);
  expect(ball_shown > 0, name, "a part of the ball shows");
}

static void expect_order(int hole, struct golf_spot ball, int behind, const char *what) {
  char name[NAME_LIMIT];
  const struct golf_spot tee = golf_hole_at(hole)->tee;
  show_balls(hole, &tee, NULL, fresh_pixels);
  show_balls(hole, &ball, NULL, shown_pixels);
  snprintf(name, sizeof name, "hole %d, the ball in play", hole + 1);
  expect_behind(ball, behind, name, what);
  if (golf_board_match()->players < GAME_PLAYERS_MOST) return;
  show_balls(hole, &tee, &ball, shown_pixels);
  snprintf(name, sizeof name, "hole %d, the waiting ball", hole + 1);
  expect_behind(ball, behind, name, what);
}

static void start_players(int count, enum game_difficulty level) {
  const struct game_players players = {count, {level, level}};
  game_players_set(&players);
  golf_board_restart();
}

static void check_order_at_the_flag(float foot_above_cup) {
  const float line = -foot_above_cup - GOLF_BALL_RADIUS;
  for (int hole = 0; hole < GOLF_FRONT_NINE; hole++) {
    const struct golf_spot cup = golf_hole_at(hole)->cup;
    expect_order(hole, beside(cup, 12, CLOTH_MIDDLE), 1, "behind the cloth");
    expect_order(hole, beside(cup, -2, line - 8), 1, "behind the pole, above its foot");
    expect_order(hole, beside(cup, 0, line - 1), 1, "behind the pole, just above its foot");
    expect_order(hole, beside(cup, 0, line + 1), 0, "in front, just below the foot");
    expect_order(hole, beside(cup, 0, 18), 0, "in front, below the cup");
    expect_order(hole, beside(cup, 14, line + 1), 0, "in front, beside the foot");
  }
}

static void check_each_ball_has_its_order(void) {
  for (int hole = 0; hole < 2; hole++) {
    const struct golf_spot cup = golf_hole_at(hole)->cup;
    const struct golf_spot tee = golf_hole_at(hole)->tee;
    const struct golf_spot above = beside(cup, 0, -30);
    const struct golf_spot below = beside(cup, 0, 18);
    show_balls(hole, &tee, NULL, fresh_pixels);
    show_balls(hole, &above, &below, shown_pixels);
    expect(course_over_ball(above) && !course_over_ball(below), "two balls at the flag",
      "the ball in play is behind and the waiting ball is in front");
    show_balls(hole, &below, &above, shown_pixels);
    expect(course_over_ball(above) && !course_over_ball(below), "two balls at the flag",
      "the waiting ball is behind and the ball in play is in front");
    const struct golf_spot upper = beside(tee, 0, 60);
    const struct golf_spot lower = beside(upper, 0, 12);
    show_balls(hole, &upper, &lower, shown_pixels);
    expect(blue_at(beside(upper, 0, 6)) == !hole, "two balls that touch", "the lower one shows");
    show_balls(hole, &lower, &upper, shown_pixels);
    expect(blue_at(beside(upper, 0, 6)) == hole, "two balls that touch", "the lower one shows");
  }
}

static void check_order_of_a_tipping_ball(void) {
  for (int above = 0; above < 2; above++) {
    const struct sprite_frame frame = frame_on(shown_pixels);
    const struct golf_spot cup = golf_hole_at(0)->cup;
    show_balls(0, &golf_hole_at(0)->tee, NULL, fresh_pixels);
    const struct golf_spot start = beside(cup, 0, above ? -19 : 18);
    show_balls(0, &start, NULL, shown_pixels);
    struct golf_game *game = golf_board_stage();
    game->phase = GOLF_ROLLING;
    game->tip_ms = GOLF_TIP_MS;
    game->tip_from = start;
    const struct golf_spot sways[] = {beside(cup, 0, -19), beside(cup, 0, -8)};
    for (int i = 0; i < 2; i++) {
      game->ball_x = sways[i].x;
      game->ball_y = sways[i].y;
      golf_board_draw(&frame, 0);
      expect((course_over_ball(sways[i]) > 0) == above, "a ball that tips",
        "it keeps the order of its start");
    }
  }
}

static void hole_out_from_the_left(int hole, const struct golf_spot *waiting) {
  const struct golf_spot start = beside(golf_hole_at(hole)->cup, -40, 0);
  show_balls(hole, &start, waiting, shown_pixels);
  for (int i = 0; i < SETTLE_FRAMES; i++) step();
  hit(0, 10);
  for (int i = 0; i < ROLL_FRAMES && golf_board_game()->phase != GOLF_HOLE_DONE; i++) step();
  expect(golf_board_game()->dropped, "a ball in the cup", "the ball drops");
}

static void check_waiting_ball_beside_the_open_cup(void) {
  const struct golf_spot cup = golf_hole_at(0)->cup;
  const struct golf_spot waiting = beside(cup, 0, 15);
  hole_out_from_the_left(0, &waiting);
  for (int i = 0; i < SETTLE_FRAMES; i++) step();
  expect(blue_at(beside(waiting, 0, -1)), "a cup beside the waiting ball",
    "the front of the cup does not cut the waiting ball");
}

static void check_ball_in_a_tunnel_is_under_the_flag(void) {
  const int hole = 11;
  const struct sprite_frame frame = frame_on(shown_pixels);
  const struct golf_spot tip_of_cloth = beside(golf_hole_at(hole)->cup, CLOTH_TIP, CLOTH_TIP_DOWN);
  show_balls(hole, &golf_hole_at(hole)->tee, NULL, fresh_pixels);
  show_balls(hole, &golf_hole_at(hole)->tee, NULL, shown_pixels);
  struct golf_game *game = golf_board_stage();
  game->phase = GOLF_ROLLING;
  game->tunnel = 1;
  int crossed = 0;
  for (int ms = game->course->tunnels[1].travel_ms; ms > 0; ms--) {
    game->tunnel_ms = ms;
    const struct golf_spot ball = golf_tunnel_spot(game);
    if (hypotf(ball.x - tip_of_cloth.x, ball.y - tip_of_cloth.y) >= GOLF_BALL_RADIUS) continue;
    crossed = 1;
    golf_board_draw(&frame, 0);
    expect(!differs_within(tip_of_cloth, fresh_pixels, CLOTH_REACH), "a ball in a tunnel",
      "it passes under the cloth");
  }
  expect(crossed, "a ball in a tunnel", "the line of the tunnel passes under the cloth");
}

static void check_order_at_posts(void) {
  for (int hole = 0; hole < GOLF_FRONT_NINE; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    for (int i = 0; i < golf_post_count(course); i++) {
      expect_order(hole, beside(course->posts[i], 0, -POST_TOUCH), 1, "behind the cap of a post");
      expect_order(hole, beside(course->posts[i], 0, POST_TOUCH), 0, "in front of a post");
      expect_order(hole, beside(course->posts[i], -POST_TOUCH, 0), 0, "beside a post");
    }
  }
}

static void check_waiting_ball_behind_a_post_during_a_drop(void) {
  const int hole = 2;
  const struct golf_spot post = golf_hole_at(hole)->posts[1];
  const struct golf_spot waiting = beside(post, 0, -POST_TOUCH);
  show_balls(hole, &golf_hole_at(hole)->tee, NULL, fresh_pixels);
  hole_out_from_the_left(hole, &waiting);
  expect(waiting.y + GOLF_BALL_RADIUS > golf_hole_at(hole)->cup.y, "a drop on hole 3",
    "the waiting ball is lower than the foot of the flag");
  expect_behind(waiting, 1, "a drop on hole 3", "the post stays over the waiting ball");
}

static int start_painted(void) {
  struct golf_art_files art;
  const int complete = !board_art_read_golf(GAME_ART_PACK_HOST_DIRECTORY, &art);
  const int failed = !complete || golf_board_start(WIDTH, HEIGHT, &art);
  board_art_free_golf(&art);
  return failed || !golf_board_has_art();
}

static void check_order(int painted) {
  for (int players = 1; players <= GAME_PLAYERS_MOST; players++) {
    start_players(players, GAME_DIFFICULTY_NORMAL);
    check_order_at_the_flag(painted ? PAINTED_FOOT_ABOVE_CUP : 0);
    if (painted) check_order_at_posts();
  }
  check_each_ball_has_its_order();
  if (!painted) check_order_of_a_tipping_ball();
  check_waiting_ball_beside_the_open_cup();
  if (painted) check_waiting_ball_behind_a_post_during_a_drop();
  start_players(1, GAME_DIFFICULTY_HARD);
  if (painted) check_ball_in_a_tunnel_is_under_the_flag();
}

static int differs_near(struct golf_spot spot, const uint32_t *before) {
  return differs_within(spot, before, FLAG_REACH);
}

static int differs_within(struct golf_spot spot, const uint32_t *before, float reach) {
  const float scale = WIDTH / GOLF_WIDTH;
  int differs = 0;
  for (int y = 0; y < HEIGHT; y++) {
    for (int x = 0; x < WIDTH; x++) {
      const float away = hypotf((float)x - spot.x * scale, (float)y - spot.y * scale);
      if (away > reach * scale) continue;
      differs += shown_pixels[y * WIDTH + x] != before[y * WIDTH + x];
    }
  }
  return differs;
}

static void check_two_balls(void) {
  const char *name = "two balls";
  const struct game_players two = {2, {GAME_DIFFICULTY_EASY, GAME_DIFFICULTY_NORMAL}};
  const struct game_players one = GAME_FOR_ONE;
  game_players_set(&two);
  golf_board_restart();
  for (int i = 0; i < SETTLE_FRAMES; i++) step();
  expect(white_at(ball_of(0)), name, "Player 1 starts with the white ball");
  memcpy(fresh_pixels, shown_pixels, (size_t)WIDTH * HEIGHT * sizeof *shown_pixels);
  hit((int)golf_board_game()->aim_degrees, SOFT_NOTCH);
  step_until_turn_of(2);
  expect(blue_at(ball_of(1)), name, "Player 2 has a blue ball");
  expect(white_at(ball_of(0)), name, "the white ball stays on the green");
  hit((int)golf_board_game()->aim_degrees + 4, SOFT_NOTCH + 5);
  step_until_turn_of(1);
  expect(white_at(ball_of(0)) && blue_at(ball_of(1)), name,
    "both balls show in the turn of Player 1");
  const struct golf_spot cup = golf_board_game()->course->cup;
  const struct golf_spot flag = {cup.x + FLAG_REACH, cup.y - GOLF_POLE_HEIGHT + FLAG_REACH};
  struct golf_game *game = golf_board_stage();
  game->ball_x = cup.x - 40;
  game->ball_y = cup.y;
  hit(0, 10);
  for (int i = 0; i < ROLL_FRAMES && game->phase != GOLF_HOLE_DONE; i++) step();
  for (int i = 0; i < SETTLE_FRAMES; i++) step();
  expect(game->dropped && differs_near(flag, fresh_pixels), name, "the flag lifts for a ball");
  step_until_turn_of(2);
  expect(!differs_near(flag, fresh_pixels), name,
    "the flag is back, the first ball and its card are gone for the next player");
  expect(blue_at(ball_of(1)), name, "the blue ball waits for its stroke");
  game_players_set(&one);
  golf_board_restart();
  for (int i = 0; i < SETTLE_FRAMES; i++) step();
  expect(white_at(ball_of(0)) && !golf_match_player_to_play(golf_board_match()), name,
    "a game for one follows with the white ball");
}

int main(void) {
  shown_pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *shown_pixels);
  fresh_pixels = calloc((size_t)WIDTH * HEIGHT, sizeof *fresh_pixels);
  if (!shown_pixels || !fresh_pixels || golf_board_start(WIDTH, HEIGHT, NULL)) return 1;
  check_nothing_stays();
  check_edge_shows_no_mark();
  check_no_trail();
  check_next_hole_is_clean();
  check_two_balls();
  check_order(0);
  const int unpainted = start_painted();
  expect(!unpainted, "the painted course", "the art loads");
  if (!unpainted) check_order(1);
  golf_board_stop();
  free(shown_pixels);
  free(fresh_pixels);
  if (failures) return 1;
  printf("golf board: all passed\n");
  return 0;
}

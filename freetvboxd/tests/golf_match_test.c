#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui_golf_match.h"

#define FRAME_LIMIT 200000
#define ROUNDS 6
#define SOFT_NOTCH 8
#define PUSHED_MOST 60.0f

static int failures;
static uint32_t random_state = 20261231;

static void test_one_player_is_the_plain_game(void);
static void test_turns(void);
static void test_last_ball_plays_on(void);
static void test_first_player_of_each_hole(void);
static void test_guard_and_handover(void);
static void test_levels(void);
static void test_aim_of_a_hard_player(void);
static void test_coin(void);
static void test_scores(void);
static void test_state_check(void);
static void test_packed_players(void);
static void test_random_rounds(void);
static void play_random_round(enum game_difficulty first, enum game_difficulty second);
static struct golf_match begin(enum game_difficulty first, enum game_difficulty second);
static enum golf_event step(struct golf_match *match);
static enum golf_event step_until(struct golf_match *match, enum golf_event wanted);
static void hit_softly(struct golf_match *match, float degrees);
static void hole_out(struct golf_match *match);
static int balls_rolling(const struct golf_match *match);
static uint32_t next_random(uint32_t limit);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_one_player_is_the_plain_game();
  test_turns();
  test_last_ball_plays_on();
  test_first_player_of_each_hole();
  test_guard_and_handover();
  test_levels();
  test_aim_of_a_hard_player();
  test_coin();
  test_scores();
  test_state_check();
  test_packed_players();
  test_random_rounds();
  if (failures) {
    printf("golf_match_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("golf_match_test: all passed\n");
  return 0;
}

static void test_one_player_is_the_plain_game(void) {
  const char *test = "one player";
  for (int level = GAME_DIFFICULTY_EASY; level <= GAME_DIFFICULTY_HARD; level++) {
    const struct game_players one = {1, {(enum game_difficulty)level, GAME_DIFFICULTY_HARD}};
    static struct golf_match match;
    static struct golf_game plain;
    game_players_set(&one);
    golf_match_start(&match, &one);
    golf_start(&plain);
    int same = 1;
    int frames = 0;
    for (; frames < FRAME_LIMIT && plain.phase != GOLF_OVER; frames++) {
      if (!next_random(30)) {
        const float degrees = (float)next_random(360);
        golf_aim(&plain, degrees);
        golf_aim(golf_match_game(&match), degrees);
        same &= plain.phase == GOLF_PROGRESS
          ? golf_continue(&plain) == golf_match_continue(&match)
          : golf_hit(&plain) == golf_match_hit(&match);
      }
      same &= golf_advance(&plain, GOLF_FRAME_MS) == golf_match_advance(&match, GOLF_FRAME_MS);
      same &= !memcmp(&plain, &match.games[0], sizeof plain) && !match.turn;
    }
    expect(same && plain.phase == GOLF_OVER && plain.hole == GOLF_HOLES - 1, test,
      "every step of 18 holes equals the game without the turns");
    expect(!golf_match_player_to_play(&match) && !golf_match_waiting_ball(&match) &&
      golf_match_par(&match, 0, 3) == golf_par(3), test, "no turn, no second ball, the same par");
  }
}

static void test_turns(void) {
  const char *test = "turns";
  struct golf_match match = begin(GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_NORMAL);
  expect(golf_match_player_to_play(&match) == 1, test, "Player 1 starts hole 1");
  expect(!golf_match_waiting_ball(&match), test, "a ball that was not hit yet is not on the tee");
  int wanted = 2;
  for (int stroke = 0; stroke < 4; stroke++) {
    hit_softly(&match, 180);
    expect(balls_rolling(&match) == 1, test, "one ball rolls");
    expect(step_until(&match, GOLF_TURN_CHANGED) == GOLF_TURN_CHANGED &&
      golf_match_player_to_play(&match) == wanted, test, "one stroke each");
    wanted = 3 - wanted;
  }
  expect(match.games[0].strokes[0] == 2 && match.games[1].strokes[0] == 2, test,
    "both have two strokes");
  expect(golf_match_waiting_ball(&match) == &match.games[1], test, "the other ball stays there");
}

static void test_last_ball_plays_on(void) {
  const char *test = "last ball";
  struct golf_match match = begin(GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_NORMAL);
  hole_out(&match);
  expect(step_until(&match, GOLF_TURN_CHANGED) == GOLF_TURN_CHANGED &&
    golf_match_player_to_play(&match) == 2, test, "Player 2 plays after Player 1 holes out");
  expect(!golf_match_waiting_ball(&match), test, "the ball in the cup is off the green");
  hit_softly(&match, 180);
  const enum golf_event stopped = step_until(&match, GOLF_TURN_CHANGED);
  expect(stopped != GOLF_TURN_CHANGED && golf_match_player_to_play(&match) == 2 &&
    match.games[1].phase == GOLF_AIMING, test, "Player 2 plays again");
  for (int stroke = 1; stroke < GOLF_STROKE_CAP; stroke++) {
    while (match.games[1].phase == GOLF_ROLLING) step(&match);
    hit_softly(&match, 180);
  }
  expect(step_until(&match, GOLF_CAPPED) == GOLF_CAPPED &&
    match.games[1].strokes[0] == GOLF_STROKE_CAP, test, "8 strokes end the hole");
  expect(step_until(&match, GOLF_PROGRESS_SHOWN) == GOLF_PROGRESS_SHOWN &&
    !golf_match_player_to_play(&match), test, "then the scorecard shows, for both");
}

static void test_first_player_of_each_hole(void) {
  const char *test = "first player";
  struct golf_match match = begin(GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_NORMAL);
  for (int hole = 0; hole < GOLF_MATCH_HOLES; hole++) {
    expect(match.games[0].hole == hole && match.games[1].hole == hole, test, "the same hole");
    expect(golf_match_player_to_play(&match) == 1 + hole % 2, test,
      "Player 1 starts odd holes and Player 2 starts even holes");
    hole_out(&match);
    step_until(&match, GOLF_TURN_CHANGED);
    hole_out(&match);
    if (hole + 1 == GOLF_MATCH_HOLES) break;
    step_until(&match, GOLF_PROGRESS_SHOWN);
    if (hole % 2) golf_match_continue(&match);
    else expect(step_until(&match, GOLF_NEXT_HOLE) == GOLF_NEXT_HOLE, test, "time goes on too");
  }
  expect(step_until(&match, GOLF_ROUND_OVER) == GOLF_ROUND_OVER, test, "9 holes make a round");
  expect(!golf_match_player_to_play(&match) && match.games[0].phase == GOLF_OVER &&
    match.games[1].phase == GOLF_OVER, test, "it is over for both");
}

static void test_guard_and_handover(void) {
  const char *test = "change of turn";
  struct golf_match match = begin(GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_NORMAL);
  hit_softly(&match, 180);
  while (!match.handover_ms) step(&match);
  expect(golf_match_hit(&match) == GOLF_NOTHING && golf_match_player_to_play(&match) == 1, test,
    "nobody hits while the ball rests for a moment");
  step_until(&match, GOLF_TURN_CHANGED);
  expect(!golf_match_takes_aim(&match) && golf_match_hit(&match) == GOLF_NOTHING &&
    !match.games[1].strokes[0], test, "a late second press of Player 1 is not a hit of Player 2");
  for (int ms = 0; ms < GOLF_TURN_GUARD_MS; ms += GOLF_FRAME_MS) step(&match);
  expect(golf_match_hit(&match) == GOLF_HIT && match.games[1].strokes[0] == 1, test,
    "then Player 2 hits");
}

static void test_levels(void) {
  const char *test = "levels";
  struct golf_match match = begin(GAME_DIFFICULTY_HARD, GAME_DIFFICULTY_EASY);
  expect(game_difficulty() == GAME_DIFFICULTY_EASY, test, "the hole follows the easier level");
  for (int hole = 0; hole < GOLF_MATCH_HOLES; hole++) {
    expect(golf_match_par(&match, 0, hole) == golf_hole_at(hole)->par &&
      golf_match_par(&match, 1, hole) == golf_hole_at(hole)->par + 1, test,
      "only Easy has one more stroke of par");
  }
  expect(!golf_match_same_pars(&match), test, "the pars differ");
  struct golf_match_row rows[GOLF_MATCH_ROWS];
  expect(golf_match_rows(&match, rows) == 5 && rows[1].kind == GOLF_ROW_PARS && !rows[1].player &&
    rows[3].kind == GOLF_ROW_PARS && rows[3].player == 1, test, "each player has a row of par");
  match = begin(GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_HARD);
  expect(game_difficulty() == GAME_DIFFICULTY_NORMAL && golf_match_same_pars(&match) &&
    golf_match_rows(&match, rows) == 4, test, "Normal and Hard share one row of par");
  begin(GAME_DIFFICULTY_HARD, GAME_DIFFICULTY_HARD);
  expect(game_difficulty() == GAME_DIFFICULTY_HARD, test, "two on Hard play the hard holes");
}

static void test_aim_of_a_hard_player(void) {
  const char *test = "help with the aim";
  struct golf_match match = begin(GAME_DIFFICULTY_HARD, GAME_DIFFICULTY_EASY);
  hit_softly(&match, 200);
  step_until(&match, GOLF_TURN_CHANGED);
  expect(match.games[0].aim_degrees == 200, test, "the aim of Hard stays where it was");
  while (!golf_match_takes_aim(&match)) step(&match);
  hit_softly(&match, 200);
  step_until(&match, GOLF_TURN_CHANGED);
  expect(match.games[1].aim_degrees != 200, test, "the aim of Easy turns to the way on");
}

static void test_coin(void) {
  const char *test = "coin";
  struct golf_match match = begin(GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_NORMAL);
  int hole = 0;
  while (hole < GOLF_MATCH_HOLES && !golf_has_coin(golf_hole_at(hole))) hole++;
  expect(hole < GOLF_MATCH_HOLES, test, "a hole of the first nine has a coin");
  golf_match_start_hole(&match, hole);
  while (!golf_match_takes_aim(&match)) step(&match);
  struct golf_game *game = golf_match_game(&match);
  const int first = match.turn;
  game->ball_x = golf_hole_at(hole)->coin.x;
  game->ball_y = golf_hole_at(hole)->coin.y;
  hit_softly(&match, 0);
  step(&match);
  expect(game->coins[hole] == GOLF_COIN_MINE && match.games[!first].coins[hole] ==
    GOLF_COIN_THEIRS, test, "one coin goes to one player");
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    match.games[player].holed[hole] = 1;
    match.games[player].strokes[hole] = 1;
  }
  expect(golf_match_has_coin(&match, first, hole) && !golf_match_has_coin(&match, !first, hole),
    test, "and counts for that player only");
}

static void test_scores(void) {
  const char *test = "scores";
  struct golf_match match = begin(GAME_DIFFICULTY_EASY, GAME_DIFFICULTY_NORMAL);
  for (int hole = 0; hole < 3; hole++) {
    match.games[0].strokes[hole] = 4;
    match.games[1].strokes[hole] = 3;
  }
  const int course = golf_hole_at(0)->par + golf_hole_at(1)->par + golf_hole_at(2)->par;
  expect(golf_match_over_par(&match, 0, 3) == 12 - course - 3 &&
    golf_match_over_par(&match, 1, 3) == 9 - course, test, "strokes against the own par");
  char text[32];
  golf_match_describe_leader(&match, 3, text, sizeof text);
  expect(!golf_match_leader(&match, 3) && !strcmp(text, "level scores"), test,
    "the extra stroke of Easy makes this level");
  match.games[0].strokes[1] = 6;
  golf_match_describe_leader(&match, 3, text, sizeof text);
  expect(golf_match_leader(&match, 3) == 2 && !strcmp(text, "Player 2 leads by 2"), test,
    "the fewest strokes over par lead");
  match.games[1].strokes[0] = 8;
  expect(golf_match_leader(&match, 3) == 1, test, "also for Player 1");
  golf_match_describe_over_par(2, text, sizeof text);
  expect(!strcmp(text, "+2"), test, "two over par");
  golf_match_describe_over_par(0, text, sizeof text);
  expect(!strcmp(text, "0"), test, "level par");
}

static void test_state_check(void) {
  const char *test = "state";
  const struct golf_match good = begin(GAME_DIFFICULTY_EASY, GAME_DIFFICULTY_NORMAL);
  expect(golf_match_fits(&good), test, "a new match fits");
  struct golf_match bad = good;
  bad.players = 3;
  expect(!golf_match_fits(&bad), test, "three players do not");
  bad = good;
  bad.turn = 2;
  expect(!golf_match_fits(&bad), test, "a turn of nobody does not");
  bad = good;
  bad.games[1].hole = GOLF_HOLES;
  expect(!golf_match_fits(&bad), test, "a hole past the last does not");
  bad = good;
  bad.games[0].power_ms = GOLF_POWER_MS + 1;
  expect(!golf_match_fits(&bad), test, "too much power does not");
}

static void test_packed_players(void) {
  const char *test = "packed players";
  for (int first = 0; first < GAME_DIFFICULTY_COUNT; first++) {
    const struct game_players one = {1, {(enum game_difficulty)first, GAME_DIFFICULTY_HARD}};
    expect(game_players_pack(&one) == (uint32_t)first &&
      game_players_unpack((uint32_t)first).count == 1 &&
      (int)game_players_unpack((uint32_t)first).levels[0] == first, test,
      "one player is the plain level, as in the released program");
    for (int second = 0; second < GAME_DIFFICULTY_COUNT; second++) {
      const struct game_players two = {2, {(enum game_difficulty)first,
        (enum game_difficulty)second}};
      const struct game_players back = game_players_unpack(game_players_pack(&two));
      expect(back.count == 2 && (int)back.levels[0] == first && (int)back.levels[1] == second, test,
        "two players keep both levels");
    }
  }
  expect(game_players_unpack(77).count == 1 &&
    game_players_unpack(77).levels[0] == GAME_DIFFICULTY_NORMAL, test, "an unknown level is Normal");
  const struct game_players mixed = {2, {GAME_DIFFICULTY_FREE_PLAY, GAME_DIFFICULTY_EASY}};
  expect(game_players_shared_level(&mixed) == GAME_DIFFICULTY_FREE_PLAY, test,
    "Free play is easier than Easy");
}

static void test_random_rounds(void) {
  for (int round = 0; round < ROUNDS; round++) {
    for (int first = GAME_DIFFICULTY_EASY; first <= GAME_DIFFICULTY_HARD; first++) {
      for (int second = GAME_DIFFICULTY_EASY; second <= GAME_DIFFICULTY_HARD; second++) {
        play_random_round((enum game_difficulty)first, (enum game_difficulty)second);
      }
    }
  }
}

static void play_random_round(enum game_difficulty first, enum game_difficulty second) {
  const char *test = "random round";
  struct golf_match match = begin(first, second);
  int one_ball = 1;
  int clocks = 1;
  int in_order = 1;
  int waits_still = 1;
  int on_lane = 1;
  int overs = 0;
  int hitter = 0;
  for (int frame = 0; frame < FRAME_LIMIT && !overs; frame++) {
    const struct golf_game *waiting = golf_match_waiting_ball(&match);
    const struct golf_spot before = waiting
      ? (struct golf_spot){waiting->ball_x, waiting->ball_y} : (struct golf_spot){0, 0};
    const int player = golf_match_player_to_play(&match);
    if (!next_random(25)) {
      golf_aim(golf_match_game(&match), next_random(3) ? 0 : (float)next_random(360));
      if (golf_match_hit(&match) == GOLF_HIT) {
        const int other_on = match.games[!match.turn].phase == GOLF_AIMING;
        in_order &= !other_on || hitter != player;
        hitter = player;
      }
    }
    if (!next_random(200)) golf_match_continue(&match);
    const enum golf_event event = step(&match);
    if (event == GOLF_PROGRESS_SHOWN) hitter = 0;
    overs += event == GOLF_ROUND_OVER;
    one_ball &= balls_rolling(&match) <= 1;
    const struct golf_game *after = golf_match_waiting_ball(&match);
    if (!after) continue;
    clocks &= match.games[0].clock_ms == match.games[1].clock_ms;
    on_lane &= golf_on_lane(after->course, after->ball_x, after->ball_y);
    if (after != waiting) continue;
    waits_still &= hypotf(after->ball_x - before.x, after->ball_y - before.y) < PUSHED_MOST;
  }
  expect(overs == 1, test, "every round ends");
  expect(one_ball, test, "never two balls roll");
  expect(clocks, test, "the obstacles have one clock for both balls");
  expect(in_order, test, "nobody plays two strokes while the other ball waits");
  expect(waits_still && on_lane, test, "a waiting ball stays on the green");
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    for (int hole = 0; hole < GOLF_HOLES; hole++) {
      const int strokes = match.games[player].strokes[hole];
      expect(hole < GOLF_MATCH_HOLES ? strokes >= 1 && strokes <= GOLF_STROKE_CAP : !strokes, test,
        "each player plays each of the 9 holes");
    }
  }
}

static struct golf_match begin(enum game_difficulty first, enum game_difficulty second) {
  const struct game_players players = {2, {first, second}};
  struct golf_match match;
  game_players_set(&players);
  golf_match_start(&match, &players);
  return match;
}

static enum golf_event step(struct golf_match *match) {
  return golf_match_advance(match, GOLF_FRAME_MS);
}

static enum golf_event step_until(struct golf_match *match, enum golf_event wanted) {
  enum golf_event event = GOLF_NOTHING;
  for (int frame = 0; frame < 1500 && event != wanted; frame++) event = step(match);
  return event;
}

static void hit_softly(struct golf_match *match, float degrees) {
  while (!golf_match_takes_aim(match)) step(match);
  struct golf_game *game = golf_match_game(match);
  while (golf_power_notch(game) != SOFT_NOTCH) step(match);
  game->aim_degrees = degrees;
  golf_match_hit(match);
}

static void hole_out(struct golf_match *match) {
  while (!golf_match_takes_aim(match)) step(match);
  struct golf_game *game = golf_match_game(match);
  game->ball_x = game->course->cup.x;
  game->ball_y = game->course->cup.y;
  golf_match_hit(match);
  game->speed_x = 0;
  game->speed_y = 0;
}

static int balls_rolling(const struct golf_match *match) {
  return (match->games[0].phase == GOLF_ROLLING) + (match->games[1].phase == GOLF_ROLLING);
}

static uint32_t next_random(uint32_t limit) {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state % limit;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL golf match: %s: %s\n", test, what);
}

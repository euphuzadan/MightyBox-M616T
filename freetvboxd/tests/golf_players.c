#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "golf_route.h"
#include "ui_game_difficulty.h"
#include "ui_golf_rules.h"

#define FRAME_MS 20
#define AIMS 360
#define ROLL_FRAMES 1500
#define SAMPLES 8
#define ROUNDS 400
#define PLAYERS 3
#define LEVELS 3
#define STROKE_REACH 350.0f
#define WAIT_FRAMES 160
#define NEAR_DEGREES 30.0f
#define FAR_SHARE 0.3f
#define STRAIGHT_SHARE 0.4f
#define LEARNED_MS 60.0f
#define LONGEST_CYCLE 1200
#define REST_STEP 10.0f
#define REST_COLUMNS 101
#define REST_ROWS 61

struct route {
  struct golf_route lane;
  float rest_distance[REST_COLUMNS * REST_ROWS];
};

struct player {
  const char *name;
  float aim_error;
  float time_error_ms;
  int ideas;
};

struct shot {
  float aim;
  int wait;
  int straight;
};

struct finish {
  float strokes;
  int holed;
};

struct tee_table {
  int cycle;
  struct finish *finishes;
};

struct score {
  float aces;
  float strokes;
  float capped;
};

struct result {
  int hole;
  int start_notches;
  int ace_lines;
  int learned_aim;
  float learned;
  struct score scores[PLAYERS];
};

struct rounds {
  const struct route *route;
  const struct tee_table *table;
  int hole;
  const struct player *player;
  struct score *score;
};

struct random {
  uint32_t state;
};

static const struct player players[PLAYERS] = {
  {"child", 6.0f, 130.0f, 4}, {"adult", 2.5f, 70.0f, 12}, {"expert", 0.5f, 40.0f, 24},
};
static const char *const level_names[LEVELS] = {"Easy", "Normal", "Hard"};

static void *measure_hole(void *data);
static void build_route(struct route *route, const struct golf_hole *hole);
static struct tee_table play_from_tee(const struct route *route, int hole);
static void study_table(const struct tee_table *table, int start_aim, struct result *result);
static void *play_rounds_in_thread(void *data);
static struct score play_rounds(const struct route *route, const struct tee_table *table,
  int hole, const struct player *player);
static struct shot choose(const struct route *route, const struct tee_table *table,
  const struct golf_game *game, const struct player *player, struct random *random);
static float expected_strokes(const struct route *route, const struct tee_table *table,
  const struct golf_game *game, struct shot shot, const struct player *player,
  struct random *random);
static struct finish hit_from(const struct route *route, const struct golf_game *game,
  struct shot shot);
static struct finish take(const struct route *route, const struct tee_table *table,
  const struct golf_game *game, struct shot shot);
static struct shot missed(struct shot shot, const struct player *player, struct random *random);
static int roll_out(struct golf_game *game);
static void start_at(struct golf_game *game, int hole);
static int cycle_frames(const struct golf_hole *hole);
static int common_multiple(int a, int b);
static float uniform(struct random *random);
static float normal(struct random *random);

int main(int argc, char **argv) {
  int only_hole = -1;
  int only_level = -1;
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--hole")) only_hole = atoi(argv[i + 1]) - 1;
    if (!strcmp(argv[i], "--level")) only_level = atoi(argv[i + 1]);
  }
  for (int level = 0; level < LEVELS; level++) {
    if (only_level >= 0 && level != only_level) continue;
    game_difficulty_set(level);
    golf_hole_at(0);
    static struct result results[GOLF_HOLES];
    pthread_t threads[GOLF_HOLES];
    for (int hole = 0; hole < GOLF_HOLES; hole++) {
      results[hole] = (struct result){.hole = hole};
      if (only_hole >= 0 && hole != only_hole) continue;
      pthread_create(&threads[hole], NULL, measure_hole, &results[hole]);
    }
    struct score sums[PLAYERS] = {{0, 0, 0}};
    printf("%s: hole, par, start-aim notches, ace lines, learned line %%", level_names[level]);
    for (int i = 0; i < PLAYERS; i++) printf(", %s ace %% strokes limit %%", players[i].name);
    printf("\n");
    for (int hole = 0; hole < GOLF_HOLES; hole++) {
      if (only_hole >= 0 && hole != only_hole) continue;
      pthread_join(threads[hole], NULL);
      const struct result *result = &results[hole];
      printf("%-6s %2d  par %d  start %2d  lines %4d  learned %3.0f (%3d)", level_names[level],
        hole + 1, golf_par(hole), result->start_notches, result->ace_lines, result->learned,
        result->learned_aim);
      for (int i = 0; i < PLAYERS; i++) {
        const struct score *score = &result->scores[i];
        printf("  | %5.1f %4.2f %4.1f", score->aces, score->strokes, score->capped);
        sums[i].aces += score->aces / GOLF_HOLES;
        sums[i].strokes += score->strokes;
        sums[i].capped += score->capped / GOLF_HOLES;
      }
      printf("\n");
      fflush(stdout);
    }
    if (only_hole >= 0) continue;
    printf("%-6s all par %d%36s", level_names[level], golf_par_between(0, GOLF_HOLES), "");
    for (int i = 0; i < PLAYERS; i++) {
      printf("  | %5.1f %4.1f %4.1f", sums[i].aces, sums[i].strokes, sums[i].capped);
    }
    printf("\n");
  }
  return 0;
}

static void *measure_hole(void *data) {
  struct result *result = data;
  struct golf_game game;
  start_at(&game, result->hole);
  static __thread struct route route;
  build_route(&route, game.course);
  struct tee_table table = play_from_tee(&route, result->hole);
  study_table(&table, (int)game.aim_degrees, result);
  pthread_t threads[PLAYERS];
  struct rounds rounds[PLAYERS];
  for (int i = 0; i < PLAYERS; i++) {
    rounds[i] = (struct rounds){&route, &table, result->hole, &players[i], &result->scores[i]};
    pthread_create(&threads[i], NULL, play_rounds_in_thread, &rounds[i]);
  }
  for (int i = 0; i < PLAYERS; i++) pthread_join(threads[i], NULL);
  free(table.finishes);
  return NULL;
}

static void build_route(struct route *route, const struct golf_hole *hole) {
  route->lane.hole = hole;
  golf_route_build(&route->lane);
  for (int i = 0; i < REST_COLUMNS * REST_ROWS; i++) {
    const float x = ((float)(i % REST_COLUMNS) + 0.5f) * REST_STEP;
    const float y = ((float)(i / REST_COLUMNS) + 0.5f) * REST_STEP;
    route->rest_distance[i] = fminf(golf_route_distance(&route->lane, x, y), GOLF_WIDTH);
  }
}

static struct tee_table play_from_tee(const struct route *route, int hole) {
  struct golf_game game;
  start_at(&game, hole);
  struct tee_table table = {cycle_frames(game.course), NULL};
  table.finishes = calloc((size_t)table.cycle * AIMS, sizeof *table.finishes);
  const int still = table.cycle == GOLF_POWER_MS / FRAME_MS;
  for (int frame = 0; frame < table.cycle; frame++) {
    const int same = table.cycle - frame;
    if (still && frame > same) {
      memcpy(&table.finishes[frame * AIMS], &table.finishes[same * AIMS],
        AIMS * sizeof *table.finishes);
      continue;
    }
    for (int aim = 0; aim < AIMS; aim++) {
      table.finishes[frame * AIMS + aim] = hit_from(route, &game, (struct shot){(float)aim, 0,
        1});
    }
    golf_advance(&game, FRAME_MS);
  }
  return table;
}

static void study_table(const struct tee_table *table, int start_aim, struct result *result) {
  int start_seen[GOLF_POWER_NOTCHES + 1] = {0};
  const float spread = LEARNED_MS / FRAME_MS;
  const int reach = (int)(3 * spread);
  for (int aim = 0; aim < AIMS; aim++) {
    float best = 0;
    for (int frame = 0; frame < table->cycle; frame++) {
      if (aim == start_aim && table->finishes[frame * AIMS + aim].holed) {
        const int turn = frame % (GOLF_POWER_MS / FRAME_MS);
        const int half = GOLF_POWER_NOTCHES;
        start_seen[turn <= half ? turn : 2 * half - turn] = 1;
      }
      float holed = 0;
      float weight = 0;
      for (int off = -reach; off <= reach; off++) {
        const float share = expf(-0.5f * (float)(off * off) / (spread * spread));
        const int at = (frame + off + table->cycle) % table->cycle;
        weight += share;
        holed += share * (float)table->finishes[at * AIMS + aim].holed;
      }
      best = fmaxf(best, 100 * holed / weight);
    }
    result->ace_lines += best > 5;
    if (best <= result->learned) continue;
    result->learned = best;
    result->learned_aim = aim;
  }
  for (int i = 0; i <= GOLF_POWER_NOTCHES; i++) result->start_notches += start_seen[i];
}

static void *play_rounds_in_thread(void *data) {
  const struct rounds *rounds = data;
  *rounds->score = play_rounds(rounds->route, rounds->table, rounds->hole, rounds->player);
  return NULL;
}

static struct score play_rounds(const struct route *route, const struct tee_table *table,
  int hole, const struct player *player) {
  struct random random = {977u * (uint32_t)(hole + 1)};
  struct score score = {0, 0, 0};
  struct golf_game tee;
  start_at(&tee, hole);
  for (int round = 0; round < ROUNDS; round++) {
    struct golf_game game = tee;
    const int late = (int)(uniform(&random) * (float)table->cycle);
    for (int frame = 0; frame < late; frame++) golf_advance(&game, FRAME_MS);
    while (game.phase == GOLF_AIMING) {
      const struct tee_table *known = game.strokes[hole] ? NULL : table;
      const struct shot plan = choose(route, known, &game, player, &random);
      const struct shot shot = missed(plan, player, &random);
      for (int frame = 0; frame < shot.wait; frame++) golf_advance(&game, FRAME_MS);
      game.aim_degrees = (float)(((int)lroundf(shot.aim) % AIMS + AIMS) % AIMS);
      golf_hit(&game);
      roll_out(&game);
    }
    score.aces += 100.0f * (float)(game.dropped && game.strokes[hole] == 1) / ROUNDS;
    score.strokes += (float)game.strokes[hole] / ROUNDS;
    score.capped += 100.0f * (float)!game.dropped / ROUNDS;
  }
  return score;
}

static struct shot choose(const struct route *route, const struct tee_table *table,
  const struct golf_game *game, const struct player *player, struct random *random) {
  const struct golf_spot ball = {game->ball_x, game->ball_y};
  const float route_aim = table ? game->aim_degrees : (float)golf_route_aim(game->course, ball);
  struct shot best = {0, 0, 0};
  float least = INFINITY;
  for (int idea = 0; idea < player->ideas; idea++) {
    const int straight = !idea || uniform(random) < STRAIGHT_SHARE;
    const float turn = straight ? 0 : uniform(random) < FAR_SHARE ? uniform(random) * AIMS
      : normal(random) * NEAR_DEGREES;
    const struct shot shot = {route_aim + turn, (int)(uniform(random) * WAIT_FRAMES),
      straight && (!golf_keeps_aim() || !game->strokes[game->hole])};
    const float strokes = expected_strokes(route, table, game, shot, player, random);
    if (strokes >= least) continue;
    least = strokes;
    best = shot;
  }
  return best;
}

static float expected_strokes(const struct route *route, const struct tee_table *table,
  const struct golf_game *game, struct shot shot, const struct player *player,
  struct random *random) {
  float strokes = 0;
  for (int i = 0; i < SAMPLES; i++) {
    strokes += take(route, table, game, missed(shot, player, random)).strokes;
  }
  return strokes / SAMPLES;
}

static struct finish take(const struct route *route, const struct tee_table *table,
  const struct golf_game *game, struct shot shot) {
  if (!table) return hit_from(route, game, shot);
  const int frame = (game->clock_ms / FRAME_MS + shot.wait) % table->cycle;
  const int aim = ((int)lroundf(shot.aim) % AIMS + AIMS) % AIMS;
  return table->finishes[frame * AIMS + aim];
}

static struct finish hit_from(const struct route *route, const struct golf_game *game,
  struct shot shot) {
  struct golf_game played = *game;
  played.power_ms = (played.power_ms + shot.wait * FRAME_MS) % GOLF_POWER_MS;
  played.clock_ms += shot.wait * FRAME_MS;
  played.strokes[played.hole] = GOLF_STROKE_CAP - 1;
  played.aim_degrees = (float)(((int)lroundf(shot.aim) % AIMS + AIMS) % AIMS);
  golf_hit(&played);
  const int holed = roll_out(&played);
  if (holed) return (struct finish){0, 1};
  const int column = (int)(played.ball_x / REST_STEP);
  const int row = (int)(played.ball_y / REST_STEP);
  const float away = route->rest_distance[row * REST_COLUMNS + column];
  return (struct finish){1 + away / STROKE_REACH, 0};
}

static struct shot missed(struct shot shot, const struct player *player, struct random *random) {
  const int late = (int)lroundf(normal(random) * player->time_error_ms / FRAME_MS);
  const float turned = shot.straight ? 0 : normal(random) * player->aim_error;
  return (struct shot){shot.aim + turned, shot.wait + late < 0 ? 0 : shot.wait + late,
    shot.straight};
}

static int roll_out(struct golf_game *game) {
  for (int frame = 0; frame < ROLL_FRAMES && game->phase == GOLF_ROLLING; frame++) {
    golf_advance(game, FRAME_MS);
  }
  return game->phase == GOLF_HOLE_DONE && game->dropped;
}

static void start_at(struct golf_game *game, int hole) {
  golf_start(game);
  game->hole = hole;
  golf_start_hole(game, golf_hole_at(hole));
}

static int cycle_frames(const struct golf_hole *hole) {
  int cycle = GOLF_POWER_MS;
  for (int i = 0; i < golf_blocker_count(hole); i++) {
    cycle = common_multiple(cycle, hole->blockers[i].period_ms);
  }
  if (golf_has_windmill(hole)) {
    cycle = common_multiple(cycle, hole->windmill.period_ms / GOLF_WINDMILL_ARMS);
  }
  cycle /= FRAME_MS;
  return cycle < LONGEST_CYCLE ? cycle : LONGEST_CYCLE;
}

static int common_multiple(int a, int b) {
  int x = a;
  int y = b;
  while (y) {
    const int left = x % y;
    x = y;
    y = left;
  }
  return a / x * b;
}

static float uniform(struct random *random) {
  random->state = random->state * 1664525u + 1013904223u;
  return (float)(random->state >> 8) / 16777216.0f;
}

static float normal(struct random *random) {
  const float reach = sqrtf(-2.0f * logf(1.0f - uniform(random) * 0.999999f));
  return reach * cosf(6.2831853f * uniform(random));
}

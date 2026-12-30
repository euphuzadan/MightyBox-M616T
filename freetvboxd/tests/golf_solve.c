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
#define BEAM 8
#define COARSE_BEAM 4
#define ROLL_FRAMES 1500
#define NOTCH_WAIT_FRAMES 200
#define SAME_SPOT 8.0f
#define REST_SPOTS 50
#define TOLERANCE_DEGREES 3
#define TOLERANCE_NOTCHES 3
#define TOLERANCE_SHARE 0.9f
#define LEVELS 3

struct shot {
  int aim;
  int notch;
};

struct line {
  struct golf_game game;
  struct shot shots[GOLF_STROKE_CAP];
  int count;
  float distance;
};

struct search {
  int aim_step;
  int notch_step;
  int beam;
  int most_strokes;
};

struct hole_result {
  int hole;
  int fairness;
  struct line best;
  int found;
  int tolerance_passed;
  int tolerance_tried;
  int rest_passed;
  int rest_tried;
  int aces;
  int ace_window;
};

static const char *const level_names[LEVELS] = {"Easy", "Normal", "Hard"};

static int solve_level(struct hole_result *results, int level, int only, int fairness);
static int report_hole(const struct hole_result *result, const char *level);
static void *solve_in_thread(void *data);
static void solve_hole(struct hole_result *result);
static int search_line(const struct golf_route *route, const struct line *start, struct search search,
  struct line *found);
static int expand(const struct golf_route *route, const struct line *from, struct search search,
  struct line *children, int *child_count, struct line *holed);
static void keep_child(struct line *children, int *count, int limit, const struct line *child);
static int roll_out(struct golf_game *game);
static void wait_for_notch(struct golf_game *game, int notch);
static void count_aces(struct hole_result *result);
static void check_tolerance(const struct golf_route *route, struct hole_result *result);
static void check_rest_spots(const struct golf_route *route, struct hole_result *result);
static int in_water(const struct golf_hole *hole, float x, float y);
static struct line line_at(int hole, struct golf_spot spot);
static uint32_t next_random(uint32_t *seed);
static void write_shots(FILE *file, const struct hole_result results[LEVELS][GOLF_HOLES]);

int main(int argc, char **argv) {
  const char *path = argc > 1 && argv[1][0] != '-' ? argv[1] : NULL;
  int fairness = 0;
  int only = -1;
  int only_level = -1;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--fairness")) fairness = 1;
    if (!strcmp(argv[i], "--hole") && i + 1 < argc) only = atoi(argv[++i]) - 1;
    if (!strcmp(argv[i], "--level") && i + 1 < argc) only_level = atoi(argv[++i]);
  }
  static struct hole_result results[LEVELS][GOLF_HOLES];
  int failed = 0;
  for (int level = 0; level < LEVELS; level++) {
    if (only_level < 0 || level == only_level) failed += solve_level(results[level], level, only,
      fairness);
  }
  if (path && only < 0 && only_level < 0) {
    FILE *file = fopen(path, "w");
    if (!file) return 1;
    write_shots(file, results);
    fclose(file);
  }
  return failed != 0;
}

static int solve_level(struct hole_result *results, int level, int only, int fairness) {
  game_difficulty_set(level);
  pthread_t threads[GOLF_HOLES];
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    results[hole] = (struct hole_result){.hole = hole, .fairness = fairness};
    if (only >= 0 && hole != only) continue;
    pthread_create(&threads[hole], NULL, solve_in_thread, &results[hole]);
  }
  int failed = 0;
  int total = 0;
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    if (only >= 0 && hole != only) continue;
    pthread_join(threads[hole], NULL);
    total += results[hole].best.count;
    failed += report_hole(&results[hole], level_names[level]);
  }
  printf("%s: strokes %d, par %d\n", level_names[level], total, golf_par_between(0, GOLF_HOLES));
  return failed;
}

static int report_hole(const struct hole_result *result, const char *level) {
  const int par = golf_hole_at(result->hole)->par;
  int failed = !result->found || result->best.count > par + 2 || !result->aces;
  printf("%-6s hole %2d par %d: %s in %d · %d ace shots, widest power window %d", level,
    result->hole + 1, par, result->found ? "holed" : "not holed", result->best.count,
    result->aces, result->ace_window);
  for (int i = 0; i < result->best.count; i++) {
    printf(" (%d, %d)", result->best.shots[i].aim, result->best.shots[i].notch);
  }
  if (result->fairness) {
    printf(" · tolerance %d/%d · rest spots %d/%d", result->tolerance_passed,
      result->tolerance_tried, result->rest_passed, result->rest_tried);
    failed += result->tolerance_passed < TOLERANCE_SHARE * (float)result->tolerance_tried;
    failed += result->rest_passed < result->rest_tried;
  }
  printf("%s\n", failed ? " FAILED" : "");
  return failed;
}

static void *solve_in_thread(void *data) {
  solve_hole(data);
  return NULL;
}

static void solve_hole(struct hole_result *result) {
  static const struct search fine = {1, 1, BEAM, 0};
  struct golf_route route = {.hole = golf_hole_at(result->hole)};
  golf_route_build(&route);
  struct search search = fine;
  search.most_strokes = route.hole->par + 2;
  const struct line start = line_at(result->hole, route.hole->tee);
  result->found = search_line(&route, &start, search, &result->best);
  count_aces(result);
  if (!result->fairness || !result->found) return;
  check_tolerance(&route, result);
  check_rest_spots(&route, result);
}

static int search_line(const struct golf_route *route, const struct line *start, struct search search,
  struct line *found) {
  static __thread struct line beam[BEAM];
  static __thread struct line children[BEAM];
  int count = 1;
  beam[0] = *start;
  *found = *start;
  for (int depth = start->count; depth < search.most_strokes && count; depth++) {
    int child_count = 0;
    int holed_neighbours = -1;
    for (int i = 0; i < count; i++) {
      struct line holed;
      const int neighbours = expand(route, &beam[i], search, children, &child_count, &holed);
      if (neighbours <= holed_neighbours) continue;
      holed_neighbours = neighbours;
      *found = holed;
    }
    if (holed_neighbours >= 0) return 1;
    memcpy(beam, children, sizeof children[0] * (size_t)child_count);
    count = child_count;
  }
  return 0;
}

static int expand(const struct golf_route *route, const struct line *from, struct search search,
  struct line *children, int *child_count, struct line *holed) {
  static __thread unsigned char dropped[GOLF_POWER_NOTCHES + 1][360];
  memset(dropped, 0, sizeof dropped);
  struct shot best_shot = {0, 0};
  int any = 0;
  for (int notch = 1; notch <= GOLF_POWER_NOTCHES; notch += search.notch_step) {
    struct golf_game waited = from->game;
    wait_for_notch(&waited, notch);
    for (int aim = 0; aim < 360; aim += search.aim_step) {
      struct line child = *from;
      child.game = waited;
      child.game.aim_degrees = aim;
      child.shots[child.count++] = (struct shot){aim, notch};
      golf_hit(&child.game);
      const int result = roll_out(&child.game);
      if (result > 0) {
        dropped[notch][aim] = 1;
        any = 1;
        best_shot = (struct shot){aim, notch};
        continue;
      }
      if (result < 0) continue;
      child.distance = golf_route_distance(route, child.game.ball_x, child.game.ball_y);
      keep_child(children, child_count, search.beam, &child);
    }
  }
  if (!any) return -1;
  int most = -1;
  for (int notch = 1; notch <= GOLF_POWER_NOTCHES; notch += search.notch_step) {
    for (int aim = 0; aim < 360; aim += search.aim_step) {
      if (!dropped[notch][aim]) continue;
      int neighbours = 0;
      for (int dn = -1; dn <= 1; dn++) {
        for (int da = -1; da <= 1; da++) {
          const int n = notch + dn * search.notch_step;
          const int a = (aim + da * search.aim_step + 360) % 360;
          if (n >= 1 && n <= GOLF_POWER_NOTCHES) neighbours += dropped[n][a];
        }
      }
      if (neighbours <= most) continue;
      most = neighbours;
      best_shot = (struct shot){aim, notch};
    }
  }
  *holed = *from;
  holed->shots[holed->count++] = best_shot;
  return most;
}

static void keep_child(struct line *children, int *count, int limit, const struct line *child) {
  if (child->distance >= GOLF_ROUTE_FAR) return;
  for (int i = 0; i < *count; i++) {
    const float apart = hypotf(children[i].game.ball_x - child->game.ball_x,
      children[i].game.ball_y - child->game.ball_y);
    if (apart >= SAME_SPOT) continue;
    if (child->distance < children[i].distance) children[i] = *child;
    return;
  }
  int slot = *count;
  if (*count >= limit) {
    slot = 0;
    for (int i = 1; i < *count; i++) {
      if (children[i].distance > children[slot].distance) slot = i;
    }
    if (children[slot].distance <= child->distance) return;
  } else {
    (*count)++;
  }
  children[slot] = *child;
}

static int roll_out(struct golf_game *game) {
  for (int frames = 0; game->phase == GOLF_ROLLING && frames < ROLL_FRAMES; frames++) {
    golf_advance(game, FRAME_MS);
  }
  if (game->phase == GOLF_HOLE_DONE) return game->dropped ? 1 : -1;
  return game->phase == GOLF_AIMING ? 0 : -1;
}

static void wait_for_notch(struct golf_game *game, int notch) {
  for (int frames = 0; golf_power_notch(game) != notch && frames < NOTCH_WAIT_FRAMES; frames++) {
    golf_advance(game, FRAME_MS);
  }
}

static void count_aces(struct hole_result *result) {
  static __thread int run[360];
  memset(run, 0, sizeof run);
  const struct line tee = line_at(result->hole, golf_hole_at(result->hole)->tee);
  for (int notch = 1; notch <= GOLF_POWER_NOTCHES; notch++) {
    struct golf_game waited = tee.game;
    wait_for_notch(&waited, notch);
    for (int aim = 0; aim < 360; aim++) {
      struct golf_game game = waited;
      game.aim_degrees = aim;
      golf_hit(&game);
      const int holed = roll_out(&game) > 0;
      result->aces += holed;
      run[aim] = holed ? run[aim] + 1 : 0;
      if (run[aim] > result->ace_window) result->ace_window = run[aim];
    }
  }
}

static void check_tolerance(const struct golf_route *route, struct hole_result *result) {
  static const struct search coarse = {3, 2, COARSE_BEAM, 0};
  struct search search = coarse;
  search.most_strokes = route->hole->par + 2;
  const struct shot first = result->best.shots[0];
  for (int da = -TOLERANCE_DEGREES; da <= TOLERANCE_DEGREES; da++) {
    for (int dn = -TOLERANCE_NOTCHES; dn <= TOLERANCE_NOTCHES; dn++) {
      const int notch = first.notch + dn;
      if (notch < 1 || notch > GOLF_POWER_NOTCHES) continue;
      struct line line = line_at(result->hole, route->hole->tee);
      wait_for_notch(&line.game, notch);
      line.game.aim_degrees = (first.aim + da + 360) % 360;
      line.shots[line.count++] = (struct shot){line.game.aim_degrees, notch};
      golf_hit(&line.game);
      const int rolled = roll_out(&line.game);
      struct line found;
      result->tolerance_tried++;
      result->tolerance_passed += rolled > 0 || (rolled == 0 && search_line(route, &line, search,
        &found));
    }
  }
}

static void check_rest_spots(const struct golf_route *route, struct hole_result *result) {
  static const struct search coarse = {3, 2, COARSE_BEAM, GOLF_STROKE_CAP};
  uint32_t seed = 977u + (uint32_t)result->hole;
  while (result->rest_tried < REST_SPOTS) {
    const float x = (float)(next_random(&seed) % 1000);
    const float y = (float)(next_random(&seed) % 600);
    if (!golf_on_lane(route->hole, x, y) || in_water(route->hole, x, y)) continue;
    if (golf_route_distance(route, x, y) >= GOLF_ROUTE_FAR) continue;
    const struct line start = line_at(result->hole, (struct golf_spot){x, y});
    struct line found;
    result->rest_tried++;
    const int passed = search_line(route, &start, coarse, &found);
    result->rest_passed += passed;
    if (!passed) fprintf(stderr, "hole %d: no route from %.0f, %.0f\n", result->hole + 1, x, y);
  }
}

static int in_water(const struct golf_hole *hole, float x, float y) {
  for (int i = 0; i < golf_water_count(hole); i++) {
    const struct golf_zone *zone = &hole->water[i];
    const int inside = x >= zone->x && x <= zone->x + zone->width && y >= zone->y &&
      y <= zone->y + zone->height;
    if (inside) return 1;
  }
  return 0;
}

static struct line line_at(int hole, struct golf_spot spot) {
  struct line line;
  memset(&line, 0, sizeof line);
  golf_start(&line.game);
  line.game.hole = hole;
  golf_start_hole(&line.game, golf_hole_at(hole));
  line.game.ball_x = spot.x;
  line.game.ball_y = spot.y;
  return line;
}

static uint32_t next_random(uint32_t *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed >> 8;
}

static void write_shots(FILE *file, const struct hole_result results[LEVELS][GOLF_HOLES]) {
  fprintf(file, "#ifndef FREETVBOX_GOLF_SHOTS_H\n#define FREETVBOX_GOLF_SHOTS_H\n\n");
  fprintf(file, "#include \"ui_golf_rules.h\"\n\n#define GOLF_SHOT_LEVELS %d\n", LEVELS);
  fprintf(file, "#define golf_course_shots golf_level_shots[1]\n\n");
  fprintf(file, "struct golf_shot {\n  int aim;\n  int notch;\n};\n\n");
  fprintf(file, "static const struct golf_shot\n"
    "  golf_level_shots[GOLF_SHOT_LEVELS][GOLF_HOLES][GOLF_STROKE_CAP] = {\n");
  for (int level = 0; level < LEVELS; level++) {
    fprintf(file, "  {\n");
    for (int hole = 0; hole < GOLF_HOLES; hole++) {
      const struct line *best = &results[level][hole].best;
      fprintf(file, "    {");
      for (int i = 0; i < best->count; i++) {
        fprintf(file, "%s{%d, %d}", i ? ", " : "", best->shots[i].aim, best->shots[i].notch);
      }
      fprintf(file, "},\n");
    }
    fprintf(file, "  },\n");
  }
  fprintf(file, "};\n\n#endif\n");
}

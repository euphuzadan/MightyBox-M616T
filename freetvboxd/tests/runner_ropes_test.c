#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "ui_game_difficulty.h"
#include "ui_runner_rules.h"

#define FRAME_MS 20
#define STEP_MS 4
#define WORKERS 8
#define COURSES 60
#define COURSE_METRES 7000
#define COURSE_LIMIT_MS 1200000
#define LATE_STEP_MS 60
#define LEAST_WINDOW_MS 225
#define LOSS (RUNNER_LIFE_LOST | RUNNER_SHIELD_BROKEN)
#define ROPE_PHRASES 10
#define LEAP_PHRASES 3
#define FIRST_LEAP_PHRASE (ROPE_PHRASES - LEAP_PHRASES)
#define LEAP_CHIPS 4
#define LEAP_PLANNED_MS 100
#define LEAP_AIM_MS 60
#define MASH_MS 40
#define MOST_LEAPS_IN_ROW 2
#define LEVELS 3
#define LOOK_AHEAD_FRAMES 12
#define AIM_GROUND_MS 120
#define AIM_AIR_MS 140
#define IGNORE_MS 600
#define SLIP_ONE_IN 50
#define SLIP_MS 300
#define TRIES_EXTRAS_IN_TEN 8
#define HELD_KEY_MS 110
#define LONGEST_HANG_MS 4000
#define LEAST_HANG_MS 4000
#define FAIR_HANG_MS 7000
#define FASTEST_TAP_MS 90
#define SLOWEST_TAP_MS 250
#define FULL_TURN 6.2831853f

enum set_piece {
  OLD_ROPE, HIGH_OVER_GROUND, HIGH_OVER_LEDGE, HIGH_OVER_CHASM, PAIR_OVER_GROUND, PAIR_OVER_CHASM,
  THREE_OVER_CHASM, HIGH_THEN_NEXT, LEAP_OVER_GROUND, LEAP_OVER_CHASM, LEAP_THEN_NEXT, SET_PIECES
};

enum skill { PRACTISED, AVERAGE, BEGINNER, SKILLS };

struct tally {
  int met;
  int passed;
  int low_road;
  int lost;
  int first_metres;
};

struct course_result {
  struct tally pieces[SET_PIECES];
  int lost;
  int metres;
  int leaps;
  int leaps_in_row;
  int short_trails;
};

struct watch {
  int active;
  enum set_piece piece;
  int ropes;
  int caught;
};

struct human {
  uint32_t random;
  float spread_ms;
  int plan_ms;
  int ignore_ms;
  int rest_ms;
};

static const char *const level_names[LEVELS] = {"Easy", "Normal", "Hard"};
static const char *const piece_names[SET_PIECES] = {"rope (as before)", "high rope, ground below",
  "high rope, ledge below", "high rope, wide gap", "two ropes, ground below",
  "two ropes, wide gap", "three ropes, wide gap", "high rope then rope",
  "jump to rope, ground below", "jump to rope, wide gap", "jump to rope, then rope"};
static const char *const skill_names[SKILLS] = {"practised", "average", "beginner"};
static const float skill_spread_ms[SKILLS] = {30, 60, 120};

static int failures;
static int job_level;
static int job_skill;
static int job_metres;

static void test_single_jump_misses(void);
static void test_every_release_timing(void);
static void test_route_exists(int courses, int metres);
static void test_easy_needs_no_new_rope(void);
static void test_leap_needs_a_jump(void);
static void test_leap_timing(void);
static void test_press_on_leap_rope(void);
static void test_kept_press(void);
static void test_longest_hang(void);
static void test_flyers_beside_a_hang(void);
static void test_due_press_near_the_ground(void);
static int high_rope_waits(const struct runner_game *game);
static void test_respawn_beside_ropes(void);
static int ropes_torn(const struct runner_game *before, const struct runner_game *after);
static int loses_with_cues(struct runner_game game);
static void test_one_jump_after_each_release(void);
static void test_leap_courses(int courses);
static void watch_course(int index, void *results);
static void start_leap(struct runner_game *game, int offset, int metres);
static void catch_first_rope(struct runner_game *game, int phrase, int metres);
static unsigned hang_until_release(struct runner_game *game);
static unsigned fly_on(struct runner_game *game);
static int catches_without_a_press(struct runner_game game);
static int air_jumps_when_mashed(struct runner_game game);
static void test_fast_taps(void);
static int tapped_past_ropes(struct runner_game game, int gap_ms);
static int second_tap_misses(struct runner_game game, int gap_ms);
static void test_held_button(void);
static void test_rope_swings_on(void);
static void report_people(int courses);
static void test_ledge_jumps(void);
static void single_jumps(int index, void *results);
static void follow_cues(int index, void *results);
static void play_person(int index, void *results);
static void run_apart(int count, void (*job)(int index, void *results), void *results);
static void *shared(size_t bytes);
static int due(const struct runner_game *game);
static void watch_ropes(struct watch *watch, const struct runner_game *game, unsigned events,
  struct course_result *result);
static enum set_piece piece_ahead(const struct runner_game *game);
static int ropes_hung(const struct runner_game *game);
static int ledge_below(const struct runner_game *game);
static void end_watch(struct watch *watch, int *count);
static void plan_press(struct human *human, const struct runner_game *game);
static float spread(struct human *human);
static uint32_t roll(struct human *human);
static int rope_phrase(int offset);
static void expect(int condition, const char *name);

int main(int argc, char **argv) {
  if (argc > 2) {
    test_route_exists(atoi(argv[1]), atoi(argv[2]));
    return failures != 0;
  }
  if (argc > 1) {
    report_people(atoi(argv[1]));
    return 0;
  }
  test_single_jump_misses();
  test_ledge_jumps();
  test_every_release_timing();
  test_route_exists(COURSES, COURSE_METRES);
  test_easy_needs_no_new_rope();
  test_leap_needs_a_jump();
  test_leap_timing();
  test_press_on_leap_rope();
  test_kept_press();
  test_longest_hang();
  test_flyers_beside_a_hang();
  test_due_press_near_the_ground();
  test_respawn_beside_ropes();
  test_one_jump_after_each_release();
  test_leap_courses(COURSES);
  test_fast_taps();
  test_held_button();
  test_rope_swings_on();
  report_people(COURSES);
  printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures != 0;
}

static void test_single_jump_misses(void) {
  const int metres = 14;
  const int count = LEVELS * ROPE_PHRASES * metres;
  int *results = shared(sizeof *results * 2 * (size_t)count);
  run_apart(count, single_jumps, results);
  int tried = 0;
  int caught = 0;
  for (int i = 0; i < count; i++) {
    tried += results[2 * i];
    caught += results[2 * i + 1];
  }
  munmap(results, sizeof *results * 2 * (size_t)count);
  printf("runner ropes: %d single jumps at a high rope, %d catches\n", tried, caught);
  expect(tried > 1000 && !caught, "no single jump from the ground reaches a high rope");
}

static void single_jumps(int index, void *results) {
  int *found = &((int *)results)[2 * index];
  const int thousands = index % 14;
  const int phrase = rope_phrase(index / 14 % ROPE_PHRASES);
  game_difficulty_set(index / 14 / ROPE_PHRASES);
  struct runner_game game;
  runner_start_phrases(&game, 5, thousands * 1000 + 100, phrase, 0);
  if (game.ropes[0].kind != RUNNER_HIGH_ROPE) return;
  while (game.ropes[0].back > 0 && game.grounded) {
    struct runner_game jumped = game;
    runner_press(&jumped);
    found[0]++;
    for (int ms = 0; ms < 1500; ms += STEP_MS) {
      const unsigned events = runner_advance(&jumped, STEP_MS);
      found[1] += (events & RUNNER_CATCH) && jumped.ropes[0].held;
      if (events & (RUNNER_CATCH | RUNNER_LAND | LOSS)) break;
    }
    if (runner_advance(&game, STEP_MS) & LOSS) break;
  }
}

static void test_ledge_jumps(void) {
  struct runner_game game;
  runner_start_phrases(&game, 5, 4100, rope_phrase(2), 0);
  while (!runner_press_due(&game)) runner_advance(&game, STEP_MS);
  runner_press(&game);
  while (!game.grounded) runner_advance(&game, STEP_MS);
  int tried = 0;
  int caught = 0;
  while (game.grounded && game.height == RUNNER_LEDGE_LOW) {
    struct runner_game jumped = game;
    runner_press(&jumped);
    unsigned events = 0;
    for (int ms = 0; ms < 1500 && !(events & (RUNNER_CATCH | RUNNER_LAND | LOSS)); ms += STEP_MS) {
      events |= runner_advance(&jumped, STEP_MS);
    }
    tried++;
    caught += (events & RUNNER_CATCH) != 0;
    if (runner_advance(&game, STEP_MS) & LOSS) break;
  }
  printf("runner ropes: %d of %d single jumps from the ledge below reach the high rope\n", caught,
    tried);
}

static void test_every_release_timing(void) {
  int narrowest_link = 9999;
  int narrowest_air = 9999;
  int narrowest_leap = 9999;
  int short_hangs = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      for (int metres = 600; metres <= 14000; metres += 1340) {
        struct runner_game game;
        runner_start_phrases(&game, 9, metres, rope_phrase(offset), 0);
        int was_due = 0;
        int wait_ms = -1;
        for (int ms = 0; ms < 9000; ms += STEP_MS) {
          const int now = due(&game);
          if (now && !was_due) {
            struct runner_game copy = game;
            int open_ms = 0;
            while (due(&copy) && open_ms < 1000) {
              runner_advance(&copy, STEP_MS);
              open_ms += STEP_MS;
            }
            const int hanging = runner_rope_held(&game) != NULL;
            const int leaping = game.ropes[0].leap && game.ropes[0].spent && !game.ropes[1].spent;
            if (leaping && open_ms < narrowest_leap) narrowest_leap = open_ms;
            if (hanging && open_ms < narrowest_link) narrowest_link = open_ms;
            if (!hanging && !game.grounded && game.ropes[0].kind == RUNNER_HIGH_ROPE &&
              open_ms < narrowest_air) narrowest_air = open_ms;
            wait_ms = open_ms / 2;
          }
          was_due = now;
          if (wait_ms >= 0 && (wait_ms -= STEP_MS) < 0) {
            runner_press(&game);
            was_due = 0;
          }
          if (runner_advance(&game, STEP_MS) & LOSS) {
            short_hangs++;
            break;
          }
          if (!game.ropes[0].shown) break;
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  printf("runner ropes: narrowest second jump %d ms, release %d ms, jump after a release %d ms\n",
    narrowest_air, narrowest_link, narrowest_leap);
  expect(!short_hangs, "a press in the middle of each window passes every new rope phrase");
  expect(narrowest_air >= LEAST_WINDOW_MS, "the second jump to a high rope has 225 ms or more");
  expect(narrowest_link >= LEAST_WINDOW_MS, "the release to the next rope has 225 ms or more");
  expect(narrowest_leap >= LEAST_WINDOW_MS && narrowest_leap < 9999,
    "the jump after a release has 225 ms or more");
}

static void test_route_exists(int courses, int metres) {
  job_metres = metres;
  struct course_result *results = shared(sizeof *results * (size_t)courses);
  for (job_level = 0; job_level < LEVELS; job_level++) {
    for (job_skill = 0; job_skill < SKILLS; job_skill++) {
      memset(results, 0, sizeof *results * (size_t)courses);
      run_apart(courses, follow_cues, results);
      int lost = 0;
      int short_runs = 0;
      for (int i = 0; i < courses; i++) {
        lost += results[i].lost;
        short_runs += results[i].metres < metres;
      }
      char name[96];
      snprintf(name, sizeof name, "%s: a player who presses %d ms into each cue never falls",
        level_names[job_level], job_skill * LATE_STEP_MS);
      expect(!lost && !short_runs, name);
    }
  }
  munmap(results, sizeof *results * (size_t)courses);
}

static void test_easy_needs_no_new_rope(void) {
  game_difficulty_set(GAME_DIFFICULTY_EASY);
  int needed = 0;
  for (uint32_t seed = 1; seed <= COURSES; seed++) {
    struct runner_game game;
    runner_start(&game, seed);
    runner_press(&game);
    while (game.metres < COURSE_METRES && !game.over) {
      if (runner_press_due(&game)) runner_press(&game);
      runner_advance(&game, FRAME_MS);
      for (int i = 0; i < RUNNER_ROPES; i++) {
        needed += game.ropes[i].shown && game.ropes[i].needed;
      }
      game.lives = RUNNER_MOST_LIVES;
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(!needed, "Easy never makes a high rope or a second rope the only way");
}

static void test_leap_needs_a_jump(void) {
  int caught = 0;
  int lost_over_ground = 0;
  int passed_over_chasm = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < LEAP_PHRASES; offset++) {
      for (int metres = 1100; metres <= 14000; metres += 1290) {
        struct runner_game game;
        start_leap(&game, offset, metres);
        hang_until_release(&game);
        const unsigned events = fly_on(&game);
        caught += (events & RUNNER_CATCH) != 0;
        if (offset == 0) lost_over_ground += (events & LOSS) != 0;
        else passed_over_chasm += !(events & LOSS);
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(!caught, "no flight without a jump reaches the rope after a wide gap");
  expect(!lost_over_ground, "a missed second rope over the ground costs nothing");
  expect(!passed_over_chasm, "a missed second rope over a chasm falls as at other gaps");
}

static void test_leap_timing(void) {
  int missed = 0;
  int lost_over_ground = 0;
  int poor_trails = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < LEAP_PHRASES; offset++) {
      for (int metres = 1100; metres <= 14000; metres += 1290) {
        struct runner_game game;
        start_leap(&game, offset, metres);
        hang_until_release(&game);
        for (int late_ms = 0; !game.grounded && late_ms < IGNORE_MS; late_ms += STEP_MS) {
          struct runner_game jumped = game;
          runner_press(&jumped);
          const int landing_soon = jumped.buffer_ms > 0;
          const unsigned events = fly_on(&jumped);
          missed += late_ms <= LEAST_WINDOW_MS && !(events & RUNNER_CATCH);
          lost_over_ground += offset == 0 && !landing_soon && (events & LOSS);
          const int aimed = abs(late_ms - LEAP_PLANNED_MS) <= LEAP_AIM_MS;
          poor_trails += aimed && jumped.chips < LEAP_CHIPS;
          if (runner_advance(&game, STEP_MS) & LOSS) break;
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(!missed, "a jump up to 225 ms after the release always reaches the next rope");
  expect(!lost_over_ground, "a jump at any time over the ground costs nothing");
  expect(!poor_trails, "a jump within 60 ms of the drawn arc takes each coin of the arc");
}

static void test_press_on_leap_rope(void) {
  int early_releases = 0;
  int wrong_jumps = 0;
  int tried = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    struct runner_game game;
    start_leap(&game, 1, 3000);
    for (int ms = 0; game.ropes[0].held && ms < LONGEST_HANG_MS; ms += STEP_MS) {
      struct runner_game pressed = game;
      const int past_lowest = pressed.ropes[0].phase >= RUNNER_ROPE_HOLD;
      early_releases += runner_press(&pressed) != 0 || !pressed.ropes[0].held;
      const unsigned events = hang_until_release(&pressed);
      const int jumped = (events & RUNNER_AIR_JUMP) != 0;
      wrong_jumps += jumped != past_lowest;
      if (jumped) wrong_jumps += !(fly_on(&pressed) & RUNNER_CATCH);
      tried++;
      runner_advance(&game, STEP_MS);
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(tried > 100 && !early_releases, "OK never cuts the swing before a wide gap short");
  expect(!wrong_jumps, "OK after the lowest point jumps at the release and reaches the next rope");
}

static void test_kept_press(void) {
  int missed = 0;
  int tried = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < FIRST_LEAP_PHRASE; offset++) {
      for (int metres = 1100; metres <= 14000; metres += 2580) {
        struct runner_game game;
        catch_first_rope(&game, rope_phrase(offset), metres);
        if (!game.ropes[0].linked) continue;
        for (; game.ropes[0].phase < RUNNER_ROPE_LATEST; runner_advance(&game, STEP_MS)) {
          if (!game.ropes[0].held) break;
          if (game.ropes[0].phase < RUNNER_ROPE_HOLD) continue;
          struct runner_game pressed = game;
          runner_press(&pressed);
          hang_until_release(&pressed);
          missed += pressed.ropes[0].held || !(fly_on(&pressed) & RUNNER_CATCH);
          tried++;
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(tried > 1000 && !missed,
    "one OK at any time after the lowest point of a swing takes the runner to the next rope");
}

static void test_longest_hang(void) {
  int longest_ms = 0;
  int missed = 0;
  int tried = 0;
  for (int level = GAME_DIFFICULTY_NORMAL; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      for (int metres = 1100; metres <= 14000; metres += 2580) {
        struct runner_game game;
        catch_first_rope(&game, rope_phrase(offset), metres);
        if (!runner_rope_swings_on(&game.ropes[0])) continue;
        int hanging_ms = 0;
        for (; game.ropes[0].held && hanging_ms < 2 * FAIR_HANG_MS; hanging_ms += STEP_MS) {
          runner_advance(&game, STEP_MS);
        }
        if (hanging_ms > longest_ms) longest_ms = hanging_ms;
        missed += !(fly_on(&game) & RUNNER_CATCH);
        tried++;
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  printf("runner ropes: the longest hang without a press is %d ms\n", longest_ms);
  expect(tried > 0 && longest_ms > LEAST_HANG_MS && longest_ms < FAIR_HANG_MS && !missed,
    "with no press the runner lets go on the fourth swing and reaches the next rope");
}

static void test_flyers_beside_a_hang(void) {
  int hurt = 0;
  int tried = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      struct runner_game game;
      catch_first_rope(&game, rope_phrase(offset), 5000);
      for (int ms = 0; game.ropes[0].held && ms < LONGEST_HANG_MS; ms += STEP_MS) {
        struct runner_game met = game;
        met.flyers[0] = (struct runner_flyer){RUNNER_X, RUNNER_HIGH_FLYER, 1, 0};
        met.height = RUNNER_BAR_LOW;
        const unsigned events = runner_advance(&met, STEP_MS);
        hurt += (events & (LOSS | RUNNER_BOUNCE)) != 0;
        tried += runner_flyer_height(&met, &met.flyers[0]) + RUNNER_FLYER_SIZE > met.height;
        runner_advance(&game, STEP_MS);
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(tried > 100 && !hurt, "a flyer passes a runner on a rope without harm");
}

static void test_due_press_near_the_ground(void) {
  int refused = 0;
  int tried = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      for (int metres = 1100; metres <= 14000; metres += 1290) {
        struct runner_game game;
        runner_start_phrases(&game, 9, metres, rope_phrase(offset), 0);
        int due_ms = 0;
        for (int ms = 0; ms < 6000; ms += STEP_MS) {
          const int in_air = !game.grounded && !game.coyote_ms && !runner_rope_held(&game);
          if (in_air && !game.air_jumped && high_rope_waits(&game) && due(&game)) {
            struct runner_game pressed = game;
            refused += runner_press(&pressed) != RUNNER_AIR_JUMP;
            refused += !(fly_on(&pressed) & RUNNER_CATCH);
            tried++;
          }
          due_ms = !in_air && due(&game) ? due_ms + STEP_MS : 0;
          if (due_ms > AIM_GROUND_MS) runner_press(&game);
          if (runner_advance(&game, STEP_MS) & LOSS) break;
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(tried > 1000 && !refused, "a due jump to a rope works also just above the ground");
}

static int high_rope_waits(const struct runner_game *game) {
  for (int i = 0; i < RUNNER_ROPES; i++) {
    const struct runner_rope *rope = &game->ropes[i];
    if (rope->shown && !rope->spent) return rope->kind == RUNNER_HIGH_ROPE;
  }
  return 0;
}

static void test_respawn_beside_ropes(void) {
  int torn = 0;
  int lost = 0;
  int tried = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      struct runner_game game;
      runner_start_phrases(&game, 9, 5000, rope_phrase(offset), 0);
      int due_ms = 0;
      for (int ms = 0; ms < 6000 && game.ropes[0].shown; ms += FRAME_MS) {
        struct runner_game fallen = game;
        fallen.respawn_ms = RUNNER_RESPAWN_MS;
        while (fallen.respawn_ms) runner_advance(&fallen, FRAME_MS);
        torn += ropes_torn(&game, &fallen);
        lost += loses_with_cues(fallen);
        tried++;
        due_ms = due(&game) ? due_ms + FRAME_MS : 0;
        if (due_ms > AIM_GROUND_MS) runner_press(&game);
        runner_advance(&game, FRAME_MS);
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  expect(tried > 1000 && !torn, "a respawn takes away a set of ropes as a whole or not at all");
  expect(!lost, "after a respawn beside ropes the runner can play on");
}

static int ropes_torn(const struct runner_game *before, const struct runner_game *after) {
  int kept = 0;
  int gone = 0;
  for (int i = 0; i < ropes_hung(before); i++) {
    if (before->ropes[i].spent || !before->ropes[i].shown) continue;
    if (after->ropes[i].shown) kept++;
    else gone++;
  }
  const int in_reach = kept && after->ropes[0].x - 2 * RUNNER_ROPE_LENGTH < RUNNER_X;
  return (kept && gone) || in_reach || runner_rope_held(after) != NULL;
}

static int loses_with_cues(struct runner_game game) {
  game.blinking_ms = 0;
  for (int ms = 0; ms < 5000; ms += FRAME_MS) {
    if (runner_press_due(&game)) runner_press(&game);
    if (runner_advance(&game, FRAME_MS) & LOSS) return 1;
  }
  return 0;
}

static void test_one_jump_after_each_release(void) {
  int releases = 0;
  int wrong = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      for (int by_hand = 0; by_hand < 2; by_hand++) {
        struct runner_game game;
        runner_start_phrases(&game, 9, 5000, rope_phrase(offset), 0);
        int due_ms = 0;
        for (int ms = 0; ms < 6000; ms += STEP_MS) {
          const struct runner_rope *held = runner_rope_held(&game);
          const int cut_short = by_hand && held && held->phase > 0.7f;
          due_ms = due(&game) ? due_ms + STEP_MS : 0;
          unsigned events = 0;
          if (cut_short || due_ms > AIM_GROUND_MS) events |= runner_press(&game);
          events |= runner_advance(&game, STEP_MS);
          if (events & LOSS) break;
          if (!(events & RUNNER_LET_GO) || game.air_jumped) continue;
          releases++;
          const int jumps = air_jumps_when_mashed(game);
          wrong += jumps > 1 || (!jumps && !catches_without_a_press(game));
          struct runner_game alone = game;
          for (int i = 0; i < RUNNER_ROPES; i++) alone.ropes[i].shown = 0;
          wrong += air_jumps_when_mashed(alone) != 1;
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  printf("runner ropes: %d releases checked for the jump in the air\n", releases);
  expect(releases > 60 && !wrong, 
    "each release gives one jump in the air, kept while the flight reaches the next rope");
}

static int catches_without_a_press(struct runner_game game) {
  return (fly_on(&game) & RUNNER_CATCH) != 0;
}

static int air_jumps_when_mashed(struct runner_game game) {
  int jumps = 0;
  for (int ms = 0; ms < 2000; ms += STEP_MS) {
    unsigned events = ms % MASH_MS ? 0 : runner_press(&game);
    jumps += (events & RUNNER_AIR_JUMP) != 0;
    events |= runner_advance(&game, STEP_MS);
    if (events & (RUNNER_CATCH | RUNNER_LAND | LOSS)) break;
  }
  return jumps;
}

static void test_leap_courses(int courses) {
  struct course_result *results = shared(sizeof *results * (size_t)courses);
  float leaps[LEVELS];
  int longest = 0;
  int short_trails = 0;
  for (job_level = 0; job_level < LEVELS; job_level++) {
    memset(results, 0, sizeof *results * (size_t)courses);
    run_apart(courses, watch_course, results);
    int total = 0;
    for (int i = 0; i < courses; i++) {
      total += results[i].leaps;
      short_trails += results[i].short_trails;
      if (results[i].leaps_in_row > longest) longest = results[i].leaps_in_row;
    }
    leaps[job_level] = (float)total / (float)courses;
  }
  munmap(results, sizeof *results * (size_t)courses);
  printf("runner ropes: jumps between ropes in %d m: Easy %.1f, Normal %.1f, Hard %.1f\n",
    COURSE_METRES, leaps[0], leaps[1], leaps[2]);
  expect(leaps[0] > 0.3f && leaps[0] < 2, "a jump between ropes is rare on Easy");
  expect(leaps[1] > leaps[0] && leaps[2] > leaps[1], "it comes more often on Normal and on Hard");
  expect(longest == MOST_LEAPS_IN_ROW, "it never comes three times in a row");
  expect(!short_trails, "each of them shows its whole arc of coins");
}

static void watch_course(int index, void *results) {
  struct course_result *result = &((struct course_result *)results)[index];
  game_difficulty_set(job_level);
  struct runner_game game;
  runner_start(&game, (uint32_t)index * 7919 + 1);
  runner_press(&game);
  int in_row = 0;
  int chips_at_release = 0;
  int was_shown = 0;
  for (int ms = 0; ms < COURSE_LIMIT_MS && game.metres < COURSE_METRES; ms += FRAME_MS) {
    unsigned events = due(&game) ? runner_press(&game) : 0;
    const int shown = game.ropes[0].shown && !game.ropes[0].spent;
    if (shown && !was_shown) {
      in_row = game.ropes[0].leap ? in_row + 1 : 0;
      result->leaps += game.ropes[0].leap;
      if (in_row > result->leaps_in_row) result->leaps_in_row = in_row;
    }
    was_shown = shown;
    events |= runner_advance(&game, FRAME_MS);
    const int leaping = game.ropes[0].leap && game.ropes[0].spent;
    if (leaping && events & RUNNER_LET_GO && !game.ropes[1].spent) chips_at_release = game.chips;
    if (leaping && events & RUNNER_CATCH && game.ropes[1].held) {
      result->short_trails += game.chips - chips_at_release < LEAP_CHIPS;
    }
    game.lives = RUNNER_MOST_LIVES;
  }
}

static void start_leap(struct runner_game *game, int offset, int metres) {
  catch_first_rope(game, rope_phrase(FIRST_LEAP_PHRASE + offset), metres);
}

static void catch_first_rope(struct runner_game *game, int phrase, int metres) {
  runner_start_phrases(game, 9, metres, phrase, 0);
  int due_ms = 0;
  while (!game->ropes[0].held && !game->over) {
    due_ms = due(game) ? due_ms + STEP_MS : 0;
    if (due_ms > AIM_GROUND_MS) runner_press(game);
    runner_advance(game, STEP_MS);
  }
}

static unsigned hang_until_release(struct runner_game *game) {
  unsigned events = 0;
  for (int ms = 0; game->ropes[0].held && ms < LONGEST_HANG_MS; ms += STEP_MS) {
    events |= runner_advance(game, STEP_MS);
  }
  game->chips = 0;
  return events;
}

static unsigned fly_on(struct runner_game *game) {
  unsigned events = 0;
  for (int ms = 0; ms < LONGEST_HANG_MS && !(events & (RUNNER_CATCH | RUNNER_LAND | LOSS));
    ms += STEP_MS) {
    events |= runner_advance(game, STEP_MS);
  }
  return events;
}

static void test_fast_taps(void) {
  int missed[2] = {0, 0};
  int tried = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      for (int metres = 1100; metres <= 14000; metres += 2580) {
        struct runner_game game;
        catch_first_rope(&game, rope_phrase(offset), metres);
        if (!game.ropes[0].linked) continue;
        for (int gap_ms = FASTEST_TAP_MS; gap_ms <= SLOWEST_TAP_MS; gap_ms += 10) {
          struct runner_game waiting = game;
          for (int wait_ms = 0; wait_ms < gap_ms; wait_ms += 2 * FRAME_MS) {
            missed[0] += !tapped_past_ropes(waiting, gap_ms);
            runner_advance(&waiting, 2 * FRAME_MS);
            tried++;
          }
          if (game.ropes[0].kind != RUNNER_ROPE) continue;
          struct runner_game before;
          runner_start_phrases(&before, 9, metres, rope_phrase(offset), 0);
          missed[1] += second_tap_misses(before, gap_ms);
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  printf("runner ropes: %d runs with taps every %d to %d ms, %d misses\n", tried, FASTEST_TAP_MS,
    SLOWEST_TAP_MS, missed[0]);
  expect(tried > 1000 && !missed[0], "fast taps from the first rope on reach every rope of a set");
  expect(!missed[1], "a second tap after the jump to a rope does not miss it");
}

static int tapped_past_ropes(struct runner_game game, int gap_ms) {
  const int last = ropes_hung(&game) - 1;
  for (int ms = 0; ms < 2 * FAIR_HANG_MS && !game.ropes[last].held; ms += STEP_MS) {
    if (ms % gap_ms < STEP_MS) runner_press(&game);
    if (runner_advance(&game, STEP_MS) & (LOSS | RUNNER_LAND)) return 0;
  }
  return game.ropes[last].held;
}

static int second_tap_misses(struct runner_game game, int gap_ms) {
  int due_ms = 0;
  while (due_ms <= AIM_GROUND_MS) {
    due_ms = due(&game) ? due_ms + STEP_MS : 0;
    runner_advance(&game, STEP_MS);
  }
  runner_press(&game);
  for (int ms = 0; ms < gap_ms; ms += STEP_MS) runner_advance(&game, STEP_MS);
  if (!game.ropes[0].held) runner_press(&game);
  return !game.ropes[0].held && !(fly_on(&game) & RUNNER_CATCH);
}

static void test_held_button(void) {
  int hung = 0;
  int held_runs = 0;
  int fell = 0;
  int leaps = 0;
  int missed_leaps = 0;
  for (int level = 0; level < LEVELS; level++) {
    game_difficulty_set(level);
    for (int offset = 0; offset < ROPE_PHRASES; offset++) {
      for (int start = 0; start < HELD_KEY_MS; start += STEP_MS) {
        struct runner_game game;
        runner_start_phrases(&game, 3, 5000, rope_phrase(offset), 0);
        int hanging_ms = 0;
        int leaping = 0;
        held_runs++;
        for (int ms = start; ms < 8000; ms += STEP_MS) {
          if (ms % HELD_KEY_MS < STEP_MS) runner_press(&game);
          const unsigned events = runner_advance(&game, STEP_MS);
          if (events & RUNNER_LET_GO && game.ropes[0].leap && !game.ropes[1].spent) {
            leaping = 1;
            leaps++;
          }
          if (leaping && events & (RUNNER_CATCH | RUNNER_LAND | LOSS)) {
            missed_leaps += !(events & RUNNER_CATCH);
            leaping = 0;
          }
          if (events & LOSS && game.ropes[0].spent) {
            fell++;
            break;
          }
          hanging_ms = runner_rope_held(&game) ? hanging_ms + STEP_MS : 0;
          hung += hanging_ms == LONGEST_HANG_MS;
        }
      }
    }
  }
  game_difficulty_set(GAME_DIFFICULTY_NORMAL);
  printf("runner ropes: a held button falls in %d of %d runs\n", fell, held_runs);
  expect(!hung, "a held button never leaves the runner on a rope");
  expect(leaps > 200 && !missed_leaps, "a held button always crosses the wide gap between ropes");
}

static void test_rope_swings_on(void) {
  struct runner_game game;
  runner_start_phrases(&game, 3, 3000, rope_phrase(1), 0);
  while (!runner_rope_held(&game) && !game.over) {
    if (due(&game)) runner_press(&game);
    runner_advance(&game, FRAME_MS);
  }
  const int metres = game.metres;
  int held = 1;
  int steps_back = 0;
  float was = game.ropes[0].x;
  for (int ms = 0; ms < LEAST_HANG_MS; ms += FRAME_MS) {
    runner_advance(&game, FRAME_MS);
    held = held && game.ropes[0].held;
    steps_back += game.ropes[0].x > was;
    was = game.ropes[0].x;
  }
  expect(held && steps_back > 20 && game.metres < metres + 20,
    "a rope with another rope ahead swings back and forth until the player lets go");
  while (!due(&game)) runner_advance(&game, STEP_MS);
  runner_press(&game);
  unsigned events = 0;
  for (int ms = 0; ms < 1000 && !(events & RUNNER_CATCH); ms += STEP_MS) {
    events |= runner_advance(&game, STEP_MS);
  }
  expect(events & RUNNER_CATCH && game.ropes[1].held, "a later swing reaches the next rope too");
}

static void report_people(int courses) {
  struct course_result *results = shared(sizeof *results * (size_t)courses);
  for (job_level = 0; job_level < LEVELS; job_level++) {
    for (job_skill = 0; job_skill < SKILLS; job_skill++) {
      memset(results, 0, sizeof *results * (size_t)courses);
      run_apart(courses, play_person, results);
      printf("%s, %s player (%.0f ms error), %d courses of %d m\n", level_names[job_level],
        skill_names[job_skill], skill_spread_ms[job_skill], courses, COURSE_METRES);
      for (int piece = 0; piece < SET_PIECES; piece++) {
        struct tally sum = {.first_metres = 1 << 30};
        for (int i = 0; i < courses; i++) {
          const struct tally *one = &results[i].pieces[piece];
          sum.met += one->met;
          sum.passed += one->passed;
          sum.low_road += one->low_road;
          sum.lost += one->lost;
          if (one->met && one->first_metres < sum.first_metres) {
            sum.first_metres = one->first_metres;
          }
        }
        if (!sum.met) continue;
        printf("  %-24s met %6d (%.1f a course, from %d m)  passed %5.1f%%  low road %5.1f%%"
          "  lost a life %5.1f%%\n", piece_names[piece], sum.met, (double)sum.met / courses,
          sum.first_metres, 100.0 * sum.passed / sum.met, 100.0 * sum.low_road / sum.met,
          100.0 * sum.lost / sum.met);
      }
    }
  }
  munmap(results, sizeof *results * (size_t)courses);
}

static void follow_cues(int index, void *results) {
  struct course_result *result = &((struct course_result *)results)[index];
  game_difficulty_set(job_level);
  struct runner_game game;
  runner_start(&game, (uint32_t)index * 7919 + 1);
  runner_press(&game);
  const int late_ms = job_skill * LATE_STEP_MS;
  int due_ms = -1;
  while (game.metres < job_metres && !result->lost) {
    if (!runner_press_due(&game)) due_ms = -1;
    else due_ms = due_ms < 0 ? 0 : due_ms + FRAME_MS;
    if (due_ms >= late_ms || (due_ms < 0 && runner_extra_due(&game))) {
      runner_press(&game);
      due_ms = -1;
    }
    result->lost = (runner_advance(&game, FRAME_MS) & LOSS) != 0;
  }
  result->metres = game.metres;
}

static void play_person(int index, void *results) {
  struct course_result *result = &((struct course_result *)results)[index];
  game_difficulty_set(job_level);
  struct runner_game game;
  struct human human = {(uint32_t)index * 2654435761u | 1, skill_spread_ms[job_skill], -1, 0, 0};
  struct watch watch = {0};
  runner_start(&game, (uint32_t)index * 7919 + 1);
  runner_press(&game);
  for (int frame = 0; game.metres < COURSE_METRES; frame++) {
    unsigned events = 0;
    if (human.plan_ms >= 0) {
      human.plan_ms -= FRAME_MS;
      if (human.plan_ms < 0) {
        events |= runner_press(&game);
        human.rest_ms = 3 * FRAME_MS;
      }
    } else if (human.rest_ms > 0) {
      human.rest_ms -= FRAME_MS;
    } else if (frame % 2 == 0 && !game.respawn_ms) {
      plan_press(&human, &game);
    }
    if (human.ignore_ms > 0) human.ignore_ms -= FRAME_MS;
    events |= runner_advance(&game, FRAME_MS);
    watch_ropes(&watch, &game, events, result);
    if (events & LOSS) human.plan_ms = -1;
    game.lives = RUNNER_MOST_LIVES;
    game.shields = 0;
  }
}

static void plan_press(struct human *human, const struct runner_game *game) {
  struct runner_game ahead = *game;
  for (int frame = 0; frame <= LOOK_AHEAD_FRAMES; frame++) {
    const int needed = runner_press_due(&ahead);
    const int extra = !needed && !human->ignore_ms && runner_extra_due(&ahead);
    if (extra && roll(human) % 10 >= TRIES_EXTRAS_IN_TEN) {
      human->ignore_ms = IGNORE_MS;
      return;
    }
    if (needed || extra) {
      const int aim = ahead.grounded ? AIM_GROUND_MS : AIM_AIR_MS;
      const int slip = roll(human) % SLIP_ONE_IN == 0 ? SLIP_MS : 0;
      const float press_at = (float)(frame * FRAME_MS + aim + slip) + spread(human);
      human->plan_ms = press_at > 0 ? (int)press_at : 0;
      return;
    }
    if (runner_advance(&ahead, FRAME_MS) & LOSS) return;
  }
}

static void watch_ropes(struct watch *watch, const struct runner_game *game, unsigned events,
  struct course_result *result) {
  if (!watch->active) {
    const struct runner_rope *first = &game->ropes[0];
    const int near = first->shown && !first->spent && first->back < RUNNER_X + 420 &&
      first->back > RUNNER_X;
    if (!near || !game->grounded) return;
    *watch = (struct watch){1, piece_ahead(game), ropes_hung(game), 0};
    struct tally *tally = &result->pieces[watch->piece];
    if (!tally->met++) tally->first_metres = game->metres;
    return;
  }
  struct tally *tally = &result->pieces[watch->piece];
  if (events & RUNNER_CATCH) watch->caught++;
  if (events & LOSS) end_watch(watch, &tally->lost);
  else if (watch->caught >= watch->ropes && game->grounded) end_watch(watch, &tally->passed);
  else if (game->ropes[watch->ropes - 1].back < 0 && game->grounded) {
    end_watch(watch, &tally->low_road);
  }
}

static void end_watch(struct watch *watch, int *count) {
  ++*count;
  watch->active = 0;
}

static enum set_piece piece_ahead(const struct runner_game *game) {
  const struct runner_rope *first = &game->ropes[0];
  const int high = first->kind == RUNNER_HIGH_ROPE;
  if (first->leap && !first->needed) return LEAP_OVER_GROUND;
  if (first->leap) return ropes_hung(game) == 3 ? LEAP_THEN_NEXT : LEAP_OVER_CHASM;
  if (first->linked && high) return HIGH_THEN_NEXT;
  if (first->linked && !first->needed) return PAIR_OVER_GROUND;
  if (first->linked) return ropes_hung(game) == 3 ? THREE_OVER_CHASM : PAIR_OVER_CHASM;
  if (!high) return OLD_ROPE;
  if (first->needed) return HIGH_OVER_CHASM;
  return ledge_below(game) ? HIGH_OVER_LEDGE : HIGH_OVER_GROUND;
}

static int ropes_hung(const struct runner_game *game) {
  int count = 1;
  while (count < RUNNER_ROPES && game->ropes[count - 1].linked) count++;
  return count;
}

static int ledge_below(const struct runner_game *game) {
  const float x = game->ropes[0].x;
  for (int i = 0; i < game->platform_count; i++) {
    const struct runner_platform *ledge = &game->platforms[i];
    const int below = ledge->x < x && ledge->x + ledge->width > x;
    if (below && ledge->height == RUNNER_LEDGE_LOW) return 1;
  }
  return 0;
}

static int due(const struct runner_game *game) {
  return runner_press_due(game) || runner_extra_due(game);
}

static int rope_phrase(int offset) {
  return runner_phrase_count() - ROPE_PHRASES + offset;
}

static float spread(struct human *human) {
  const float distance = ((float)(roll(human) % 9999) + 1) / 10000.0f;
  const float turn = (float)(roll(human) % 10000) / 10000.0f;
  return human->spread_ms * sqrtf(-2 * logf(distance)) * cosf(FULL_TURN * turn);
}

static uint32_t roll(struct human *human) {
  human->random ^= human->random << 13;
  human->random ^= human->random >> 17;
  human->random ^= human->random << 5;
  return human->random >> 3;
}

static void run_apart(int count, void (*job)(int index, void *results), void *results) {
  fflush(stdout);
  for (int worker = 0; worker < WORKERS; worker++) {
    if (fork()) continue;
    for (int i = worker; i < count; i += WORKERS) job(i, results);
    fflush(stdout);
    _exit(0);
  }
  while (wait(NULL) > 0) continue;
}

static void *shared(size_t bytes) {
  void *block = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
  if (block == MAP_FAILED) exit(1);
  return block;
}

static void expect(int condition, const char *name) {
  printf("%s %s\n", condition ? "ok  " : "FAIL", name);
  failures += !condition;
}

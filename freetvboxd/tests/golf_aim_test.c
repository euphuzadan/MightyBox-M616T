#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cec_messages.h"
#include "game_hold.h"
#include "infrared_hold.h"
#include "ui_golf_look.h"
#include "ui_golf_rules.h"

#define START_AIM 180
#define TICK_MS 20
#define TIMELINE_MS 12000
#define TV_RIGHT 0x04
#define TV_LEFT 0x03
#define LAST_FRAME (-1)
#define LARGEST_TICK_TURN 3.25f
#define SMALLEST_BOARD 900.0f
#define MOST_DOT_MOVE 1.0f

enum source { INFRARED, TV_REMOTE, BLUETOOTH, WEB_APP };

struct hand {
  enum source source;
  enum ui_key key;
  int down_ms;
  int up_ms;
};

struct remote {
  const char *name;
  enum source source;
  int frame_ms;
  int jitter_ms;
  int sends_release;
  int settles_ms;
};

static const struct remote remotes[] = {
  {"infrared", INFRARED, 108, 0, 0, 180},
  {"TV remote every 200 ms", TV_REMOTE, 200, 0, 1, 20},
  {"TV remote every 240 ms, uneven", TV_REMOTE, 240, 30, 1, 20},
  {"TV remote every 300 ms", TV_REMOTE, 300, 0, 1, 20},
  {"TV remote every 450 ms", TV_REMOTE, 450, 0, 1, 20},
  {"TV remote with one signal", TV_REMOTE, 0, 0, 1, 20},
  {"TV remote with no release", TV_REMOTE, 300, 0, 0, 180},
  {"Bluetooth", BLUETOOTH, 0, 0, 1, 20},
  {"web app", WEB_APP, 100, 0, 0, 180},
};
static const int silent_remote_frames[] = {0, 711, 764, 872, 980, 1088, 1196, 1304, 1412, 1520,
  1628, 1736, 1844, LAST_FRAME};

static struct golf_game game;
static struct golf_turn turn;
static struct game_hold hold;
static struct infrared_hold infrared;
static struct cec_hold cec;
static int64_t now_ms;
static float shown;
static float turned;
static float turned_at[TIMELINE_MS / TICK_MS + 1];
static int failures;

static void forget(void);
static void teach(const struct remote *remote);
static void use(const struct remote *remote, enum ui_key key, int down_ms, int quiet_ms);
static void play_frames(const int *frames, int end_ms);
static int frame_due(const struct remote *remote, int at_ms, int *next_ms, int *count);
static void hear(const struct remote *remote, enum ui_key key, int repeated);
static void hear_tv(enum ui_key key);
static void hear_signal(enum ui_key key, const struct remote_signal *signal, int pressed);
static int no_button_wanted(void);
static void let_go(const struct remote *remote, enum ui_key key);
static void tick(int at_ms);
static float step_of(enum ui_key key);
static float largest_tick_turn(int from_ms, int to_ms);
static float turned_between(int from_ms, int to_ms);
static void check_tap(const struct remote *remote);
static void check_taps(const struct remote *remote);
static void check_hold(const struct remote *remote);
static void check_same_speed(void);
static void check_fine_hold(void);
static void check_silent_remote(void);
static void check_other_way(void);
static void check_hit_during_hold(void);
static void check_step_is_seen(void);
static void check_dots_move_smoothly(void);
static void expect(int condition, const char *remote, const char *what);

int main(void) {
  for (size_t i = 0; i < sizeof remotes / sizeof remotes[0]; i++) {
    check_tap(&remotes[i]);
    check_taps(&remotes[i]);
    check_hold(&remotes[i]);
  }
  check_same_speed();
  check_fine_hold();
  check_silent_remote();
  check_other_way();
  check_hit_during_hold();
  check_step_is_seen();
  check_dots_move_smoothly();
  if (failures) return 1;
  printf("golf aim: all passed\n");
  return 0;
}

static void check_tap(const struct remote *remote) {
  forget();
  teach(remote);
  use(remote, UI_KEY_RIGHT, 120, 2000);
  expect(turned == GOLF_AIM_STEP, remote->name, "a tap turns the aim one step");
  use(remote, UI_KEY_LEFT, 120, 2000);
  expect(turned == -GOLF_AIM_STEP, remote->name, "a tap the other way turns it one step back");
  use(remote, UI_KEY_DOWN, 120, 2000);
  expect(turned == GOLF_AIM_FINE_STEP, remote->name, "a tap of Down turns it one fine step");
}

static void check_taps(const struct remote *remote) {
  if (remote->source == TV_REMOTE && !remote->sends_release) return;
  forget();
  teach(remote);
  float total = 0;
  for (int i = 0; i < 10; i++) {
    use(remote, UI_KEY_RIGHT, 60, 220);
    total += turned;
    expect(turned == GOLF_AIM_STEP, remote->name, "each of ten quick taps turns the aim one step");
  }
  expect(total == 10 * GOLF_AIM_STEP, remote->name, "ten quick taps turn the aim ten steps");
}

static void check_hold(const struct remote *remote) {
  forget();
  teach(remote);
  use(remote, UI_KEY_RIGHT, 3000, 2000);
  expect(turned_between(0, 380) == GOLF_AIM_STEP, remote->name, "a hold starts with one step");
  expect(largest_tick_turn(TICK_MS, 5000) <= LARGEST_TICK_TURN, remote->name,
    "no picture of a hold turns the aim by more than three degrees");
  int still = 0;
  for (int at = 600; at < 3000; at += 40) still += !turned_between(at, at + 40);
  expect(!still, remote->name, "a hold never stands still");
  expect(turned_between(2000, 3000) > turned_between(600, 1000) * 5 / 2, remote->name,
    "a long hold turns faster");
  expect(!turned_between(3000 + remote->settles_ms, 5000), remote->name,
    "the aim stops when the button goes up");
}

static void check_same_speed(void) {
  float least = 10000;
  float most = 0;
  for (size_t i = 0; i < sizeof remotes / sizeof remotes[0]; i++) {
    forget();
    teach(&remotes[i]);
    use(&remotes[i], UI_KEY_RIGHT, 2500, 1500);
    const float by_then = turned_between(0, 2400);
    least = by_then < least ? by_then : least;
    most = by_then > most ? by_then : most;
  }
  expect(least >= 180 && most - least <= 10, "all remotes",
    "half a circle takes under 2.4 s, within ten degrees on every remote");
}

static void check_fine_hold(void) {
  const struct remote *remote = &remotes[0];
  forget();
  use(remote, UI_KEY_DOWN, 1500, 1000);
  expect(turned >= 5 && turned <= 20 && largest_tick_turn(0, 2500) <= 1, remote->name,
    "a held Down turns the aim a fifth as fast");
}

static void check_silent_remote(void) {
  forget();
  play_frames(silent_remote_frames, 1844);
  expect(turned_between(0, 740) == GOLF_AIM_STEP, "Fetch voice remote",
    "a hold is one step until the second start");
  expect(largest_tick_turn(TICK_MS, 4000) <= LARGEST_TICK_TURN && turned_between(780, 1800) > 50,
    "Fetch voice remote", "then it turns without another step or wait");
  expect(!turned_between(1844 + 180, 4000), "Fetch voice remote", "and stops at the end");
}

static void check_other_way(void) {
  const struct remote *remote = &remotes[7];
  forget();
  use(remote, UI_KEY_RIGHT, 1500, 0);
  hear(remote, UI_KEY_RIGHT, 0);
  hear(remote, UI_KEY_LEFT, 0);
  const float before = game.aim_degrees;
  let_go(remote, UI_KEY_RIGHT);
  for (int at = 0; at < 1000; at += TICK_MS) tick(at);
  const float back = fmodf(before - game.aim_degrees + 360, 360);
  expect(back > 10 && back < 40, remote->name, "the newest arrow turns the aim, at the first speed");
  let_go(remote, UI_KEY_LEFT);
}

static void check_hit_during_hold(void) {
  forget();
  golf_turn_press(&turn, &game, GOLF_AIM_STEP);
  golf_turn_hold(&turn, GOLF_AIM_STEP);
  golf_hit(&game);
  const float aim = game.aim_degrees;
  golf_turn_advance(&turn, &game, 1000);
  game.phase = GOLF_AIMING;
  golf_turn_advance(&turn, &game, 1000);
  expect(game.aim_degrees == aim && !turn.step, "any remote", "a hit ends the turn");
}

static void check_step_is_seen(void) {
  const float reach = GOLF_AIM_FIRST + GOLF_AIM_SPACING * (GOLF_BACK_AIM_DOTS - 1);
  const float pixels = SMALLEST_BOARD / GOLF_WIDTH;
  expect(reach * pixels * sinf(GOLF_AIM_STEP / 57.29578f) >= 2, "any remote",
    "one step moves the last aim dot by two pixels or more");
  expect(GOLF_AIM_FINE_STEP * 4 == GOLF_AIM_STEP, "any remote", "a fine step is a quarter");
}

static void check_dots_move_smoothly(void) {
  for (int hole = 0; hole < GOLF_HOLES; hole++) {
    const struct golf_hole *course = golf_hole_at(hole);
    struct golf_spot last[GOLF_AIM_DOTS];
    int last_count = 0;
    int jumps = 0;
    for (float aim = 0; aim < 360; aim += GOLF_AIM_FINE_STEP) {
      struct golf_spot dots[GOLF_AIM_DOTS];
      const int count = golf_aim_path(course, course->tee, aim, 0, dots, GOLF_AIM_DOTS,
        GOLF_AIM_FIRST, GOLF_AIM_SPACING);
      for (int i = 0; i < count && i < last_count; i++) {
        jumps += hypotf(dots[i].x - last[i].x, dots[i].y - last[i].y) > MOST_DOT_MOVE;
      }
      memcpy(last, dots, sizeof last);
      last_count = count;
    }
    expect(!jumps, "any remote", "no aim dot jumps at a fine step");
  }
}

static void forget(void) {
  golf_start(&game);
  game.aim_degrees = START_AIM;
  turn = (struct golf_turn){0};
  hold = (struct game_hold){0};
  infrared = (struct infrared_hold){0};
  cec = (struct cec_hold){0};
  now_ms = 100000;
}

static void teach(const struct remote *remote) {
  if (remote->source != TV_REMOTE || !remote->sends_release) return;
  use(remote, UI_KEY_LEFT, remote->frame_ms ? 100 : 1500, 2000);
}

static void use(const struct remote *remote, enum ui_key key, int down_ms, int quiet_ms) {
  const int64_t start_ms = now_ms;
  int next_ms = 0;
  int count = 0;
  int let_go_yet = 0;
  shown = game.aim_degrees;
  turned = 0;
  memset(turned_at, 0, sizeof turned_at);
  for (int at = 0; at < down_ms + quiet_ms; at++) {
    now_ms = start_ms + at;
    if (at < down_ms && frame_due(remote, at, &next_ms, &count)) hear(remote, key, count > 1);
    if (at >= down_ms && !let_go_yet) {
      let_go_yet = 1;
      let_go(remote, key);
    }
    if (at % TICK_MS == TICK_MS - 1) tick(at);
  }
  now_ms = start_ms + down_ms + quiet_ms;
}

static void play_frames(const int *frames, int end_ms) {
  const int64_t start_ms = now_ms;
  shown = game.aim_degrees;
  turned = 0;
  memset(turned_at, 0, sizeof turned_at);
  for (int at = 0; at < end_ms + 2200; at++) {
    now_ms = start_ms + at;
    if (*frames == at) {
      const struct remote_signal signal = {.infrared = 1, .repeated = at > 711, .at_ms = now_ms};
      hear_signal(UI_KEY_RIGHT, &signal, infrared_hold_accept(&infrared, UI_KEY_RIGHT, &signal));
      frames++;
    }
    if (at % TICK_MS == TICK_MS - 1) tick(at);
  }
}

static int frame_due(const struct remote *remote, int at_ms, int *next_ms, int *count) {
  if (at_ms != *next_ms) return 0;
  *next_ms = remote->frame_ms ? at_ms + remote->frame_ms + (*count % 3 - 1) * remote->jitter_ms : -1;
  (*count)++;
  return 1;
}

static void hear(const struct remote *remote, enum ui_key key, int repeated) {
  if (remote->source == TV_REMOTE) {
    hear_tv(key);
    return;
  }
  const int infrared_source = remote->source != BLUETOOTH;
  const struct remote_signal signal = {.infrared = infrared_source, .at_ms = now_ms,
    .repeated = remote->source == INFRARED && repeated, .releases = !infrared_source};
  if (infrared_source) game_hold_learn_remote(&hold, key, &signal);
  hear_signal(key, &signal, !infrared_source || infrared_hold_accept(&infrared, key, &signal));
}

static void hear_tv(enum ui_key key) {
  const uint8_t code = key == UI_KEY_RIGHT ? TV_RIGHT : key == UI_KEY_LEFT ? TV_LEFT : 0x02;
  const enum ui_key sent = cec_hold_press(&cec, code, now_ms);
  const int first = cec.pressed_ms == now_ms;
  if (sent != UI_KEY_NONE) remote_push_tv_key(sent, !first);
  else remote_push_tv_still_down(cec.key);
  struct remote_signal signal;
  while (remote_pop_button(&signal, no_button_wanted)) {
    signal.at_ms = now_ms;
    hear_signal(key, &signal, !signal.still_down);
  }
}

static void hear_signal(enum ui_key key, const struct remote_signal *signal, int pressed) {
  if (game_hold_keep(&hold, key, signal)) {
    golf_turn_hold(&turn, step_of(key));
    return;
  }
  if (!pressed) return;
  golf_turn_press(&turn, &game, step_of(key));
  game_hold_press(&hold, key, signal, 0);
  if (game_hold_end_known(&hold, key)) golf_turn_hold(&turn, step_of(key));
}

static int no_button_wanted(void) {
  return 0;
}

static void let_go(const struct remote *remote, enum ui_key key) {
  if (!remote->sends_release) return;
  golf_turn_release(&turn, step_of(key));
  game_hold_release(&hold, key, now_ms);
  if (remote->source == TV_REMOTE) cec_hold_release(&cec);
}

static void tick(int at_ms) {
  enum ui_key ended = UI_KEY_NONE;
  while ((ended = game_hold_ended(&hold, now_ms)) != UI_KEY_NONE) {
    golf_turn_release(&turn, step_of(ended));
  }
  golf_turn_advance(&turn, &game, TICK_MS);
  const float moved = fmodf(game.aim_degrees - shown + 540, 360) - 180;
  shown = game.aim_degrees;
  turned += moved;
  turned_at[at_ms / TICK_MS] = turned;
}

static float step_of(enum ui_key key) {
  if (key == UI_KEY_LEFT) return -GOLF_AIM_STEP;
  if (key == UI_KEY_RIGHT) return GOLF_AIM_STEP;
  return key == UI_KEY_UP ? -GOLF_AIM_FINE_STEP : key == UI_KEY_DOWN ? GOLF_AIM_FINE_STEP : 0;
}

static float largest_tick_turn(int from_ms, int to_ms) {
  float largest = 0;
  for (int i = from_ms / TICK_MS + 1; i < to_ms / TICK_MS; i++) {
    const float moved = fabsf(turned_at[i] - turned_at[i - 1]);
    if (moved > largest) largest = moved;
  }
  return largest;
}

static float turned_between(int from_ms, int to_ms) {
  const float before = from_ms ? turned_at[from_ms / TICK_MS - 1] : 0;
  return turned_at[to_ms / TICK_MS - 1] - before;
}

static void expect(int condition, const char *remote, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", remote, what);
}

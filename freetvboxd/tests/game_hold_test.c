#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include "../game_session.c"
#include "game_hold.h"
#include "infrared_hold.h"

#define BUTTON 1u
#define LONGEST_TEST_MS 40000

const char games_runner_sha256[] = "";
static int64_t now_ms;
static int failures;
static struct game_shared memory;
static struct game_hold hold;
static unsigned char down_at[LONGEST_TEST_MS];

struct frame {
  int at_ms;
  int repeated;
};

static const struct frame silent_remote_hold[] = {{0, 0}, {711, 0}, {764, 1}, {872, 1}, {980, 1},
  {1088, 1}, {1196, 1}, {1304, 1}, {1412, 1}, {1520, 1}, {1628, 1}};
static const struct frame plain_remote_hold[] = {{0, 0}, {108, 1}, {216, 1}, {324, 1}, {432, 1},
  {540, 1}, {648, 1}};
static const struct frame unmarked_remote_hold[] = {{0, 0}, {108, 0}, {216, 0}, {324, 0},
  {432, 0}, {540, 0}, {648, 0}};
static const struct frame three_taps[] = {{0, 0}, {350, 0}, {700, 0}};

static void play(enum ui_key key, const struct frame *frames, int count, int covers_silence);
static void hear(enum ui_key key, const struct remote_signal *signal, int covers_silence);
static void forget(void);
static int down_ms(void);
static int presses(void);
static int gaps_until(int end_ms);
static void expect(int condition, const char *what);

#define PLAY(key, frames, covers) play(key, frames, sizeof frames / sizeof frames[0], covers)

int main(void) {
  forget();
  PLAY(UI_KEY_OK, plain_remote_hold, 1);
  expect(presses() == 1 && !gaps_until(648), "a held button stays down from the first frame");
  expect(down_ms() <= 648 + 180, "and goes up soon after the last frame");
  forget();
  PLAY(UI_KEY_RIGHT, unmarked_remote_hold, 1);
  expect(presses() == 1 && !gaps_until(648), "also when the frames carry no repeat mark");
  forget();
  PLAY(UI_KEY_RIGHT, plain_remote_hold, 1);
  PLAY(UI_KEY_RIGHT, plain_remote_hold, 1);
  play(UI_KEY_RIGHT, three_taps, 1, 1);
  expect(down_ms() < 200, "a tap of a remote with steady frames is short");
  forget();
  PLAY(UI_KEY_RIGHT, silent_remote_hold, 1);
  expect(!gaps_until(140) && presses() == 2, "the first hold of a remote that falls silent has a gap");
  expect(hold.remote_falls_silent, "and shows that the remote falls silent");
  PLAY(UI_KEY_RIGHT, silent_remote_hold, 1);
  expect(presses() == 1 && !gaps_until(1628), "the next hold has no gap");
  expect(down_ms() <= 1628 + 180, "and goes up soon after its last frame");
  PLAY(UI_KEY_RIGHT, three_taps, 1);
  expect(presses() == 3, "three taps of that remote are three presses");
  PLAY(UI_KEY_OK, three_taps, 1);
  expect(presses() == 3 && down_ms() < 3 * 200, "the OK button of that remote stays short");
  PLAY(UI_KEY_RIGHT, silent_remote_hold, 0);
  expect(presses() == 2, "the cover of the silence can be off");
  PLAY(UI_KEY_RIGHT, plain_remote_hold, 1);
  expect(!hold.remote_falls_silent, "another remote takes the cover away");

  forget();
  const struct remote_signal down = {.releases = 1, .at_ms = 1000};
  expect(game_hold_press(&hold, UI_KEY_OK, &down, 1) > 20000, "a Bluetooth button waits for its end");
  expect(game_hold_release(&hold, UI_KEY_OK, 1020) == 1000 + GAME_HOLD_SHORTEST_MS,
    "a very short press is long enough for a game to read");
  expect(game_hold_press(&hold, UI_KEY_OK, &down, 1) > 20000 &&
    game_hold_release(&hold, UI_KEY_OK, 3000) == 3000, "a long press ends with the button");
  expect(!game_hold_keep(&hold, UI_KEY_OK, &(struct remote_signal){.repeated = 1, .at_ms = 3010}),
    "a late repeat does not press the button again");
  uint32_t tv_code;
  remote_push_tv_release(UI_KEY_LEFT);
  expect(remote_pop_code(&tv_code) && remote_code_is_release(tv_code) &&
    remote_translate(tv_code) == UI_KEY_LEFT, "the end of a TV remote button is a release");
  forget();
  remote_push_tv_key(UI_KEY_LEFT, 0);
  expect(remote_pop_code(&tv_code), "a TV remote button arrives");
  const struct remote_signal tv_press = {.code = tv_code, .at_ms = 1000};
  const struct remote_signal tv_repeat = {.code = tv_code, .repeated = 1, .at_ms = 1300};
  game_hold_press(&hold, UI_KEY_LEFT, &tv_press, 0);
  expect(!game_hold_end_known(&hold, UI_KEY_LEFT), "the end of a first TV button is not known");
  expect(game_hold_keep(&hold, UI_KEY_LEFT, &tv_repeat) == 1300 + 450,
    "the second signal keeps the button down");
  const struct remote_signal tv_third = {.code = tv_code, .repeated = 1, .at_ms = 1600};
  expect(game_hold_keep(&hold, UI_KEY_LEFT, &tv_third) == 1600 + 450 &&
    game_hold_press(&hold, UI_KEY_LEFT, &tv_third, 0) == 1600 + 450,
    "with no release a TV button ends after its usual gap and a half");
  game_hold_release(&hold, UI_KEY_LEFT, 1700);
  game_hold_press(&hold, UI_KEY_LEFT, &(struct remote_signal){.code = tv_code, .at_ms = 3000}, 0);
  expect(game_hold_end_known(&hold, UI_KEY_LEFT), "a TV that sends a release is known by it");
  game_hold_release(&hold, UI_KEY_LEFT, 5000);
  expect(game_hold_press(&hold, UI_KEY_LEFT, &(struct remote_signal){.code = tv_code,
    .at_ms = 6000}, 0) == 6000 + GAME_HOLD_TV_ONE_SIGNAL_MS,
    "a TV that sends one signal for a hold keeps the next button down until its release");
  forget();
  hold.remote_falls_silent = 1;
  const struct remote_signal right = {.infrared = 1, .at_ms = 1000};
  game_hold_press(&hold, UI_KEY_RIGHT, &right, 1);
  expect(game_hold_end_other_arrow(&hold, UI_KEY_OK) == UI_KEY_NONE,
    "OK leaves the arrow down, for a jump during a run");
  expect(game_hold_end_other_arrow(&hold, UI_KEY_LEFT) == UI_KEY_RIGHT &&
    !game_hold_down(&hold, UI_KEY_RIGHT), "another arrow ends the arrow from before");
  if (failures) return 1;
  printf("game hold: all passed\n");
  return 0;
}

static void play(enum ui_key key, const struct frame *frames, int count, int covers_silence) {
  now_ms += 10000;
  const int64_t start_ms = now_ms;
  memset(down_at, 0, sizeof down_at);
  int next = 0;
  for (int at = 0; at < 4000; at++, now_ms++) {
    if (next < count && frames[next].at_ms == at) {
      const struct remote_signal signal = {.infrared = 1, .repeated = frames[next].repeated,
        .at_ms = start_ms + at};
      hear(key, &signal, covers_silence);
      next++;
    }
    game_session_release_due();
    while (game_hold_ended(&hold, now_ms) != UI_KEY_NONE) continue;
    down_at[at] = (shared->buttons[0] & BUTTON) != 0;
  }
}

static void hear(enum ui_key key, const struct remote_signal *signal, int covers_silence) {
  game_hold_learn_remote(&hold, key, signal);
  const int64_t kept_until_ms = game_hold_keep(&hold, key, signal);
  if (kept_until_ms) {
    if (!game_session_hold_until(BUTTON, kept_until_ms)) game_session_press(BUTTON);
    game_session_hold_until(BUTTON, kept_until_ms);
    return;
  }
  if (game_hold_down(&hold, key)) game_session_lift(BUTTON);
  game_session_press(BUTTON);
  game_session_hold_until(BUTTON, game_hold_press(&hold, key, signal, covers_silence));
}

static void forget(void) {
  shared = &memory;
  memset(&memory, 0, sizeof memory);
  memset(held, 0, sizeof held);
  memset(&hold, 0, sizeof hold);
}

static int down_ms(void) {
  int total = 0;
  for (int at = 0; at < 4000; at++) total += down_at[at];
  return total;
}

static int presses(void) {
  int count = down_at[0];
  for (int at = 1; at < 4000; at++) count += down_at[at] && !down_at[at - 1];
  return count;
}

static int gaps_until(int end_ms) {
  int gaps = 0;
  for (int at = 0; at <= end_ms; at++) gaps += !down_at[at];
  return gaps;
}

int64_t monotonic_ms(void) {
  return now_ms;
}

void sound_output_attach_game(struct sound_ring *ring) {
  (void)ring;
}

void sound_output_detach_game(void) {}

void sound_output_pause_game(int paused) {
  (void)paused;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

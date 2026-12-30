#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stream_clock.h"

#define SECOND 1000000LL
#define PICTURE_US 40000
#define SOUND_US 21333
#define VIDEO 0
#define SOUND 1

static int failures;
static struct stream_clock follower;
static int64_t shown[STREAM_CLOCK_TRACKS];
static int64_t widest;
static int64_t moves[STREAM_CLOCK_TRACKS];

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL stream clock: %s\n", what);
  failures++;
}

static void start_again(void) {
  memset(&follower, 0, sizeof follower);
  shown[VIDEO] = shown[SOUND] = -1;
  widest = 0;
}

static void send(int track, int64_t us, int64_t length_us) {
  moves[track] = stream_clock_move(&follower, track, us, length_us);
  const int64_t now = us + moves[track];
  if (shown[track] >= 0 && llabs(now - shown[track]) > widest) widest = llabs(now - shown[track]);
  shown[track] = now;
}

static void send_part(int64_t from_us, int64_t length_us, int64_t sound_late_us) {
  int64_t sound_us = 0;
  for (int64_t at = 0; at < length_us; at += PICTURE_US) {
    send(VIDEO, from_us + at, PICTURE_US);
    while (sound_us + sound_late_us <= at && sound_us < length_us) {
      send(SOUND, from_us + sound_us, SOUND_US);
      sound_us += SOUND_US;
    }
  }
  while (sound_us < length_us) {
    send(SOUND, from_us + sound_us, SOUND_US);
    sound_us += SOUND_US;
  }
}

static void test_break(int64_t show_us, int64_t ad_us, int64_t sound_late_us, const char *what) {
  start_again();
  send_part(show_us, 10 * SECOND, sound_late_us);
  send_part(ad_us, 6 * SECOND, sound_late_us);
  expect(moves[VIDEO] == moves[SOUND], what);
  send_part(ad_us + 100 * SECOND, 6 * SECOND, sound_late_us);
  expect(moves[VIDEO] == moves[SOUND], what);
  send_part(show_us + 22 * SECOND, 10 * SECOND, sound_late_us);
  expect(moves[VIDEO] == moves[SOUND], what);
  expect(widest < 100000, "no gap at a break");
  expect(llabs(shown[VIDEO] - show_us - 32 * SECOND) < 200000, "the time goes on");
}

static void test_steady(void) {
  start_again();
  send_part(100 * SECOND, 20 * SECOND, 600000);
  expect(!moves[VIDEO] && !moves[SOUND] && !follower.newest, "a steady clock is left alone");
}

static void test_silent_part(void) {
  start_again();
  send_part(100 * SECOND, 10 * SECOND, 0);
  for (int64_t at = 0; at < 8 * SECOND; at += PICTURE_US) send(VIDEO, 5 * SECOND + at, PICTURE_US);
  send_part(118 * SECOND, 10 * SECOND, 0);
  expect(moves[VIDEO] == moves[SOUND], "sound comes back in step after a part with no sound");
  start_again();
  send_part(100 * SECOND, 10 * SECOND, 0);
  for (int64_t at = 0; at < 8 * SECOND; at += PICTURE_US) send(VIDEO, 110 * SECOND + at, PICTURE_US);
  send_part(118 * SECOND, 10 * SECOND, 0);
  expect(!moves[VIDEO] && !moves[SOUND], "a pause of the sound alone is no jump");
}

static void test_many_breaks(void) {
  start_again();
  for (int i = 0; i < 50; i++) send_part((i * 7919 % 97) * 1000 * SECOND, 3 * SECOND, 300000);
  expect(moves[VIDEO] == moves[SOUND] && widest < 100000, "many breaks stay in step");
}

int main(void) {
  test_break(1000 * SECOND, SECOND, 0, "an earlier clock keeps picture and sound together");
  test_break(1000 * SECOND, 9000 * SECOND, 0, "a later clock keeps picture and sound together");
  test_break(1000 * SECOND, SECOND, 700000, "late sound follows to an earlier clock");
  test_break(1000 * SECOND, 9000 * SECOND, 700000, "late sound follows to a later clock");
  test_break(1000 * SECOND, 1003 * SECOND, 300000, "a clock a little earlier");
  test_steady();
  test_silent_part();
  test_many_breaks();
  if (!failures) printf("stream clock test: ok\n");
  return failures ? 1 : 0;
}

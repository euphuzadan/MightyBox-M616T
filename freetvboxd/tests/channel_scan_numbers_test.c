#include <stdio.h>
#include <string.h>
#include "channel_scan_numbers.h"
#include "channel_scan_rules.h"
#include "real-channel-list.h"

#define COUNT_OF(list) ((int)(sizeof(list) / sizeof *(list)))
#define UNKNOWN CHANNEL_SCAN_STRENGTH_UNKNOWN
#define VHF 177500000u
#define UHF 557500000u

static int failures;

static void test_who_keeps_the_number(void);
static void test_unknown_signals(void);
static void test_free_numbers(void);
static void test_no_room(void);
static void test_numbers_that_a_person_set(void);
static void test_real_lists(void);
static struct channel_scan_numbered channel(const char *uuid, int number, uint32_t frequency_hz);
static void expect_keeper(struct channel_scan_numbered keeps, struct channel_scan_numbered moves,
  const char *what);
static void expect(int passed, const char *what);

int main(void) {
  test_who_keeps_the_number();
  test_unknown_signals();
  test_free_numbers();
  test_no_room();
  test_numbers_that_a_person_set();
  test_real_lists();
  if (failures) return 1;
  printf("channel_scan_numbers_test: ok\n");
  return 0;
}

static void test_who_keeps_the_number(void) {
  struct channel_scan_numbered keeps = channel("a", 7, UHF);
  struct channel_scan_numbered moves = channel("b", 7, VHF);
  keeps.broadcast_number = 6;
  keeps.hidden = 1;
  moves.in_use = moves.listed_before = 1;
  expect_keeper(keeps, moves, "a number that a person set comes first");
  keeps = channel("a", 7, UHF);
  moves.hidden = 1;
  keeps.gone = 1;
  expect_keeper(keeps, moves, "a shown channel comes before a hidden one in use");
  moves = channel("b", 7, VHF);
  keeps.in_use = 1;
  moves.listed_before = 1;
  expect_keeper(keeps, moves, "a channel in use comes before one that was in the list");
  keeps = channel("a", 7, UHF);
  moves = channel("b", 7, VHF);
  moves.gone = moves.listed_before = 1;
  expect_keeper(keeps, moves, "a channel that comes in comes before one that is gone");
  keeps.listed_before = 1;
  keeps.strength_percent = 42;
  moves = channel("b", 7, VHF);
  moves.strength_percent = 95;
  expect_keeper(keeps, moves, "a channel of the list comes before a stronger new one");
  keeps.listed_before = 0;
  keeps.strength_percent = 80;
  moves.strength_percent = 70;
  expect_keeper(keeps, moves, "of two new ones, 10 points more signal decide");
  keeps.listed_before = moves.listed_before = 1;
  expect_keeper(keeps, moves, "and of two old ones, when both signals are known");
  keeps = channel("a", 7, VHF);
  moves = channel("b", 7, UHF);
  keeps.strength_percent = 70;
  moves.strength_percent = 79;
  expect_keeper(keeps, moves, "9 points do not, so the lower frequency does");
  moves.frequency_hz = VHF;
  moves.sid = keeps.sid + 1;
  expect_keeper(keeps, moves, "on one frequency the lower id does");
}

static void test_unknown_signals(void) {
  struct channel_scan_numbered keeps = channel("a", 7, VHF);
  struct channel_scan_numbered moves = channel("b", 7, UHF);
  moves.strength_percent = 95;
  expect_keeper(keeps, moves, "with one signal unknown, the lower frequency keeps the number");
  struct channel_scan_numbered both[] = {keeps, moves};
  both[0].listed_before = both[1].listed_before = 1;
  int shared = 0;
  expect(!channel_scan_number(both, 2, NULL, 0, &shared),
    "two channels of the list wait for a scan that reads both signals");
  struct channel_scan_numbered three[] = {both[0], both[1], channel("c", 7, UHF)};
  expect(channel_scan_number(three, 3, NULL, 0, &shared) == 1 && three[2].new_number == 350,
    "a new third one moves already");
  both[1].frequency_hz = VHF;
  both[1].sid = 9;
  expect(channel_scan_number(both, 2, NULL, 0, &shared) == 1 && both[1].new_number == 350,
    "two of one frequency need no signal");
}

static void test_free_numbers(void) {
  struct channel_scan_numbered channels[] = {
    channel("a", 2, VHF), channel("b", 5, VHF), channel("c", 7, VHF), channel("d", 350, VHF),
    channel("e", 5, UHF), channel("f", 7, UHF), channel("g", 2, UHF),
  };
  channels[1].radio = channels[4].radio = 1;
  const int taken[] = {351, 6};
  int shared = 0;
  expect(channel_scan_number(channels, COUNT_OF(channels), taken, 2, &shared) == 3, "three move");
  expect(channels[6].new_number == 352 && channels[5].new_number == 353,
    "TV goes first, in the order of its own numbers, past numbers in use");
  expect(channels[4].new_number == 354, "radio follows");
  expect(!channels[0].new_number && !channels[1].new_number && !channels[2].new_number &&
    !channels[3].new_number && !shared, "the ones that keep a number get none");
  struct channel_scan_numbered none[] = {channel("a", 0, VHF), channel("b", 0, UHF)};
  expect(!channel_scan_number(none, 2, NULL, 0, &shared), "no number is no shared number");
}

static void test_no_room(void) {
  static int taken[CHANNEL_SCAN_LAST_FREE_NUMBER - CHANNEL_SCAN_FIRST_FREE_NUMBER];
  for (int i = 0; i < COUNT_OF(taken); i++) taken[i] = CHANNEL_SCAN_FIRST_FREE_NUMBER + i;
  struct channel_scan_numbered channels[] = {
    channel("a", 2, VHF), channel("b", 2, UHF), channel("c", 3, VHF), channel("d", 3, UHF),
  };
  int shared = 0;
  expect(channel_scan_number(channels, 4, taken, COUNT_OF(taken), &shared) == 1 && shared == 1,
    "after 799 a channel keeps its shared number");
  expect(channels[1].new_number == 799 && !channels[3].new_number, "799 is the last one");
}

static void test_numbers_that_a_person_set(void) {
  struct channel_scan_numbered channels[] = {channel("a", 7, VHF), channel("b", 7, UHF)};
  channels[0].broadcast_number = 6;
  channels[1].broadcast_number = 71;
  int shared = 0;
  expect(!channel_scan_number(channels, 2, NULL, 0, &shared) && !shared,
    "two numbers that a person made equal stay");
  struct channel_scan_numbered placed[] = {channel("a", 350, VHF), channel("b", 350, UHF)};
  placed[0].broadcast_number = 2;
  expect(channel_scan_number(placed, 2, NULL, 0, &shared) == 1 && !placed[0].new_number &&
    placed[1].new_number == 351, "a channel that got 350 before keeps it");
}

static void test_real_lists(void) {
  static struct channel_scan_numbered list[2 * COUNT_OF(sydney_box)];
  const int count = COUNT_OF(sydney_box);
  int shared = 0;
  memcpy(list, sydney_box, sizeof sydney_box);
  expect(count == 57 && !channel_scan_number(list, count, NULL, 0, &shared),
    "no channel of the box in Sydney moves");
  for (int i = 0; i < count; i++) {
    struct channel_scan_numbered *other = &list[count + i];
    *other = sydney_box[i];
    snprintf(other->uuid, sizeof other->uuid, "other%02d", i);
    other->listed_before = 0;
    other->frequency_hz += 300000000u;
  }
  expect(channel_scan_number(list, 2 * count, NULL, 0, &shared) == count && !shared,
    "a whole second region with the same numbers finds room");
  int used[1000] = {0};
  int twice = 0;
  int home_moved = 0;
  for (int i = 0; i < 2 * count; i++) {
    const int number = list[i].new_number ? list[i].new_number : list[i].number;
    twice += used[number]++ > 0;
    home_moved += i < count && list[i].new_number;
  }
  expect(!twice && !home_moved, "each number is there once and no home channel moved");
}

static struct channel_scan_numbered channel(const char *uuid, int number, uint32_t frequency_hz) {
  struct channel_scan_numbered out = {.number = number, .broadcast_number = number,
    .strength_percent = UNKNOWN, .frequency_hz = frequency_hz, .sid = 1};
  snprintf(out.uuid, sizeof out.uuid, "%s", uuid);
  return out;
}

static void expect_keeper(struct channel_scan_numbered keeps, struct channel_scan_numbered moves,
  const char *what) {
  struct channel_scan_numbered one[] = {keeps, moves};
  struct channel_scan_numbered other[] = {moves, keeps};
  int shared = 0;
  expect(channel_scan_number(one, 2, NULL, 0, &shared) == 1 && !one[0].new_number, what);
  expect(channel_scan_number(other, 2, NULL, 0, &shared) == 1 && !other[1].new_number, what);
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL channel_scan_numbers_test: %s\n", what);
  failures++;
}

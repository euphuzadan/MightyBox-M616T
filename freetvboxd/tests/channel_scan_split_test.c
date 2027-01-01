#include <stdio.h>
#include "channel_scan_split.h"

#define VHF 177500000u
#define UHF 557500000u
#define INSTALL 1798624041
#define DAY 86400

static int failures;

static void expect_stays(struct channel_scan_part stays, struct channel_scan_part goes,
  const char *what);
static void expect(int passed, const char *what);

int main(void) {
  const struct channel_scan_part home = {INSTALL, 60, 2, UHF, 545};
  const struct channel_scan_part later = {INSTALL + DAY, 95, 2, VHF, 561};
  expect_stays(home, later, "the older broadcast stays, also with less signal");
  struct channel_scan_part same_time = {INSTALL + 3600, 90, 2, VHF, 561};
  expect_stays(same_time, home, "one hour apart is the same age, so the signal decides");
  const struct channel_scan_part strong = {INSTALL, 90, 2, UHF, 545};
  const struct channel_scan_part weaker = {INSTALL, 80, 2, VHF, 561};
  expect_stays(strong, weaker, "10 points decide against the lower frequency");
  same_time.created = INSTALL + 3601;
  same_time.strength_percent = 90;
  expect_stays(home, same_time, "one hour and one second is not");
  same_time = (struct channel_scan_part){INSTALL, 51, 7, VHF, 561};
  expect_stays(home, same_time, "9 points decide nothing, so the lower number stays");
  same_time.number = 2;
  expect_stays(same_time, home, "and with one number the lower frequency");
  const struct channel_scan_part seven[] = {
    {INSTALL, 90, 71, VHF, 1313}, {INSTALL, 90, 70, VHF, 1316}, {INSTALL + 2, 90, 7, VHF, 1312},
  };
  expect(channel_scan_part_that_stays(seven, 3) == 2, "of 7, 70 and 71 on one frequency 7 stays");
  const struct channel_scan_part backwards[] = {seven[2], seven[1], seven[0]};
  expect(channel_scan_part_that_stays(backwards, 3) == 0, "in each order of the list");
  const struct channel_scan_part unnumbered = {INSTALL, 90, 0, VHF, 1};
  expect_stays(seven[0], unnumbered, "a broadcast with a number stays before one without");
  expect(channel_scan_part_that_stays(seven, 0) == -1, "nothing to choose from");
  if (failures) return 1;
  printf("channel_scan_split_test: ok\n");
  return 0;
}

static void expect_stays(struct channel_scan_part stays, struct channel_scan_part goes,
  const char *what) {
  const struct channel_scan_part one[] = {stays, goes};
  const struct channel_scan_part other[] = {goes, stays};
  expect(channel_scan_part_that_stays(one, 2) == 0, what);
  expect(channel_scan_part_that_stays(other, 2) == 1, what);
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL channel_scan_split_test: %s\n", what);
  failures++;
}

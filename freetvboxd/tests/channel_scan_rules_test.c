#include <stdio.h>
#include <string.h>
#include "channel_scan_rules.h"

#define NOW 1765000000
#define COUNT_OF(list) ((int)(sizeof list / sizeof list[0]))

static int failures;

static void test_australian_plan(void);
static void test_european_plan(void);
static void test_refusal(void);
static void test_mux_frequency(void);
static void test_unknown_frequencies(void);
static void test_offsets(void);
static void test_duplicates(void);
static void test_worst_case(void);
static void test_left_the_air(void);
static void test_same_station(void);
static void test_leftover_broadcasts(void);
static void test_leftovers(void);
static void test_weak_reading(void);
static void test_better_reading(void);
static void test_weak_groups_set_aside(void);
static void test_new_channels_on_used_frequency(void);
static void test_weak_copies(void);
static void test_bad_weather(void);
static void test_two_transmitters(void);
static void test_faint_copies(void);
static void test_better_copy(void);
static void test_rounds_needed(void);
static void test_new_copies(void);
static void test_after_a_move(void);
static void test_both_copies_listed(void);
static void test_no_turns(void);
static void test_ids(void);
static void test_pairs(void);
static void test_moved_house(void);
static struct channel_scan_quality measured(int strength, int rounds, int bad_rounds, int hour);
static struct channel_scan_mux mux(uint32_t frequency, int services, int onid, int tsid,
  int added_now);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_australian_plan();
  test_european_plan();
  test_refusal();
  test_mux_frequency();
  test_unknown_frequencies();
  test_offsets();
  test_duplicates();
  test_worst_case();
  test_left_the_air();
  test_same_station();
  test_leftover_broadcasts();
  test_leftovers();
  test_weak_reading();
  test_better_reading();
  test_weak_groups_set_aside();
  test_new_channels_on_used_frequency();
  test_weak_copies();
  test_bad_weather();
  test_two_transmitters();
  test_faint_copies();
  test_better_copy();
  test_rounds_needed();
  test_new_copies();
  test_after_a_move();
  test_both_copies_listed();
  test_no_turns();
  test_ids();
  test_pairs();
  test_moved_house();
  if (failures) {
    fprintf(stderr, "channel_scan_rules_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("channel_scan_rules_test: ok\n");
  return 0;
}

static void test_australian_plan(void) {
  const char *test = "australia";
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  const int count = channel_scan_plan("Australia/Sydney", plan, CHANNEL_SCAN_PLAN_LIMIT);
  expect(count == 32, test, "8 VHF and 24 UHF channels, as the installer");
  expect(plan[0].frequency_hz == 177500000 && plan[0].bandwidth_mhz == 7, test, "first VHF");
  expect(plan[4].frequency_hz == 205625000, test, "the 205.625 MHz channel");
  expect(plan[8].frequency_hz == 529500000, test, "first UHF");
  expect(plan[31].frequency_hz == 690500000, test, "last UHF");
  expect(channel_scan_plan("", plan, CHANNEL_SCAN_PLAN_LIMIT) == 32, test, "unknown zone");
  expect(channel_scan_plan(NULL, plan, 4) == 4, test, "limit kept");
}

static void test_european_plan(void) {
  const char *test = "europe";
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  const int count = channel_scan_plan("Europe/London", plan, CHANNEL_SCAN_PLAN_LIMIT);
  expect(count == 48, test, "8 VHF and 40 UHF channels");
  expect(plan[8].frequency_hz == 474000000 && plan[8].bandwidth_mhz == 8, test, "first UHF");
}

static void test_refusal(void) {
  const char *test = "refusal";
  struct channel_scan_booking bookings[2] = {
    {NOW + 3600, NOW + 7200, 0},
    {NOW + 60, NOW + 1800, 0},
  };
  expect(channel_scan_refusal(bookings, 1, NOW, 20 * 60) == UI_CHANNEL_SCAN_ALLOWED, test,
    "an hour away");
  expect(channel_scan_refusal(bookings, 2, NOW, 20 * 60) == UI_CHANNEL_SCAN_RECORDING_SOON, test,
    "a minute away");
  bookings[0].recording_now = 1;
  expect(channel_scan_refusal(bookings, 2, NOW, 20 * 60) == UI_CHANNEL_SCAN_RECORDING_NOW, test,
    "recording now wins");
  struct channel_scan_booking past = {NOW - 3600, NOW - 60, 0};
  expect(channel_scan_refusal(&past, 1, NOW, 20 * 60) == UI_CHANNEL_SCAN_ALLOWED, test,
    "already over");
  expect(channel_scan_refusal(NULL, 0, NOW, 20 * 60) == UI_CHANNEL_SCAN_ALLOWED, test,
    "nothing booked");
  struct channel_scan_booking later = {NOW + 40 * 60, NOW + 70 * 60, 0};
  const int whole_scan =
    channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 27);
  expect(channel_scan_refusal(&later, 1, NOW, whole_scan) == UI_CHANNEL_SCAN_RECORDING_SOON,
    test, "a recording due before the slowest scan could end");
  const int mapping = channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_ADDING_CHANNELS, 0);
  expect(channel_scan_refusal(&later, 1, NOW, mapping) == UI_CHANNEL_SCAN_ALLOWED, test,
    "the last stage needs only its own time");
}

static void test_mux_frequency(void) {
  const char *test = "mux url";
  expect(channel_scan_mux_frequency("http://127.0.0.1:9990/mux/177500000") == 177500000, test,
    "the installer's url");
  expect(channel_scan_mux_frequency("http://127.0.0.1:9990/mux/529500000/7") == 529500000, test,
    "with a bandwidth");
  expect(channel_scan_mux_frequency("http://example/mux/1") == 0, test, "another server");
  expect(channel_scan_mux_frequency("http://127.0.0.1:9990/mux/x") == 0, test, "no number");
  expect(channel_scan_mux_bandwidth("http://127.0.0.1:9990/mux/177500000") == 7, test,
    "7 MHz when the address names none");
  expect(channel_scan_mux_bandwidth("http://127.0.0.1:9990/mux/474000000/8") == 8, test,
    "8 MHz from the address");
  char url[96];
  channel_scan_mux_url(&(struct channel_scan_tuning){177500000, 7}, url, sizeof url);
  expect(!strcmp(url, "http://127.0.0.1:9990/mux/177500000"), test,
    "7 MHz keeps the address of older installs");
  channel_scan_mux_url(&(struct channel_scan_tuning){474000000, 8}, url, sizeof url);
  expect(!strcmp(url, "http://127.0.0.1:9990/mux/474000000/8"), test,
    "the recorder gets the 8 MHz of the scan");
  expect(channel_scan_mux_frequency(NULL) == 0, test, "no url");
}

static void test_unknown_frequencies(void) {
  const char *test = "unknown";
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  struct channel_scan_tuning unknown[CHANNEL_SCAN_PLAN_LIMIT];
  const int plan_count = channel_scan_plan("Australia/Sydney", plan, CHANNEL_SCAN_PLAN_LIMIT);
  const struct channel_scan_mux muxes[] = {
    mux(177500000, 5, 1, 1, 0), mux(191625000, 6, 1, 2, 0),
  };
  const int count = channel_scan_unknown(plan, plan_count, muxes, 2, unknown);
  expect(count == plan_count - 2, test,
    "known frequencies skip the lock check, also 125 kHz beside the centre");
  expect(unknown[0].frequency_hz == 184500000, test, "order kept");
}

static struct channel_scan_reading reading(int strength, int errors) {
  return (struct channel_scan_reading){.tuner_found = 1, .locked = 1,
    .strength_percent = strength, .errors = errors};
}

static void test_offsets(void) {
  const char *test = "offsets";
  struct channel_scan_tuning beside[CHANNEL_SCAN_OFFSETS];
  channel_scan_offsets(&(struct channel_scan_tuning){191500000, 7}, beside);
  expect(beside[0].frequency_hz == 191625000 && beside[1].frequency_hz == 191375000 &&
    beside[0].bandwidth_mhz == 7, test, "125 kHz above, then below");
  channel_scan_offsets(&(struct channel_scan_tuning){474000000, 8}, beside);
  expect(beside[0].frequency_hz == 474167000 && beside[1].frequency_hz == 473833000 &&
    beside[1].bandwidth_mhz == 8, test, "167 kHz in an 8 MHz channel");
  struct channel_scan_reading now = {.tuner_found = 1, .half_locked = 1};
  expect(channel_scan_worth_offsets(&now), test, "a half lock is worth a look beside it");
  const struct channel_scan_reading above = reading(41, 5);
  const struct channel_scan_reading below = reading(88, 0);
  expect(channel_scan_takes_over(&now, &above), test, "a lock beats no lock");
  expect(channel_scan_takes_over(&above, &below) && !channel_scan_takes_over(&below, &above), test,
    "the cleaner side is taken");
  now.half_locked = 0;
  expect(!channel_scan_worth_offsets(&now), test, "an empty frequency is not");
}

static void test_duplicates(void) {
  const char *test = "duplicates";
  const struct channel_scan_mux muxes[] = {
    mux(177500000, 5, 4115, 1, 0),
    mux(529500000, 5, 4115, 1, 1),
    mux(536500000, 0, 0, 0, 1),
    mux(543500000, 4, 4116, 9, 1),
    mux(550500000, 6, 4116, 9, 1),
    mux(557500000, 3, 4117, 2, 1),
  };
  int doomed[8];
  const int count = channel_scan_duplicates(muxes, 6, doomed);
  expect(count == 3, test, "three new muxes go");
  expect(doomed[0] == 1, test, "a new copy of a kept mux goes");
  expect(doomed[1] == 2, test, "a new mux with no services goes");
  expect(doomed[2] == 3, test, "of two new copies, the one with fewer services goes");
  const struct channel_scan_mux old_copies[] = {
    mux(177500000, 5, 4115, 1, 0), mux(529500000, 6, 4115, 1, 0),
  };
  expect(channel_scan_duplicates(old_copies, 2, doomed) == 0, test, "muxes from before stay");
}

static void test_leftover_broadcasts(void) {
  const char *test = "leftovers of a scan";
  const int64_t began = 1798747445;
  struct channel_scan_mux ten = mux(219500000, 26, 4116, 1538, 0);
  ten.scanned_ok = 1;
  ten.scanned_at = began + 300;
  const struct channel_scan_service bare = {544, 0, ""};
  const struct channel_scan_service unnumbered = {1, 0, "SBS ONE HD"};
  const struct channel_scan_service real = {1569, 10, "10 HD"};
  const int64_t ghosts = 1798696480;
  expect(channel_scan_leftover(&bare, ghosts, 1, began, &ten) &&
    channel_scan_leftover(&unnumbered, ghosts, 1, began, &ten), test, "the 17 of the first box");
  expect(channel_scan_leftover(&bare, began + 100, 0, began, &ten), test, "no name and no number");
  expect(channel_scan_leftover(&unnumbered, began - 1, 1, began, &ten), test,
    "a name without a number, seen before the scan");
  expect(!channel_scan_leftover(&unnumbered, began, 1, began, &ten), test, "seen in the scan");
  expect(!channel_scan_leftover(&unnumbered, began - 1, 0, began, &ten), test,
    "a frequency with no numbers at all");
  expect(!channel_scan_leftover(&real, began - 3600, 1, began, &ten), test,
    "a numbered broadcast with a time of the last hour");
  expect(channel_scan_leftover(&real, ghosts, 1, began, &ten), test, "a numbered one of 14 hours ago");
  expect(channel_scan_leftover(&unnumbered, ten.scanned_at - 901, 1, 0, &ten) &&
    !channel_scan_leftover(&unnumbered, ten.scanned_at - 900, 1, 0, &ten), test,
    "without a scan of our own the last scan of TVHeadend counts");
  ten.scan_failed = 1;
  expect(channel_scan_leftover(&real, began + 100, 1, began, &ten), test, "a failed frequency");
}

static void test_same_station(void) {
  const char *test = "same station";
  const struct channel_scan_service bold = {1573, 12, "10 Bold"};
  const struct channel_scan_service shouted = {1700, 0, "10 BOLD"};
  const struct channel_scan_service canberra = {1701, 12, "10 BOLD Canberra"};
  const struct channel_scan_service other = {1573, 13, "10 Bold +1"};
  const struct channel_scan_service bare = {1, 0, ""};
  expect(channel_scan_same_station(&bold, &shouted), test, "one name in other letters");
  expect(channel_scan_same_station(&bold, &canberra), test, "one number with a local name");
  expect(!channel_scan_same_station(&bold, &other), test, "another name and number");
  expect(!channel_scan_same_station(&bare, &bare), test, "nothing to compare");
}

static void test_left_the_air(void) {
  const char *test = "off air";
  const int64_t scan = 1798624041;
  struct channel_scan_mux one = mux(177500000, 5, 4115, 1, 0);
  one.scanned_ok = 1;
  one.scanned_at = scan;
  expect(!channel_scan_left_the_air(scan - 2 * 3600, &one), test, "two hours old is a live time");
  expect(!channel_scan_left_the_air(scan - 3 * 3600, &one), test, "three hours is not enough");
  expect(channel_scan_left_the_air(scan - 3 * 3600 - 1, &one), test, "more than three hours is");
  expect(!channel_scan_left_the_air(0, &one), test, "a broadcast with no time is not judged");
  one.scanned_ok = 0;
  expect(!channel_scan_left_the_air(scan - 86400, &one), test, "a failed scan proves nothing");
  expect(channel_scan_seen_together(scan - 5, scan), test, "seen in one scan");
  expect(!channel_scan_seen_together(scan - 6, scan), test, "seen before the other came");
}

static void test_worst_case(void) {
  const char *test = "worst case";
  const int stages = 2 * CHANNEL_SCAN_SCAN_SECONDS + 2 * CHANNEL_SCAN_NUMBER_SECONDS +
    CHANNEL_SCAN_COMPARE_SECONDS + CHANNEL_SCAN_HOME_SECONDS + CHANNEL_SCAN_ARRIVAL_SECONDS +
    CHANNEL_SCAN_TUNER_WAIT_SECONDS +
    CHANNEL_SCAN_MOVE_SECONDS +
    CHANNEL_SCAN_MAP_SECONDS + CHANNEL_SCAN_TIDY_SECONDS;
  expect(channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_CHECKING_FREQUENCIES, 10) ==
    (10 + CHANNEL_SCAN_OFFSET_LIMIT * CHANNEL_SCAN_OFFSETS) * CHANNEL_SCAN_LOCK_SECONDS + stages,
    test, "locks, frequencies beside the centre, two scans and mapping");
  expect(channel_scan_worst_case_seconds(UI_CHANNEL_SCAN_SCANNING, 10) == stages, test,
    "frequency checks are done");
}

static void test_leftovers(void) {
  const char *test = "leftovers";
  struct channel_scan_mux muxes[] = {
    mux(177500000, 5, 4115, 1, 0),
    mux(529500000, 5, 4115, 1, 0),
    mux(536500000, 0, 0, 0, 0),
    mux(543500000, 4, 4116, 9, 0),
  };
  muxes[1].channels = 0;
  muxes[2].channels = 0;
  muxes[3].channels = 0;
  int doomed[8];
  const int count = channel_scan_duplicates(muxes, 4, doomed);
  expect(count == 2 && doomed[0] == 1 && doomed[1] == 2, test,
    "a cut-short scan leaves copies and empty muxes, and they go");
  expect(channel_scan_unsettled(&muxes[3]), test, "a leftover with services gets mapped");
  expect(!channel_scan_unsettled(&muxes[0]), test, "a mux with channels is settled");
}

static void test_weak_reading(void) {
  const char *test = "weak reading";
  struct channel_scan_reading now = reading(49, 0);
  expect(channel_scan_weak(&now), test, "49% is weak");
  now.clean_samples = CHANNEL_SCAN_CLEAN_SAMPLES - 1;
  expect(channel_scan_weak(&now) && !channel_scan_faint(&now), test, "also after two clean samples");
  now.clean_samples = CHANNEL_SCAN_CLEAN_SAMPLES;
  expect(!channel_scan_weak(&now) && channel_scan_faint(&now), test,
    "three clean samples let a 49% group in, with its mark");
  now.errors = 1;
  expect(channel_scan_weak(&now) && !channel_scan_faint(&now), test, "errors keep it out");
  now = reading(50, 0);
  expect(!channel_scan_weak(&now) && !channel_scan_faint(&now), test, "50% is strong");
  now = reading(94, 1);
  expect(channel_scan_weak(&now), test, "errors make a strong signal weak");
  now = reading(94, CHANNEL_SCAN_UNREADABLE);
  expect(channel_scan_weak(&now), test, "a stream that cannot be read is weak");
  now = (struct channel_scan_reading){0};
  expect(!channel_scan_weak(&now), test, "a missing reading never skips a group");
  now = reading(20, 5);
  now.locked = 0;
  expect(!channel_scan_weak(&now), test, "no lock is no signal, not a weak one");
}

static void test_better_reading(void) {
  const char *test = "better reading";
  const struct channel_scan_reading burst = reading(94, 3);
  const struct channel_scan_reading clean = reading(93, 0);
  const struct channel_scan_reading worse = reading(94, 9);
  struct channel_scan_reading none = {0};
  expect(channel_scan_better(&burst, &clean).errors == 0, test, "one burst does not skip a group");
  expect(channel_scan_better(&clean, &burst).errors == 0, test, "the order does not matter");
  expect(channel_scan_better(&burst, &worse).errors == 3, test, "fewer errors win");
  const struct channel_scan_reading unreadable = reading(94, CHANNEL_SCAN_UNREADABLE);
  expect(channel_scan_better(&unreadable, &worse).errors == 9, test, "an error count beats none");
  expect(channel_scan_better(&worse, &unreadable).errors == 9, test, "in either order");
  expect(channel_scan_better(&burst, &none).errors == 3, test, "a lost second reading is ignored");
}

static void test_weak_groups_set_aside(void) {
  const char *test = "set aside";
  struct channel_scan_mux muxes[4] = {
    mux(177500000, 8, 4115, 1282, 1),
    mux(536500000, 4, 12802, 768, 1),
    mux(557500000, 0, 0, 0, 1),
    mux(226500000, 16, 4112, 545, 0),
  };
  muxes[1].weak = 1;
  muxes[2].weak = 1;
  int out[8];
  expect(channel_scan_duplicates(muxes, 4, out) == 0, test, "weak groups are not leftovers");
  const int count = channel_scan_set_aside(muxes, 4, out);
  expect(count == 2 && out[0] == 1 && out[1] == 2, test,
    "both weak groups are set aside, with or without services");
  expect(channel_scan_mapped(muxes, COUNT_OF(muxes), 0), test, "the strong new group is added");
  expect(!channel_scan_mapped(muxes, COUNT_OF(muxes), 1), test, "a weak group is never added by the scan");
  muxes[1].added_now = 0;
  expect(!channel_scan_mapped(muxes, COUNT_OF(muxes), 1), test, "nor by the clean-up after a restart");
}

static void test_new_channels_on_used_frequency(void) {
  const char *test = "new channels on a used frequency";
  struct channel_scan_mux seven = mux(177500000, 9, 4115, 1284, 0);
  seven.channels = 8;
  expect(channel_scan_mapped(&seven, 1, 0), test, "a channel that a broadcaster adds is added");
  seven.scanned_ok = 0;
  expect(!channel_scan_mapped(&seven, 1, 0), test, "nothing is added from a scan that failed");
  seven.scanned_ok = 1;
  seven.moved_away = 1;
  expect(!channel_scan_mapped(&seven, 1, 0), test, "nor from a copy that lost its channels");
  seven.moved_away = 0;
  seven.left_alone = 1;
  expect(!channel_scan_mapped(&seven, 1, 0), test, "nor from a copy that is left alone");
  const int64_t now = 1798553332;
  expect(channel_scan_on_air(now - 2 * 3600, now), test, "a channel seen 2 hours ago is on air");
  expect(!channel_scan_on_air(now - 7 * 86400, now), test, "one last seen a week ago is not");
  expect(channel_scan_on_air(0, now), test, "a missing time never hides a channel");
}

static void test_weak_copies(void) {
  const char *test = "weak copies";
  struct channel_scan_mux muxes[3] = {
    mux(536500000, 14, 12802, 768, 1),
    mux(184500000, 4, 12802, 768, 1),
    mux(557500000, 14, 12802, 768, 1),
  };
  muxes[0].weak = 1;
  int out[8];
  int count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 1 && out[0] == 0, test,
    "the strong copy stays, even when the weak copy lists more services");
  expect(channel_scan_set_aside(muxes, 2, out) == 0, test, "a copy is not listed as weak");
  muxes[2].weak = 1;
  muxes[1].scanned_ok = 0;
  muxes[1].services = 0;
  muxes[1].onid = 0;
  muxes[1].tsid = 0;
  count = channel_scan_set_aside(muxes, 3, out);
  expect(count == 1 && out[0] == 0, test, "two weak copies are listed once");
}

static void test_bad_weather(void) {
  const char *test = "bad weather";
  struct channel_scan_mux muxes[3] = {
    mux(184500000, 14, 12802, 768, 0),
    mux(177500000, 8, 4115, 1282, 0),
    mux(536500000, 14, 12802, 768, 1),
  };
  muxes[0].scanned_ok = 0;
  muxes[1].services = 2;
  muxes[2].weak = 1;
  int out[8];
  int count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 0, test, "groups with channels stay when a scan of them fails");
  count = channel_scan_duplicates(muxes, 3, out);
  expect(count == 1 && out[0] == 2, test,
    "a weak copy goes when its channels are in the list already");
  muxes[0].weak = 1;
  muxes[1].weak = 1;
  muxes[1].added_now = 1;
  count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 0, test, "a group with channels is never deleted, whatever its marks");
  expect(channel_scan_set_aside(muxes, 2, out) == 0, test, "and never set aside");
}

static void test_two_transmitters(void) {
  const char *test = "two transmitters";
  struct channel_scan_mux muxes[4] = {
    mux(578500000, 14, 3202, 330, 0),
    mux(571500000, 8, 1013, 504, 0),
    mux(184500000, 14, 3202, 330, 1),
    mux(177500000, 8, 1013, 504, 1),
  };
  muxes[0].quality = measured(56, 3, 0, 65);
  muxes[1].quality = measured(56, 3, 0, 20);
  muxes[2].quality = measured(90, 3, 0, 0);
  muxes[3].quality = measured(90, 3, 0, 0);
  int copies[8];
  const int count = channel_scan_copies_of(muxes, 4, 1, copies);
  expect(count == 2 && copies[0] == 1 && copies[1] == 3, test, "7 is on 571.5 and 177.5 MHz");
  expect(channel_scan_best_copy(muxes, copies, count) == 3, test, "177.5 MHz is the best copy");
  expect(channel_scan_clearly_better(&muxes[3].quality, &muxes[1].quality), test,
    "90% with no errors is clearly better than 56% with 20 errors in the hour");
  expect(channel_scan_clearly_better(&muxes[2].quality, &muxes[0].quality), test,
    "and than 56% with 65 errors, for SBS");
  expect(!channel_scan_clearly_better(&muxes[1].quality, &muxes[3].quality), test,
    "channels never move back");
}

static void test_faint_copies(void) {
  const char *test = "clean weak copies";
  struct channel_scan_mux muxes[2] = {
    mux(536500000, 14, 12802, 768, 1),
    mux(184500000, 4, 12802, 768, 1),
  };
  const int copies[2] = {0, 1};
  muxes[0].faint = 1;
  expect(channel_scan_best_copy(muxes, copies, 2) == 1, test,
    "a strong copy wins before a measurement, with fewer services too");
  muxes[0].quality = measured(45, 3, 0, 0);
  muxes[1].quality = measured(54, 3, 1, 0);
  expect(channel_scan_best_copy(muxes, copies, 2) == 1, test,
    "and after one, with one bad sample of three");
  muxes[1].quality = measured(54, 3, 2, 0);
  expect(channel_scan_best_copy(muxes, copies, 2) == 0, test,
    "a copy with errors most of the time is not strong");
  expect(!channel_scan_poor(&muxes[0].quality), test, "three clean samples at 45% are good enough");
  const struct channel_scan_quality short_look = measured(45, 2, 0, 0);
  expect(channel_scan_poor(&short_look), test, "two are not");
  const struct channel_scan_quality one_bad = measured(45, 4, 1, 0);
  expect(channel_scan_poor(&one_bad), test, "and one bad sample keeps a 45% copy out");
}

static void test_better_copy(void) {
  const char *test = "clearly better";
  const struct channel_scan_quality clean = measured(90, 3, 0, 0);
  struct channel_scan_quality now = measured(71, 3, 0, 0);
  expect(!channel_scan_clearly_better(&clean, &now), test, "19 points are not enough");
  now = measured(70, 3, 0, 0);
  expect(channel_scan_clearly_better(&clean, &now), test, "20 points are enough");
  now = measured(80, 3, 0, UI_SIGNAL_MANY_ERRORS);
  expect(channel_scan_clearly_better(&clean, &now), test, "10 points and many errors in an hour");
  now.bursts_last_hour = 1;
  expect(!channel_scan_clearly_better(&clean, &now), test, "10 points and one short burst");
  struct channel_scan_quality hit_once = measured(90, 3, 0, 50);
  now = measured(56, 3, 0, 0);
  expect(!channel_scan_clearly_better(&hit_once, &now), test, "a copy that breaks up is no better");
  hit_once.bursts_last_hour = 1;
  expect(channel_scan_clearly_better(&hit_once, &now), test, "one burst does not rule it out");
  now = measured(80, 3, 0, UI_SIGNAL_MANY_ERRORS - 1);
  expect(!channel_scan_clearly_better(&clean, &now), test, "10 points and a few errors");
  now = measured(92, 3, 2, 0);
  expect(channel_scan_clearly_better(&clean, &now), test, "errors in most samples");
  now = measured(92, 3, 1, 0);
  expect(!channel_scan_clearly_better(&clean, &now), test, "errors in one sample");
  now = measured(56, 3, 0, 65);
  const struct channel_scan_quality near = measured(60, 3, 0, 0);
  expect(!channel_scan_clearly_better(&near, &now), test, "4 points stay, errors or not");
  const struct channel_scan_quality one_burst = measured(90, 4, 1, 0);
  expect(channel_scan_clearly_better(&one_burst, &now), test, "one bad sample of four is luck");
  const struct channel_scan_quality two_rounds = measured(90, 2, 0, 0);
  expect(!channel_scan_clearly_better(&two_rounds, &now), test, "two clean samples prove nothing");
  const struct channel_scan_quality low = measured(49, 3, 0, 0);
  now = measured(10, 3, 3, 900);
  expect(!channel_scan_clearly_better(&low, &now), test, "a weak copy never takes over");
  now = measured(0, 0, 0, 65);
  expect(!channel_scan_clearly_better(&clean, &now), test, "nothing moves without a measurement");
}

static void test_rounds_needed(void) {
  const char *test = "rounds";
  const struct channel_scan_quality in_use = measured(56, 1, 0, 0);
  struct channel_scan_quality other = measured(90, 1, 0, 0);
  expect(channel_scan_undecided(&other, &in_use), test, "one good sample does not decide");
  other = measured(60, 1, 0, 0);
  expect(!channel_scan_undecided(&other, &in_use), test, "about the same ends the comparison");
  other = measured(90, 3, 0, 0);
  expect(!channel_scan_undecided(&other, &in_use), test, "three clean samples end it");
  other = measured(90, 3, 1, 0);
  expect(channel_scan_undecided(&other, &in_use), test, "one bad sample asks for a fourth");
  other = measured(90, 2, 2, 0);
  expect(!channel_scan_undecided(&other, &in_use), test, "two bad samples end it");
  struct channel_scan_quality read = {0};
  const struct channel_scan_reading busy = {0};
  const struct channel_scan_reading lost = {.tuner_found = 1};
  const struct channel_scan_reading good = reading(90, 0);
  channel_scan_add_round(&read, &busy);
  expect(read.rounds == 0, test, "a busy tuner is no sample");
  channel_scan_add_round(&read, &lost);
  channel_scan_add_round(&read, &good);
  expect(read.rounds == 2 && read.bad_rounds == 1 && channel_scan_strength(&read) == 90, test,
    "a lost signal is a bad sample and does not change the strength");
}

static void test_new_copies(void) {
  const char *test = "new copies";
  struct channel_scan_mux muxes[2] = {
    mux(571500000, 8, 1013, 504, 1), mux(177500000, 8, 1013, 504, 1),
  };
  int out[4];
  int count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 1 && out[0] == 0, test, "a tie goes to the lower frequency, not to the newest");
  muxes[0].quality = measured(56, 3, 0, 0);
  muxes[0].services = 14;
  muxes[1].quality = measured(90, 3, 1, 0);
  count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 1 && out[0] == 0, test, "strength counts before services");
  muxes[1].quality = measured(90, 3, 2, 0);
  count = channel_scan_duplicates(muxes, 2, out);
  expect(count == 1 && out[0] == 1, test, "errors in most samples count before strength");
}

static void test_after_a_move(void) {
  const char *test = "after a move";
  struct channel_scan_mux muxes[2] = {
    mux(571500000, 8, 1013, 504, 0), mux(177500000, 8, 1013, 504, 1),
  };
  int out[4];
  expect(channel_scan_duplicates(muxes, 2, out) == 1 && out[0] == 1, test,
    "a cut before the move drops the new copy");
  muxes[1].added_now = 0;
  muxes[0].channels = 3;
  muxes[1].channels = 5;
  expect(!channel_scan_duplicates(muxes, 2, out) && !channel_scan_set_aside(muxes, 2, out), test,
    "a cut halfway keeps both");
  muxes[1].added_now = 1;
  expect(channel_scan_mapped(muxes, COUNT_OF(muxes), 1), test,
    "a cut halfway still adds what only the new copy has");
  muxes[1].added_now = 0;
  muxes[0].channels = 0;
  expect(channel_scan_duplicates(muxes, 2, out) == 1 && out[0] == 0, test,
    "a cut after the move drops the old copy");
  muxes[0].moved_away = 1;
  expect(!channel_scan_duplicates(muxes, 2, out) && !channel_scan_mapped(muxes, COUNT_OF(muxes), 0), test,
    "during the scan the old copy waits, and its channels are not added again");
}

static void test_both_copies_listed(void) {
  const char *test = "both copies listed";
  struct channel_scan_mux muxes[4] = {
    mux(184500000, 14, 3202, 330, 0),
    mux(578500000, 14, 3202, 330, 0),
    mux(571500000, 8, 1013, 504, 0),
    mux(177500000, 9, 1013, 504, 1),
  };
  muxes[0].quality = measured(86, 3, 0, 0);
  muxes[1].quality = measured(55, 3, 3, 3486);
  muxes[1].scanned_ok = 0;
  muxes[2].quality = measured(56, 3, 3, 5000);
  muxes[2].scanned_ok = 0;
  muxes[3].quality = measured(86, 3, 0, 0);
  int copies[8];
  expect(channel_scan_copies_of(muxes, 4, 0, copies) == 2, test,
    "a copy that failed this scan is still compared");
  expect(channel_scan_best_copy(muxes, copies, 2) == 0 &&
    channel_scan_clearly_better(&muxes[0].quality, &muxes[1].quality), test,
    "SBS goes from 578.5 to 184.5 MHz, which has the same channels already");
  expect(channel_scan_clearly_better(&muxes[3].quality, &muxes[2].quality), test,
    "7 goes from 571.5 to 177.5 MHz");
  int out[4];
  muxes[3].quality = (struct channel_scan_quality){0};
  expect(channel_scan_duplicates(muxes, 4, out) == 1 && out[0] == 3, test,
    "with no measurement a second copy is never listed beside the first");
}

static void test_no_turns(void) {
  const char *test = "no turns";
  const struct channel_scan_quality troubled = measured(66, 3, 0, 40);
  const struct channel_scan_quality now = measured(56, 3, 0, 40);
  expect(!channel_scan_clearly_better(&troubled, &now), test,
    "a copy with many errors in the hour never takes over");
  expect(!channel_scan_undecided(&troubled, &now), test, "and is not read again");
  struct channel_scan_mux muxes[2] = {
    mux(184500000, 14, 3202, 330, 0), mux(578500000, 14, 3202, 330, 0),
  };
  muxes[0].quality = measured(86, 3, 0, 0);
  muxes[1].quality = measured(84, 3, 0, 0);
  expect(channel_scan_can_take_over(&muxes[0], &muxes[1]), test,
    "two good copies in the list become one");
  const int copies[2] = {0, 1};
  muxes[0].channels = 9;
  expect(!channel_scan_can_take_over(&muxes[0], &muxes[1]), test,
    "a copy with fewer channels that is only as good takes none");
  expect(channel_scan_best_copy(muxes, copies, 2) == 1 &&
    channel_scan_can_take_over(&muxes[1], &muxes[0]), test,
    "the copy with more channels takes them, so the two still become one");
  muxes[1].quality = measured(56, 3, 0, 65);
  expect(channel_scan_can_take_over(&muxes[0], &muxes[1]), test,
    "a clearly better copy with fewer channels still takes over");
  muxes[1].quality = measured(84, 3, 0, 0);
  muxes[0].channels = 0;
  expect(!channel_scan_can_take_over(&muxes[0], &muxes[1]), test,
    "a new copy that is only as good stays out");
}

static void test_ids(void) {
  const char *test = "ids";
  struct channel_scan_mux muxes[2] = {mux(177500000, 8, 0, 0, 1), mux(571500000, 8, 0, 0, 1)};
  int out[4];
  expect(!channel_scan_duplicates(muxes, 2, out), test, "0:0 is no proof of the same channels");
  muxes[0].tsid = muxes[1].tsid = 65535;
  expect(!channel_scan_duplicates(muxes, 2, out), test, "nor is an unread id");
}

static void test_pairs(void) {
  const char *test = "pairs";
  const struct channel_scan_service listed = {1, 7, "7 Local"};
  const struct channel_scan_service copies[] = {
    {1, 7, "7 City"}, {1, 0, "7 Local"}, {1, 0, "7 City"}, {1, 6, "7 City"}, {2, 7, "7 Local"},
  };
  const enum channel_scan_pairing wanted[] = {
    CHANNEL_SCAN_SAME_SERVICE, CHANNEL_SCAN_SAME_SERVICE, CHANNEL_SCAN_UNSURE_SERVICE,
    CHANNEL_SCAN_DIFFERENT_SERVICE, CHANNEL_SCAN_DIFFERENT_SERVICE,
  };
  for (int i = 0; i < COUNT_OF(copies); i++) {
    expect(channel_scan_pair(&listed, &copies[i]) == wanted[i] &&
      channel_scan_pair(&copies[i], &listed) == wanted[i], test, copies[i].name);
  }
  const struct channel_scan_service unnumbered = {1, 0, "7 Local"};
  expect(channel_scan_pair(&unnumbered, &copies[2]) == CHANNEL_SCAN_DIFFERENT_SERVICE, test,
    "a network with no numbers keeps its names apart");
}

static void test_moved_house(void) {
  const char *test = "moved house";
  struct channel_scan_mux muxes[] = {
    mux(177500000, 8, 4115, 1282, 0), mux(226500000, 16, 4112, 545, 0),
    mux(557500000, 16, 4112, 561, 1),
  };
  muxes[0].scanned_ok = muxes[1].scanned_ok = 0;
  const struct channel_scan_reading none = {.tuner_found = 1};
  const struct channel_scan_reading strong = reading(80, 0);
  struct channel_scan_reading readings[] = {none, none, strong};
  expect(channel_scan_moved_house(muxes, readings, 3), test,
    "no old frequency locks and a new one is strong");
  readings[1] = reading(30, 900);
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "one old one still locks, badly");
  readings[1] = none;
  readings[1].half_locked = 1;
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "or shows a carrier");
  readings[1] = (struct channel_scan_reading){0};
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "or was not read: no tuner");
  readings[1] = none;
  expect(!channel_scan_moved_house(muxes, readings, 2), test, "the aerial is out: nothing new");
  readings[2] = reading(49, 0);
  readings[2].clean_samples = CHANNEL_SCAN_CLEAN_SAMPLES;
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "the new one is only faint");
  readings[2] = reading(80, 1);
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "or has errors");
  readings[2] = strong;
  muxes[0].scanned_ok = 1;
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "TVHeadend read an old one");
  muxes[0].scanned_ok = 0;
  muxes[0].moved_away = muxes[1].moved_away = 1;
  expect(!channel_scan_moved_house(muxes, readings, 3), test, "the channels went to a copy");
}

static struct channel_scan_quality measured(int strength, int rounds, int bad_rounds, int hour) {
  return (struct channel_scan_quality){.rounds = rounds, .bad_rounds = bad_rounds,
    .locked_rounds = rounds, .strength_total = strength * rounds, .errors = bad_rounds,
    .errors_last_hour = hour, .bursts_last_hour = hour};
}

static struct channel_scan_mux mux(uint32_t frequency, int services, int onid, int tsid,
  int added_now) {
  struct channel_scan_mux out;
  memset(&out, 0, sizeof out);
  snprintf(out.uuid, sizeof out.uuid, "mux%u", frequency);
  out.frequency_hz = frequency;
  out.scanned_ok = services > 0;
  out.services = services;
  out.onid = onid;
  out.tsid = tsid;
  out.channels = added_now ? 0 : services;
  out.added_now = added_now;
  return out;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "channel_scan_rules_test %s: %s\n", test, what);
  failures++;
}

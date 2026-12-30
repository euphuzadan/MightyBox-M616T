#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ad_breaks.h"
#include "ad_scan_rules.h"

static int failures;

static void test_parses_silences(void);
static void test_finds_spot_chains(void);
static void test_merges_close_chains(void);
static void test_ignores_programme_silences(void);
static void test_gogglebox_sample(void);
static void test_measured_recordings(void);
static int breaks_in_fixture(const char *name, struct ad_break *breaks, int limit);
static void test_edl_round_trip(void);
static void test_edl_rejects_bad_lines(void);
static void test_index_at(void);
static void test_edl_path(void);
static void test_scan_gates(void);
static void test_heat_hysteresis(void);
static void test_night_turns_at_noon(void);
static void test_while_on(void);
static void test_growing_files(void);
static void test_heat_while_on(void);
static void test_switch_file(void);
static void test_pace(void);
static void test_holds(void);
static void test_order(void);
static void test_carried_skips(void);
static void test_marks_only_grow(void);
static struct ad_scan_inputs on_inputs(enum ad_scan_job job);
static struct ad_scan_inputs idle_inputs(void);
static int near(double a, double b);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_parses_silences();
  test_finds_spot_chains();
  test_merges_close_chains();
  test_ignores_programme_silences();
  test_gogglebox_sample();
  test_measured_recordings();
  test_edl_round_trip();
  test_edl_rejects_bad_lines();
  test_index_at();
  test_edl_path();
  test_scan_gates();
  test_heat_hysteresis();
  test_night_turns_at_noon();
  test_while_on();
  test_growing_files();
  test_heat_while_on();
  test_switch_file();
  test_pace();
  test_holds();
  test_order();
  test_carried_skips();
  test_marks_only_grow();
  if (failures) {
    fprintf(stderr, "ad_breaks_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("ad_breaks_test: ok\n");
  return 0;
}

static void test_parses_silences(void) {
  struct ad_silence silences[4];
  int finished = 0;
  const char text[] = "SILENCE 1.0 1.5\nnoise\nSILENCE 9 8\nSILENCE 20.25 21\nEND 60.0\n";
  const int count = ad_breaks_parse_silences(text, silences, 4, &finished);
  expect(count == 2, "parses_silences", "keeps two valid lines");
  expect(near(silences[1].start, 20.25), "parses_silences", "reads the start");
  expect(finished, "parses_silences", "sees the END line");
  ad_breaks_parse_silences("SILENCE 1 2\n", silences, 4, &finished);
  expect(!finished, "parses_silences", "no END line means the scan did not finish");
}

static void test_finds_spot_chains(void) {
  const struct ad_silence silences[] = {
    {100, 101}, {115.2, 116}, {145.1, 146}, {160, 161}, {400, 401},
  };
  struct ad_break breaks[4];
  const int count = ad_breaks_find(silences, 5, breaks, 4);
  expect(count == 1, "finds_spot_chains", "one break");
  expect(near(breaks[0].start, 100.5) && near(breaks[0].end, 160.5), "finds_spot_chains",
    "break runs from the first to the last spot edge");
}

static void test_merges_close_chains(void) {
  const struct ad_silence silences[] = {
    {0, 1}, {15, 16}, {30, 31}, {70.3, 70.7}, {85.3, 85.7}, {100.3, 100.7},
    {200, 201}, {215, 216}, {230, 231}, {300.3, 300.7}, {315.3, 315.7}, {330.3, 330.7},
  };
  struct ad_break breaks[4];
  const int count = ad_breaks_find(silences, 12, breaks, 4);
  expect(count == 3, "merges_close_chains", "40 s apart joins, 70 s apart does not");
  expect(near(breaks[0].start, 0.5) && near(breaks[0].end, 100.5), "merges_close_chains",
    "joined break runs to the last spot");
  expect(near(breaks[1].start, 200.5) && near(breaks[1].end, 230.5), "merges_close_chains",
    "the third chain stands apart");
}

static void test_ignores_programme_silences(void) {
  const struct ad_silence silences[] = {{10, 10.5}, {37, 37.4}, {200, 200.5}, {215, 215.5}};
  struct ad_break breaks[4];
  expect(ad_breaks_find(silences, 4, breaks, 4) == 0, "ignores_programme_silences",
    "two spots are not a break");
  expect(ad_breaks_find(silences, 0, breaks, 4) == 0, "ignores_programme_silences",
    "no silences, no breaks");
}

static void test_gogglebox_sample(void) {
  const struct ad_silence silences[] = {
    {989.49, 989.92}, {1019.24, 1020.16}, {1049.11, 1050.17}, {1064.19, 1065.19},
    {1079.06, 1080.20}, {1094.12, 1095.16}, {1109.08, 1109.94}, {1139.39, 1139.95},
    {1144.39, 1144.70}, {1161.33, 1164.03}, {1228.50, 1228.92},
  };
  struct ad_break breaks[4];
  const int count = ad_breaks_find(silences, 11, breaks, 4);
  expect(count == 1, "gogglebox_sample", "one break from the recorded silences");
  expect(fabs(breaks[0].start - 989.7) < 0.1 && fabs(breaks[0].end - 1139.67) < 0.1,
    "gogglebox_sample", "matches the measured break");
}

static void test_measured_recordings(void) {
  struct ad_break breaks[AD_BREAK_LIMIT];
  const double gogglebox[][2] = {
    {989.72, 1139.67}, {1729.66, 1924.63}, {2260.74, 2500.42}, {2806.32, 3031.53},
    {3352.80, 3562.59},
  };
  const double block[][2] = {
    {847.86, 1027.67}, {1646.85, 1886.49}, {2276.63, 2426.23}, {2813.93, 2963.56},
    {3329.47, 3509.66},
  };
  const double farmer[][2] = {{1063.19, 1107.93}, {1865.24, 2030.04}, {2684.83, 2969.98}};
  const struct {
    const char *name;
    const double (*expected)[2];
    int count;
  } cases[] = {{"goggle", gogglebox, 5}, {"block", block, 5}, {"farmer", farmer, 3}};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const int count = breaks_in_fixture(cases[i].name, breaks, AD_BREAK_LIMIT);
    expect(count == cases[i].count, "measured_recordings", cases[i].name);
    for (int b = 0; b < count && b < cases[i].count; b++) {
      expect(fabs(breaks[b].start - cases[i].expected[b][0]) < 0.02 &&
        fabs(breaks[b].end - cases[i].expected[b][1]) < 0.02, "measured_recordings",
        cases[i].name);
    }
  }
}

static int breaks_in_fixture(const char *name, struct ad_break *breaks, int limit) {
  char path[128];
  snprintf(path, sizeof path, "freetvboxd/tests/fixtures/ad-silences-%s.txt", name);
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  static char text[65536];
  const size_t size = fread(text, 1, sizeof text - 1, file);
  fclose(file);
  text[size] = 0;
  static struct ad_silence silences[AD_SILENCE_LIMIT];
  int finished = 0;
  const int count = ad_breaks_parse_silences(text, silences, AD_SILENCE_LIMIT, &finished);
  return finished ? ad_breaks_find(silences, count, breaks, limit) : -1;
}

static void test_edl_round_trip(void) {
  const struct ad_break breaks[] = {{989.7, 1139.67}, {1729.66, 1924.63}};
  char text[256];
  expect(!ad_breaks_format_edl(breaks, 2, text, sizeof text), "edl_round_trip", "formats");
  expect(!strcmp(text, "989.70\t1139.67\t3\n1729.66\t1924.63\t3\n"), "edl_round_trip",
    "Kodi commercial lines");
  struct ad_break read[4];
  const int count = ad_breaks_parse_edl(text, read, 4);
  expect(count == 2 && near(read[1].start, 1729.66), "edl_round_trip", "reads back");
  expect(ad_breaks_format_edl(breaks, 2, text, 10), "edl_round_trip", "reports a short buffer");
  expect(!ad_breaks_format_edl(breaks, 0, text, sizeof text) && !text[0], "edl_round_trip",
    "no breaks gives an empty file");
}

static void test_edl_rejects_bad_lines(void) {
  struct ad_break breaks[4];
  const char text[] = "10 5 3\nabc\n20 30 1\n40 50\n45 60 0\n70 80 3\n";
  const int count = ad_breaks_parse_edl(text, breaks, 4);
  expect(count == 2, "edl_rejects_bad_lines", "keeps ordered commercial or cut lines");
  expect(near(breaks[0].start, 40) && near(breaks[1].start, 70), "edl_rejects_bad_lines",
    "skips overlap and mute lines");
}

static void test_index_at(void) {
  const struct ad_break breaks[] = {{100, 200}, {500, 600}};
  expect(ad_breaks_index_at(breaks, 2, 99.9) == -1, "index_at", "before the break");
  expect(ad_breaks_index_at(breaks, 2, 100) == 0, "index_at", "at the start");
  expect(ad_breaks_index_at(breaks, 2, 200) == -1, "index_at", "the end is outside");
  expect(ad_breaks_index_at(breaks, 2, 550) == 1, "index_at", "second break");
}

static void test_edl_path(void) {
  char out[128];
  expect(!ad_breaks_edl_path("/recordings/Show - S01E02.ts", out, sizeof out) &&
    !strcmp(out, "/recordings/Show - S01E02.edl"), "edl_path", "swaps the extension");
  expect(!ad_breaks_edl_path("/recordings/v1.2/Show", out, sizeof out) &&
    !strcmp(out, "/recordings/v1.2/Show.edl"), "edl_path", "dot in a folder name");
  expect(ad_breaks_edl_path("/a/b.ts", out, 6), "edl_path", "reports a short buffer");
}

static void test_scan_gates(void) {
  int hot = 0;
  struct ad_scan_inputs inputs = idle_inputs();
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, "scan_gates", "idle box runs");
  inputs.enabled = 0;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_OFF, "scan_gates", "switch off");
  inputs = idle_inputs();
  inputs.recording_now = 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_RECORDING, "scan_gates", "recording");
  inputs = idle_inputs();
  inputs.next_recording_start = inputs.now + AD_SCAN_RECORDING_LEAD_SECONDS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_RECORDING, "scan_gates",
    "recording starts within 15 min");
  inputs.next_recording_start = inputs.now + AD_SCAN_RECORDING_LEAD_SECONDS + 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, "scan_gates", "recording later");
  inputs = idle_inputs();
  inputs.standing_by = 0;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_AWAKE, "scan_gates", "box awake");
  inputs = idle_inputs();
  inputs.night_cpu_seconds = AD_SCAN_NIGHT_CPU_SECONDS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_BUDGET, "scan_gates", "night budget");
  inputs = idle_inputs();
  inputs.celsius = 0;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HEAT, "scan_gates",
    "unknown temperature waits");
}

static void test_heat_hysteresis(void) {
  int hot = 0;
  struct ad_scan_inputs inputs = idle_inputs();
  inputs.celsius = 87;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, "heat_hysteresis", "87 runs");
  inputs.celsius = 88;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HEAT, "heat_hysteresis", "88 stops");
  inputs.celsius = 83;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HEAT, "heat_hysteresis",
    "83 still waits after a stop");
  inputs.celsius = 82;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, "heat_hysteresis", "82 resumes");
  inputs.celsius = 85;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, "heat_hysteresis",
    "85 runs before any stop");
}

static void test_night_turns_at_noon(void) {
  const long sydney = 11 * 3600;
  const long evening = ad_scan_night_of(1797159600, sydney);
  const long small_hours = ad_scan_night_of(1797159600 + 6 * 3600, sydney);
  const long next_noon = ad_scan_night_of(1797159600 + 17 * 3600, sydney);
  expect(evening == small_hours, "night_turns_at_noon", "evening and 3 am share a night");
  expect(next_noon == evening + 1, "night_turns_at_noon", "noon starts the next night");
}

static void test_while_on(void) {
  const char *name = "while_on";
  int hot = 0;
  struct ad_scan_inputs inputs = on_inputs(AD_SCAN_FINISHED_FILE);
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "runs while the box is on");
  inputs.recording_now = 1;
  inputs.next_recording_start = inputs.now - 600;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "runs beside a recording");
  inputs.next_recording_start = inputs.now + AD_SCAN_ON_LEAD_SECONDS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_RECORDING, name, "waits for a start");
  inputs.next_recording_start = inputs.now + AD_SCAN_ON_LEAD_SECONDS + 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "runs before a later start");
  inputs.game_running = 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_GAME, name, "waits for a game");
  inputs = on_inputs(AD_SCAN_FINISHED_FILE);
  inputs.held = 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HOLD, name, "waits for a hold");
  inputs = on_inputs(AD_SCAN_FINISHED_FILE);
  inputs.making_pictures = 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_PICTURES, name, "waits for pictures");
  inputs = on_inputs(AD_SCAN_FINISHED_FILE);
  inputs.night_cpu_seconds = AD_SCAN_NIGHT_CPU_SECONDS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_BUDGET, name, "keeps the budget");
  inputs.enabled = 0;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_OFF, name, "the setting still turns it off");
}

static void test_growing_files(void) {
  const char *name = "growing_files";
  int hot = 0;
  struct ad_scan_inputs inputs = on_inputs(AD_SCAN_GROWING_FILE);
  inputs.recording_now = 1;
  inputs.next_recording_start = inputs.now + 10;
  inputs.making_pictures = 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "goes along with a recording");
  inputs.mode = AD_SCAN_FOLLOW_ONLY;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "follows in the follow mode");
  inputs.night_cpu_seconds = AD_SCAN_NIGHT_CPU_SECONDS;
  inputs.celsius = AD_SCAN_STOP_CELSIUS - 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name,
    "a busy night of old recordings and a warm box do not stop it");
  inputs.celsius = AD_SCAN_STOP_CELSIUS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HEAT, name, "a hot box does");
  inputs.celsius = 75;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "it goes on when the box is cool");
  inputs.game_running = 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_GAME, name, "a game pauses it");
  inputs.game_running = 0;
  inputs.job = AD_SCAN_FINISHED_FILE;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_RECORDING, name,
    "the follow mode keeps the old rules for finished files");
  inputs.job = AD_SCAN_GROWING_FILE;
  inputs.mode = AD_SCAN_STANDBY_ONLY;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_OFF, name, "the standby mode follows nothing");
}

static void test_heat_while_on(void) {
  const char *name = "heat_while_on";
  int hot = 0;
  struct ad_scan_inputs inputs = on_inputs(AD_SCAN_FINISHED_FILE);
  inputs.celsius = AD_SCAN_ON_STOP_CELSIUS - 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "83 runs");
  inputs.celsius = AD_SCAN_ON_STOP_CELSIUS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HEAT, name, "84 stops");
  inputs.celsius = AD_SCAN_ON_RESUME_CELSIUS + 1;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_WAIT_HEAT, name, "82 still waits");
  inputs.celsius = AD_SCAN_ON_RESUME_CELSIUS;
  expect(ad_scan_decide(&inputs, &hot) == AD_SCAN_RUN, name, "81 resumes");
}

static void test_switch_file(void) {
  const char *name = "switch_file";
  enum ad_scan_mode mode = AD_SCAN_WHILE_ON;
  int pace = 0;
  ad_scan_read_switch(NULL, &mode, &pace);
  expect(mode == AD_SCAN_FOLLOW_ONLY && pace == AD_SCAN_ON_KB_PER_SECOND, name,
    "no file means along with each recording");
  ad_scan_read_switch("on\n", &mode, &pace);
  expect(mode == AD_SCAN_WHILE_ON && pace == AD_SCAN_ON_KB_PER_SECOND, name, "on");
  ad_scan_read_switch("follow 4096\n", &mode, &pace);
  expect(mode == AD_SCAN_FOLLOW_ONLY && pace == 4096, name, "follow with a pace");
  ad_scan_read_switch("on 1", &mode, &pace);
  expect(pace == AD_SCAN_ON_KB_PER_SECOND, name, "a tiny pace is ignored");
  ad_scan_read_switch("maybe", &mode, &pace);
  expect(mode == AD_SCAN_FOLLOW_ONLY, name, "an unknown word changes nothing");
  ad_scan_read_switch("standby\n", &mode, &pace);
  expect(mode == AD_SCAN_STANDBY_ONLY, name, "standby only");
}

static void test_pace(void) {
  struct ad_scan_inputs inputs = idle_inputs();
  expect(ad_scan_pace(&inputs, 4096) == 0, "pace", "full speed in standby");
  inputs.recording_now = 1;
  expect(ad_scan_pace(&inputs, 4096) == 4096, "pace", "slow beside a recording");
  inputs = on_inputs(AD_SCAN_FINISHED_FILE);
  expect(ad_scan_pace(&inputs, 4096) == 4096, "pace", "slow while on");
}

static void test_holds(void) {
  const char *name = "holds";
  struct ad_scan_hold hold = {0};
  struct ad_scan_sight sight = {0};
  expect(!ad_scan_holds(&hold, &sight, 1000), name, "nothing holds a quiet box");
  sight.tunes = 1;
  expect(ad_scan_holds(&hold, &sight, 1250), name, "a tune holds at once");
  expect(ad_scan_holds(&hold, &sight, 1250 + AD_SCAN_TUNE_HOLD_MS - 1), name, "for a while");
  expect(!ad_scan_holds(&hold, &sight, 1250 + AD_SCAN_TUNE_HOLD_MS), name, "and then lets go");
  sight.opening = 1;
  expect(ad_scan_holds(&hold, &sight, 20000), name, "an opening player holds");
  sight.opening = 0;
  expect(!ad_scan_holds(&hold, &sight, 30000), name, "an open player does not");
  sight.should_move = 1;
  for (int at = 30250; at <= 40000; at += 250) {
    sight.pts += 11250;
    expect(!ad_scan_holds(&hold, &sight, at), name, "a moving picture does not hold");
  }
  expect(!ad_scan_holds(&hold, &sight, 41900), name, "a short stand does not hold");
  expect(ad_scan_holds(&hold, &sight, 42000), name, "a picture that stands holds");
  expect(!ad_scan_holds(&hold, &sight, 42000 + AD_SCAN_STALL_HOLD_MS), name,
    "one stand holds one time");
  hold = (struct ad_scan_hold){0};
  sight.tunes = 0;
  sight.pts = 777;
  expect(!ad_scan_holds(&hold, &sight, 1000) && !ad_scan_holds(&hold, &sight, 9000), name,
    "a radio station with an old picture time does not hold");
}

static void test_order(void) {
  const struct ad_scan_candidate newest = {0, 0, 0, 900};
  const struct ad_scan_candidate older = {0, 0, 0, 100};
  const struct ad_scan_candidate seen = {0, 0, 1, 950};
  const struct ad_scan_candidate next = {0, 1, 0, 300};
  const struct ad_scan_candidate after_next = {0, 1, 0, 400};
  const struct ad_scan_candidate playing = {1, 0, 1, 50};
  expect(ad_scan_better(&newest, &older), "order", "newest first");
  expect(ad_scan_better(&older, &seen), "order", "unwatched before watched");
  expect(ad_scan_better(&next, &newest), "order", "the next episode before the newest");
  expect(ad_scan_better(&next, &after_next), "order", "episodes in their order");
  expect(ad_scan_better(&playing, &next), "order", "the one that plays before all");
}

static void test_carried_skips(void) {
  const struct ad_break old[] = {{100, 200}, {500, 560}};
  const struct ad_break fresh[] = {{20, 80}, {100, 200}, {500, 650}};
  expect(ad_breaks_carry_skips(old, 2, 1, fresh, 3) == 2, "carried_skips",
    "a skipped break keeps its mark at its new place");
  expect(ad_breaks_carry_skips(old, 2, 3, fresh, 3) == 2, "carried_skips",
    "a break that grew can be skipped again");
  expect(ad_breaks_carry_skips(NULL, 0, 0, fresh, 3) == 0, "carried_skips", "no old breaks");
}

static void test_marks_only_grow(void) {
  struct ad_silence silences[30];
  struct ad_break before[8];
  int before_count = 0;
  for (int i = 0; i < 30; i++) {
    const double at = i < 12 ? 300 + i * 30 : i < 18 ? 700 + (i - 12) * 30 : 1500 + (i - 18) * 15;
    silences[i] = (struct ad_silence){at, at + 0.4};
  }
  for (int count = 0; count <= 30; count++) {
    struct ad_break now[8];
    const int now_count = ad_breaks_find(silences, count, now, 8);
    expect(now_count >= before_count, "marks_only_grow", "no mark goes away");
    for (int i = 0; i < before_count; i++) {
      expect(near(now[i].start, before[i].start) && now[i].end >= before[i].end,
        "marks_only_grow", "a mark keeps its start");
    }
    memcpy(before, now, sizeof before);
    before_count = now_count;
  }
  expect(before_count == 3, "marks_only_grow", "three breaks at the end");
}

static struct ad_scan_inputs on_inputs(enum ad_scan_job job) {
  struct ad_scan_inputs inputs = idle_inputs();
  inputs.standing_by = 0;
  inputs.mode = AD_SCAN_WHILE_ON;
  inputs.job = job;
  return inputs;
}

static struct ad_scan_inputs idle_inputs(void) {
  return (struct ad_scan_inputs){.enabled = 1, .standing_by = 1, .now = 1797159600,
    .celsius = 75};
}

static int near(double a, double b) {
  return fabs(a - b) < 0.001;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "ad_breaks_test %s: %s\n", test, what);
}

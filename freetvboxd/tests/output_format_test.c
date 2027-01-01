#include <stdio.h>
#include <string.h>
#include "output_format.h"
#include "wrap_points.h"

static int failures;

static void test_automatic_picks_sharpest_listed(void);
static void test_unknown_tv_keeps_current(void);
static void test_manual_choice(void);
static void test_settings_values(void);
static void test_trial_countdown(void);
static void test_trial_wraps(void);
static void test_json(void);
static void test_sixty_hertz(void);
static void test_4k_is_a_choice(void);
static void test_rate_choice(void);
static void test_rate_without_a_resolution(void);
static void test_order_below_4k(void);
static void test_joined_lists(void);
static void test_revert_retries(void);
static void test_formats_none_listed(void);
static void test_listing_of_a_format(void);
static void test_watch_sees_a_late_tv(void);
static void test_watch_sees_a_quick_swap(void);
static void test_watch_reads_until_settled(void);
static struct tv_reading reading_of(const char *model, enum tv_listing p1080);
static struct output_choice at_fifty(enum ui_resolution resolution);
static struct tv_formats tv_listing(enum tv_listing p1080, enum tv_listing i1080,
  enum tv_listing p720);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_automatic_picks_sharpest_listed();
  test_unknown_tv_keeps_current();
  test_manual_choice();
  test_settings_values();
  test_trial_countdown();
  test_trial_wraps();
  test_json();
  test_sixty_hertz();
  test_4k_is_a_choice();
  test_rate_choice();
  test_rate_without_a_resolution();
  test_order_below_4k();
  test_joined_lists();
  test_revert_retries();
  test_formats_none_listed();
  test_listing_of_a_format();
  test_watch_sees_a_late_tv();
  test_watch_sees_a_quick_swap();
  test_watch_reads_until_settled();
  if (failures) {
    fprintf(stderr, "output_format_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("output_format_test: ok\n");
  return 0;
}

static void test_automatic_picks_sharpest_listed(void) {
  const char *test = "automatic";
  const struct tv_formats full_hd = tv_listing(TV_LISTING_YES, TV_LISTING_YES, TV_LISTING_YES);
  const struct tv_formats interlaced = tv_listing(TV_LISTING_NO, TV_LISTING_YES, TV_LISTING_YES);
  const struct tv_formats hd_ready = tv_listing(TV_LISTING_NO, TV_LISTING_NO, TV_LISTING_YES);
  const struct tv_formats nothing = tv_listing(TV_LISTING_NO, TV_LISTING_NO, TV_LISTING_NO);
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &full_hd, TV_SYSTEM_720P_50) ==
    TV_SYSTEM_1080P_50, test, "1080p50 when the TV lists it");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &interlaced, TV_SYSTEM_720P_50) ==
    TV_SYSTEM_1080I_50, test, "1080i50 when 1080p50 is not listed");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &hd_ready, TV_SYSTEM_1080I_50) ==
    TV_SYSTEM_720P_50, test, "720p50 when only 720p50 is listed");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &nothing, TV_SYSTEM_1080P_50) ==
    TV_SYSTEM_720P_50, test, "720p50 when the TV lists none of the 50 Hz formats");
}

static void test_unknown_tv_keeps_current(void) {
  const char *test = "unknown TV";
  const struct tv_formats unknown = {0};
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &unknown, TV_SYSTEM_1080I_50) ==
    TV_SYSTEM_1080I_50, test, "keeps the current 50 Hz format while the TV is not read");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &unknown, 6) == TV_SYSTEM_720P_50, test,
    "replaces a 60 Hz format with 720p50");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_1080P), &unknown, TV_SYSTEM_720P_50) ==
    TV_SYSTEM_1080P_50, test, "uses a saved choice while the TV is not read");
}

static void test_manual_choice(void) {
  const char *test = "manual";
  const struct tv_formats full_hd = tv_listing(TV_LISTING_YES, TV_LISTING_YES, TV_LISTING_YES);
  const struct tv_formats hd_ready = tv_listing(TV_LISTING_NO, TV_LISTING_NO, TV_LISTING_YES);
  expect(output_format_choose(at_fifty(UI_RESOLUTION_1080I), &full_hd, TV_SYSTEM_720P_50) ==
    TV_SYSTEM_1080I_50, test, "saved 1080i wins over automatic 1080p");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_720P), &full_hd, TV_SYSTEM_1080P_50) ==
    TV_SYSTEM_720P_50, test, "saved 720p wins over automatic 1080p");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_1080P), &hd_ready, TV_SYSTEM_720P_50) ==
    TV_SYSTEM_720P_50, test, "saved 1080p falls back when a new TV does not list it");
}

static void test_settings_values(void) {
  const char *test = "settings";
  expect(output_setting_valid(2) == UI_RESOLUTION_1080I, test, "known value kept");
  expect(output_setting_valid(9) == UI_RESOLUTION_AUTOMATIC, test, "unknown value is automatic");
  expect(output_setting_valid(-1) == UI_RESOLUTION_AUTOMATIC, test, "negative is automatic");
  expect(!strcmp(output_setting_key(UI_RESOLUTION_720P), "720p"), test, "key names");
  expect(!strcmp(output_setting_key(UI_RESOLUTION_COUNT), "unchosen"), test, "no choice yet");
  expect(!output_setting_chosen(UI_RESOLUTION_COUNT), test, "no choice means no change");
  expect(output_setting_chosen(UI_RESOLUTION_AUTOMATIC), test, "automatic is a choice");
  expect(!strcmp(output_format_short_name(TV_SYSTEM_1080I_50), "1080i"), test, "short name");
  expect(!strcmp(output_format_name(TV_SYSTEM_2160P_24), "2160p24"), test, "2160p has a name");
  expect(!output_rate_chosen(output_format_rate_of(TV_SYSTEM_2160P_24)), test,
    "2160p is not one of our choices");
  expect(!strcmp(output_format_name(2), "other"), test, "an unknown format");
  for (int system = TV_SYSTEM_2160P_24; system <= TV_SYSTEM_2160P_60; system++) {
    expect(!strcmp(output_format_short_name(system), "4K"), test, "each 2160p format shows as 4K");
  }
  const struct output_choice nothing = {UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT};
  static const int hertz[] = {24, 25, 30, 50, 60};
  for (int i = 0; i < 5; i++) {
    expect(output_shown_hertz(nothing, TV_SYSTEM_2160P_24 + i) == hertz[i], test,
      "each 2160p rate shows as it is");
  }
  expect(output_shown_hertz(nothing, TV_SYSTEM_720P_60) == 60 &&
    output_shown_hertz(nothing, TV_SYSTEM_1080I_50) == 50, test, "the other rates too");
}

static void test_trial_countdown(void) {
  const char *test = "trial";
  struct output_trial trial = {0};
  expect(!output_trial_expired(&trial, 99999), test, "an idle trial never expires");
  output_trial_start(&trial, OUTPUT_QUESTION_RATE, at_fifty(UI_RESOLUTION_AUTOMATIC),
    TV_SYSTEM_720P_50, 1000);
  expect(output_trial_seconds_left(&trial, 1000) == 15, test, "15 seconds at the start");
  expect(output_trial_seconds_left(&trial, 1001) == 15, test, "rounds up part seconds");
  expect(output_trial_seconds_left(&trial, 15000) == 1, test, "1 second near the end");
  expect(!output_trial_expired(&trial, 15999), test, "not expired before 15 seconds");
  expect(output_trial_expired(&trial, 16000), test, "expires at 15 seconds");
  expect(output_trial_seconds_left(&trial, 16000) == 0, test, "0 seconds once expired");
  expect(trial.previous_tv_system == TV_SYSTEM_720P_50, test, "remembers the old format");
}

static void test_trial_wraps(void) {
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    const char *test = wrap_points[i].name;
    const int64_t at = wrap_points[i].ms;
    struct output_trial trial = {0};
    output_trial_start(&trial, OUTPUT_QUESTION_RESOLUTION, at_fifty(UI_RESOLUTION_720P),
      TV_SYSTEM_720P_50, at - 4000);
    expect(!output_trial_expired(&trial, at), test, "4 s across the wrap is not expired");
    expect(output_trial_seconds_left(&trial, at) == 11, test, "11 s left across the wrap");
    expect(output_trial_expired(&trial, at + 12000), test, "16 s across the wrap is expired");
  }
}

static void test_json(void) {
  const char *test = "json";
  const struct output_state state = {
    {UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_COUNT}, TV_SYSTEM_1080P_50, 1920, 1080,
    {{TV_LISTING_UNKNOWN, TV_LISTING_YES, TV_LISTING_YES, TV_LISTING_NO, TV_LISTING_NO},
      {TV_LISTING_UNKNOWN, TV_LISTING_YES, TV_LISTING_NO, TV_LISTING_UNKNOWN, TV_LISTING_YES}},
    0, 1,
  };
  char json[480];
  output_format_json(&state, json, sizeof json);
  const char *wanted = "{\"format\":\"1080p50\",\"tv_system\":13,\"width\":1920,\"height\":1080,"
    "\"setting\":\"automatic\",\"picture_rate\":50,"
    "\"tv_lists\":{\"1080p50\":true,\"1080i50\":true,\"720p50\":false,\"2160p50\":false,"
    "\"1080p60\":true,\"1080i60\":false,\"720p60\":null,\"2160p60\":true},"
    "\"confirming\":0,\"reverting\":1}";
  expect(!strcmp(json, wanted), test, "display object for /status");
  if (strcmp(json, wanted)) fprintf(stderr, "  got %s\n", json);
}

static struct tv_formats tv_listing(enum tv_listing p1080, enum tv_listing i1080,
  enum tv_listing p720) {
  struct tv_formats tv = {0};
  tv.lists[UI_RESOLUTION_1080P] = p1080;
  tv.lists[UI_RESOLUTION_1080I] = i1080;
  tv.lists[UI_RESOLUTION_720P] = p720;
  return tv;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}

static void test_sixty_hertz(void) {
  const char *test = "sixty hertz";
  expect(output_format_sixty_hertz_of(TV_SYSTEM_1080P_50) == TV_SYSTEM_1080P_60, test, "1080p");
  expect(output_format_sixty_hertz_of(TV_SYSTEM_1080I_50) == TV_SYSTEM_1080I_60, test, "1080i");
  expect(output_format_sixty_hertz_of(TV_SYSTEM_720P_50) == TV_SYSTEM_720P_60, test, "720p");
  expect(output_format_sixty_hertz_of(TV_SYSTEM_2160P_50) == TV_SYSTEM_2160P_60, test, "2160p");
  expect(output_format_sixty_hertz_of(14) == -1, test, "2160p24 has no game rate");
  expect(!strcmp(output_format_name(TV_SYSTEM_720P_60), "720p60"), test, "720p60 name");
}

static void test_4k_is_a_choice(void) {
  const char *test = "4K";
  const struct output_choice sixty = {UI_RESOLUTION_2160P, UI_PICTURE_RATE_60};
  struct tv_formats tv = tv_listing(TV_LISTING_YES, TV_LISTING_YES, TV_LISTING_YES);
  tv.lists[UI_RESOLUTION_2160P] = TV_LISTING_YES;
  tv.sixty_lists[UI_RESOLUTION_1080P] = TV_LISTING_YES;
  tv.sixty_lists[UI_RESOLUTION_2160P] = TV_LISTING_YES;
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &tv, TV_SYSTEM_720P_50) ==
    TV_SYSTEM_1080P_50, test, "Automatic stays at 1080p on a 4K TV");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_2160P), &tv, TV_SYSTEM_1080P_50) ==
    TV_SYSTEM_2160P_50, test, "4K at 50 Hz");
  expect(output_format_choose(sixty, &tv, TV_SYSTEM_1080P_50) == TV_SYSTEM_2160P_60, test,
    "4K at 60 Hz");
  tv.sixty_lists[UI_RESOLUTION_2160P] = TV_LISTING_NO;
  expect(output_format_choose(sixty, &tv, TV_SYSTEM_1080P_50) == TV_SYSTEM_1080P_60, test,
    "a saved 4K falls back to 1080p on a TV that does not list it");
  expect(output_setting_valid(4) == UI_RESOLUTION_2160P, test, "the saved number of 4K");
  expect(!strcmp(output_setting_key(UI_RESOLUTION_2160P), "2160p"), test, "key name");
  expect(!strcmp(output_format_short_name(TV_SYSTEM_2160P_60), "4K"), test, "name on the TV");
}

static void test_rate_choice(void) {
  const char *test = "rate";
  const struct output_choice automatic = {UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_60};
  const struct output_choice full_hd = {UI_RESOLUTION_1080P, UI_PICTURE_RATE_60};
  struct tv_formats tv = tv_listing(TV_LISTING_YES, TV_LISTING_YES, TV_LISTING_YES);
  tv.sixty_lists[UI_RESOLUTION_1080P] = TV_LISTING_NO;
  tv.sixty_lists[UI_RESOLUTION_1080I] = TV_LISTING_YES;
  tv.sixty_lists[UI_RESOLUTION_720P] = TV_LISTING_YES;
  expect(output_format_choose(automatic, &tv, TV_SYSTEM_1080P_50) == TV_SYSTEM_1080I_60, test,
    "Automatic picks the sharpest 60 Hz format the TV lists");
  expect(output_format_choose(full_hd, &tv, TV_SYSTEM_1080P_50) == TV_SYSTEM_1080I_60, test,
    "a saved 1080p falls back when the TV does not list it at 60 Hz");
  expect(output_format_wanted(full_hd, &tv, TV_SYSTEM_1080P_50) == TV_SYSTEM_1080P_60, test,
    "a try uses the exact choice");
  const struct tv_formats unknown = {0};
  expect(output_format_choose(automatic, &unknown, TV_SYSTEM_1080P_50) == TV_SYSTEM_1080P_60,
    test, "an unread TV keeps its lines and changes the rate");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &unknown, TV_SYSTEM_1080I_60) ==
    TV_SYSTEM_1080I_50, test, "50 Hz keeps the lines of a 60 Hz format");
  expect(!strcmp(output_format_short_name(TV_SYSTEM_1080P_60), "1080p"), test,
    "the Resolution row keeps its name at 60 Hz");
}

static void test_rate_without_a_resolution(void) {
  const char *test = "rate only";
  const struct tv_formats unknown = {0};
  const struct output_choice nothing = {UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT};
  const struct output_choice sixty = {UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60};
  expect(!output_choice_made(nothing), test, "nothing chosen");
  expect(output_choice_made(sixty), test, "a rate alone is a choice");
  expect(output_format_choose(nothing, &unknown, 14) == 14, test,
    "nothing chosen keeps the format of the box");
  expect(output_choice_rate(nothing, TV_SYSTEM_720P_60) == UI_PICTURE_RATE_60, test,
    "nothing chosen shows the rate in use");
  expect(output_format_choose(sixty, &unknown, TV_SYSTEM_1080I_50) == TV_SYSTEM_1080I_60, test,
    "60 Hz keeps the lines");
  expect(output_format_choose(sixty, &unknown, 2) == TV_SYSTEM_720P_60, test,
    "60 Hz replaces an unknown format with 720p60");
  expect(output_format_wanted(sixty, &unknown, TV_SYSTEM_2160P_50) == TV_SYSTEM_1080P_60, test,
    "a person who tries 60 Hz at 4K sees 1080p60");
  expect(output_format_choose(sixty, &unknown, TV_SYSTEM_2160P_50) == TV_SYSTEM_2160P_50, test,
    "a start does not");
  expect(output_format_choose(nothing, &unknown, 2) == 2, test, "an unknown format stays");
  const struct output_choice automatic = {UI_RESOLUTION_AUTOMATIC, UI_PICTURE_RATE_COUNT};
  expect(output_format_choose(automatic, &unknown, TV_SYSTEM_2160P_50) == TV_SYSTEM_1080P_50, test,
    "Automatic without a list turns 4K into 1080p50");
}

static void test_order_below_4k(void) {
  const char *test = "below 4K";
  const struct output_choice nothing = {UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT};
  const struct output_choice sixty = {UI_RESOLUTION_COUNT, UI_PICTURE_RATE_60};
  struct tv_formats tv = {0};
  tv.lists[UI_RESOLUTION_720P] = TV_LISTING_YES;
  tv.lists[UI_RESOLUTION_1080P] = TV_LISTING_NO;
  tv.sixty_lists[UI_RESOLUTION_1080P] = TV_LISTING_YES;
  static const int fifty_order[] = {TV_SYSTEM_720P_50, TV_SYSTEM_1080P_60, TV_SYSTEM_1080I_50,
    TV_SYSTEM_1080I_60, TV_SYSTEM_720P_60, TV_SYSTEM_1080P_50, 0};
  static const int sixty_order[] = {TV_SYSTEM_1080P_60, TV_SYSTEM_720P_50, TV_SYSTEM_1080I_60,
    TV_SYSTEM_720P_60, TV_SYSTEM_1080I_50, TV_SYSTEM_1080P_50, 0};
  for (int i = 0; i < 7; i++) {
    expect(output_format_below_4k(nothing, &tv, i) == fifty_order[i], test,
      "listed at 50 Hz, listed at 60 Hz, unknown, unlisted");
    expect(output_format_below_4k(sixty, &tv, i) == sixty_order[i], test, "60 Hz first if chosen");
  }
}

static void test_joined_lists(void) {
  const char *test = "joined lists";
  struct tv_reading full = {.connected = 1, .maker = "ABC", .model = "AMPLIFIER"};
  full.formats.lists[UI_RESOLUTION_1080P] = TV_LISTING_YES;
  struct tv_reading brief = full;
  brief.formats.lists[UI_RESOLUTION_1080P] = TV_LISTING_NO;
  brief.formats.lists[UI_RESOLUTION_720P] = TV_LISTING_YES;
  struct tv_reading joined = tv_reading_joined(full, &brief);
  expect(joined.formats.lists[UI_RESOLUTION_1080P] == TV_LISTING_YES &&
    joined.formats.lists[UI_RESOLUTION_720P] == TV_LISTING_YES, test,
    "a format that this TV listed once stays listed");
  const struct tv_reading gone = {0};
  joined = tv_reading_joined(full, &gone);
  expect(joined.formats.lists[UI_RESOLUTION_1080P] == TV_LISTING_YES, test, "a gap changes nothing");
  struct tv_reading nameless = brief;
  nameless.maker[0] = nameless.model[0] = 0;
  joined = tv_reading_joined(full, &nameless);
  expect(joined.formats.lists[UI_RESOLUTION_1080P] == TV_LISTING_YES && joined.model[0], test,
    "a list without a name is of the same TV");
  joined = tv_reading_joined(nameless, &full);
  expect(joined.formats.lists[UI_RESOLUTION_720P] == TV_LISTING_YES &&
    !strcmp(joined.model, "AMPLIFIER"), test, "also when the name comes later");
  snprintf(brief.model, sizeof brief.model, "OTHER");
  joined = tv_reading_joined(full, &brief);
  expect(joined.formats.lists[UI_RESOLUTION_1080P] == TV_LISTING_NO, test,
    "another TV starts a new list");
}

static void test_revert_retries(void) {
  const char *test = "revert";
  struct output_revert revert = {0};
  expect(!output_revert_due(&revert, 99999), test, "nothing to revert");
  output_revert_start(&revert, TV_SYSTEM_1080P_50, 1000);
  expect(output_revert_due(&revert, 1000), test, "the first attempt is at once");
  output_revert_note(&revert, 0, 1000);
  expect(revert.active && !output_revert_due(&revert, 1999), test, "a failure waits");
  expect(output_revert_due(&revert, 2000), test, "then it tries again");
  for (int i = 0; i < 20; i++) output_revert_note(&revert, 0, 2000);
  expect(revert.active, test, "it never gives up");
  expect(output_revert_due(&revert, 2000 + OUTPUT_REVERT_LONGEST_WAIT_MS), test,
    "the wait has a limit");
  output_revert_note(&revert, 1, 50000);
  expect(!revert.active, test, "it stops when the old format is back");
}

static void test_formats_none_listed(void) {
  const char *test = "none listed";
  const struct tv_formats none = tv_formats_trusted(
    tv_listing(TV_LISTING_NO, TV_LISTING_NO, TV_LISTING_NO));
  expect(none.lists[UI_RESOLUTION_720P] == TV_LISTING_UNKNOWN, test,
    "a list with no format at all counts as not read");
  expect(output_format_choose(at_fifty(UI_RESOLUTION_AUTOMATIC), &none, TV_SYSTEM_1080P_50) ==
    TV_SYSTEM_1080P_50, test, "the format stays");
  const struct tv_formats some = tv_formats_trusted(
    tv_listing(TV_LISTING_NO, TV_LISTING_NO, TV_LISTING_YES));
  expect(some.lists[UI_RESOLUTION_1080P] == TV_LISTING_NO, test, "one format is enough to trust it");
  struct tv_formats sixty_only = tv_listing(TV_LISTING_NO, TV_LISTING_NO, TV_LISTING_NO);
  sixty_only.sixty_lists[UI_RESOLUTION_1080P] = TV_LISTING_YES;
  expect(tv_formats_trusted(sixty_only).lists[UI_RESOLUTION_1080P] == TV_LISTING_NO, test,
    "a TV with 60 Hz formats only is trusted");
}

static void test_listing_of_a_format(void) {
  const char *test = "listing of a format";
  struct tv_formats tv = tv_listing(TV_LISTING_NO, TV_LISTING_YES, TV_LISTING_YES);
  tv.sixty_lists[UI_RESOLUTION_720P] = TV_LISTING_NO;
  expect(tv_listing_of(&tv, TV_SYSTEM_1080P_50) == TV_LISTING_NO, test, "1080p50");
  expect(tv_listing_of(&tv, TV_SYSTEM_1080I_50) == TV_LISTING_YES, test, "1080i50");
  expect(tv_listing_of(&tv, TV_SYSTEM_720P_60) == TV_LISTING_NO, test, "720p60");
  expect(tv_listing_of(&tv, -1) == TV_LISTING_UNKNOWN, test, "no format");
}

static void test_watch_sees_a_late_tv(void) {
  const char *test = "late TV";
  const struct tv_reading no_tv = {0};
  const struct tv_reading dell = reading_of("DELL S2400X", TV_LISTING_YES);
  struct tv_watch watch;
  tv_watch_start(&watch, &no_tv, 0);
  expect(!tv_watch_read_due(&watch, 0, 0, 3600000), test, "no reading without a TV");
  expect(tv_watch_read_due(&watch, 1, 0, 3600000), test, "a reading at the connection");
  expect(tv_watch_note(&watch, &dell, 0, 3600000) == TV_CHANGE_CONNECTED, test, "connected");
  expect(tv_watch_note(&watch, &dell, 0, 3601000) == TV_CHANGE_NONE, test, "the same TV");
  expect(tv_watch_read_due(&watch, 0, 0, 3601100), test, "a reading when it goes");
  expect(tv_watch_note(&watch, &no_tv, 0, 3601100) == TV_CHANGE_GONE, test, "gone");
  expect(tv_watch_note(&watch, &no_tv, 1, 3602000) == TV_CHANGE_NONE, test, "still gone");
}

static void test_watch_sees_a_quick_swap(void) {
  const char *test = "quick swap";
  const struct tv_reading old_tv = reading_of("OLD", TV_LISTING_YES);
  const struct tv_reading other_name = reading_of("NEW", TV_LISTING_YES);
  const struct tv_reading other_lists = reading_of("NEW", TV_LISTING_NO);
  struct tv_reading no_sound = other_lists;
  no_sound.hdmi_version = 0;
  struct tv_watch watch;
  tv_watch_start(&watch, &old_tv, 0);
  expect(tv_watch_read_due(&watch, 1, 1, 500), test, "a hotplug event asks for a reading");
  expect(tv_watch_note(&watch, &other_name, 1, 500) == TV_CHANGE_REPLACED, test, "another name");
  expect(tv_watch_note(&watch, &other_lists, 0, 1500) == TV_CHANGE_REPLACED, test, "other formats");
  expect(tv_watch_note(&watch, &no_sound, 0, 2500) == TV_CHANGE_REPLACED, test, "DVI, not HDMI");
  expect(tv_watch_note(&watch, &no_sound, 1, 3500) == TV_CHANGE_NONE, test,
    "a hotplug event of the same TV changes nothing");
}

static void test_watch_reads_until_settled(void) {
  const char *test = "settling";
  const struct tv_reading tv = reading_of("TV", TV_LISTING_YES);
  struct tv_watch watch;
  tv_watch_start(&watch, &tv, 0);
  int readings = 0;
  for (int64_t now = 100; now <= 100000; now += 100) {
    if (!tv_watch_read_due(&watch, 1, 0, now)) continue;
    readings++;
    tv_watch_note(&watch, &tv, 0, now);
  }
  expect(readings == 13, test, "each second for 10 seconds, then twice a minute");
}

static struct tv_reading reading_of(const char *model, enum tv_listing p1080) {
  struct tv_reading tv = {.connected = 1, .hdmi_version = 1, .maker = "ABC"};
  snprintf(tv.model, sizeof tv.model, "%s", model);
  tv.formats = tv_listing(p1080, TV_LISTING_YES, TV_LISTING_YES);
  return tv;
}

static struct output_choice at_fifty(enum ui_resolution resolution) {
  return (struct output_choice){resolution, UI_PICTURE_RATE_50};
}

#include <stdio.h>
#include <string.h>
#include "signal_table.h"
#include "ts_errors.h"

#define PACKET 188
#define HOUR_MS 3600000

static int failures;
static struct ts_errors errors;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static void packet(uint8_t *out, unsigned pid, unsigned counter) {
  memset(out, 0x47, PACKET);
  out[1] = (uint8_t)(pid >> 8);
  out[2] = (uint8_t)pid;
  out[3] = (uint8_t)(0x10 | (counter & 0x0f));
}

static void test_clean_stream(void) {
  ts_errors_reset(&errors);
  uint8_t stream[40 * PACKET];
  for (unsigned i = 0; i < 40; i++) packet(stream + i * PACKET, 100 + i % 2, i / 2 + 9);
  unsigned found = 0;
  for (size_t at = 0; at < sizeof stream; at += 61) {
    const size_t left = sizeof stream - at;
    found += ts_errors_feed(&errors, stream + at, left < 61 ? left : 61);
  }
  expect(found == 0, "a clean stream in small pieces has no errors");
}

static void test_broken_stream(void) {
  ts_errors_reset(&errors);
  uint8_t one[PACKET];
  const unsigned counters[] = {3, 4, 4, 5, 8, 9};
  unsigned found = 0;
  for (size_t i = 0; i < sizeof counters / sizeof counters[0]; i++) {
    packet(one, 257, counters[i]);
    found += ts_errors_feed(&errors, one, sizeof one);
  }
  expect(found == 1, "one gap counts once and a repeated packet does not count");
  packet(one, 257, 10);
  one[1] |= 0x80;
  expect(ts_errors_feed(&errors, one, sizeof one) == 1, "a packet marked bad counts");
  packet(one, 257, 1);
  expect(ts_errors_feed(&errors, one, sizeof one) == 0, "the packet after a bad one starts again");
  packet(one, 257, 7);
  one[3] |= 0x20;
  one[4] = 1;
  one[5] = 0x80;
  expect(ts_errors_feed(&errors, one, sizeof one) == 0, "a marked restart does not count");
  for (unsigned i = 0; i < 3; i++) {
    packet(one, 0x1fff, i * 5);
    expect(ts_errors_feed(&errors, one, sizeof one) == 0, "null packets do not count");
  }
}

static void test_lost_sync(void) {
  ts_errors_reset(&errors);
  uint8_t stream[3 + 2 * PACKET] = {1, 2, 3};
  packet(stream + 3, 5, 0);
  packet(stream + 3 + PACKET, 5, 1);
  expect(ts_errors_feed(&errors, stream, sizeof stream) == 0, "bytes before a packet are skipped");
}

static void test_hour(void) {
  static struct signal_table table;
  struct ui_signal_group group = {.frequency_hz = 177500000};
  expect(!signal_table_fill(&table, &group, 5000) && !group.checked, "nothing read yet");
  signal_table_note_errors(&table, 177500000, 5, 60000);
  signal_table_note_errors(&table, 177500000, 7, 1800000);
  signal_table_note_errors(&table, 191500000, 90, 1800000);
  signal_table_fill(&table, &group, 1800000);
  expect(!group.checked, "errors alone are not a reading");
  signal_table_note_reading(&table, 177500000, 1, 94, 1800000);
  signal_table_fill(&table, &group, 1830000);
  expect(group.checked && group.locked && group.strength_percent == 94, "reading kept");
  expect(group.checked_seconds_ago == 30, "reading age");
  expect(group.errors == 12, "errors of one frequency added");
  signal_table_fill(&table, &group, 60000 + HOUR_MS);
  expect(group.errors == 7, "errors leave after an hour");
  signal_table_note_errors(&table, 177500000, 1, 1800000 + HOUR_MS);
  signal_table_fill(&table, &group, 1800000 + HOUR_MS);
  expect(group.errors == 1, "a reused minute starts from zero");
}

static int damaged_minutes_at(const struct signal_table *table, int64_t now_ms) {
  struct ui_signal_group group = {.frequency_hz = 177500000};
  signal_table_fill(table, &group, now_ms);
  return group.damaged_minutes;
}

static void start_table(struct signal_table *table) {
  memset(table, 0, sizeof *table);
  signal_table_note_reading(table, 177500000, 1, 93, 60000);
}

static void note_burst(struct signal_table *table, int64_t from_ms, int seconds, int each_second) {
  for (int i = 0; i < seconds; i++) {
    signal_table_note_errors(table, 177500000, (unsigned)each_second, from_ms + i * 1000);
  }
}

static void test_good_pictures(void) {
  static struct signal_table table;
  start_table(&table);
  expect(damaged_minutes_at(&table, 60000) == 0, "no errors, no damaged minutes");
  note_burst(&table, 300000, 1, 37);
  signal_table_note_errors(&table, 177500000, 1, 900000);
  signal_table_note_errors(&table, 177500000, 2, 2700000);
  expect(damaged_minutes_at(&table, 2700000) == 0, "40 errors in an hour are no damage");
  start_table(&table);
  signal_table_note_errors(&table, 177500000, 1, 235000);
  note_burst(&table, 285000, 30, 7);
  for (int i = 0; i < 30; i++) {
    signal_table_note_errors(&table, 177500000, 1, 400000 + i * 60000);
  }
  expect(damaged_minutes_at(&table, 2200000) == 1, "a burst of 30 seconds counts once");
}

static void test_damaged_minutes(void) {
  static struct signal_table table;
  start_table(&table);
  for (int minute = 1; minute < 60; minute++) note_burst(&table, minute * 60000, 1, 59);
  expect(damaged_minutes_at(&table, 3590000) == 0, "59 errors in each minute are no damage");
  start_table(&table);
  note_burst(&table, 600000, 1, 59);
  note_burst(&table, 659000, 1, 1);
  expect(damaged_minutes_at(&table, 659000) == 1, "60 errors in a minute are damage");
  note_burst(&table, 660000, 1, 500);
  expect(damaged_minutes_at(&table, 660000) == 1, "more errors in the next minute count once");
  note_burst(&table, 719000, 1, 60);
  expect(damaged_minutes_at(&table, 719000) == 2, "damage a minute later counts again");
  expect(damaged_minutes_at(&table, 659000 + HOUR_MS) == 1, "a damaged minute leaves in an hour");
  start_table(&table);
  note_burst(&table, 600000, 180, 2);
  expect(damaged_minutes_at(&table, 780000) >= 2, "120 errors a minute are damage");
}

static void test_samples(void) {
  static struct signal_table table;
  struct ui_signal_group group = {.frequency_hz = 177500000};
  start_table(&table);
  signal_table_note_sample(&table, 177500000, 2, 3000, 600000);
  signal_table_note_sample(&table, 177500000, 2, 3000, 700000);
  expect(damaged_minutes_at(&table, 700000) == 0, "2 errors in 3 seconds are no damage");
  signal_table_note_sample(&table, 177500000, 3, 3000, 800000);
  signal_table_note_sample(&table, 177500000, 3, 3000, 900000);
  signal_table_fill(&table, &group, 900000);
  expect(group.damaged_minutes == 2, "3 errors in 3 seconds are 60 a minute");
  expect(group.errors == 10, "a sample adds only the errors it counted");
}

static struct ui_signal_group group_at(const struct signal_table *table, int64_t now_ms) {
  struct ui_signal_group group = {.frequency_hz = 177500000};
  signal_table_fill(table, &group, now_ms);
  return group;
}

static void test_bursts(void) {
  static struct signal_table table;
  start_table(&table);
  signal_table_note_errors(&table, 177500000, 6, 1012310);
  signal_table_note_errors(&table, 177500000, 5, 1012320);
  signal_table_note_errors(&table, 177500000, 2, 1012394);
  struct ui_signal_group group = group_at(&table, 1013000);
  expect(group.errors == 13, "13 errors in 84 ms are all counted");
  expect(!ui_signal_unsteady(&group), "but one short burst is not an unsteady signal");
  start_table(&table);
  for (int i = 0; i < 25; i++) signal_table_note_errors(&table, 177500000, 1, 700000 + i * 100);
  group = group_at(&table, 702400);
  expect(ui_signal_unsteady(&group), "errors that go on count within 3 seconds");
  start_table(&table);
  for (int i = 0; i < 3; i++) signal_table_note_errors(&table, 177500000, 5, 600000 + i * 900000);
  group = group_at(&table, 2400000);
  expect(ui_signal_unsteady(&group), "three breaks over half an hour count");
  group = group_at(&table, 600000 + HOUR_MS);
  expect(!ui_signal_unsteady(&group), "a burst leaves after an hour");
}

static void test_many_frequencies(void) {
  static struct signal_table table;
  for (int i = 0; i < 3 * UI_SIGNAL_GROUPS; i++) {
    signal_table_note_reading(&table, 100000000 + (uint32_t)i, 1, 80, 1000 + i);
  }
  struct ui_signal_group newest = {.frequency_hz = 100000000 + 3 * UI_SIGNAL_GROUPS - 1};
  expect(table.count == UI_SIGNAL_GROUPS, "the table stays in bounds");
  expect(signal_table_fill(&table, &newest, 5000), "the newest frequency is kept");
}

static void test_groups(void) {
  struct signal_channel channels[] = {
    {226500000, 21, 0, "ABC TV", ""}, {177500000, 72, 0, "7two", ""}, {226500000, 26, 1, "ABC RN", ""},
    {226500000, 2, 0, "ABC TV", ""}, {177500000, 7, 0, "7", ""}, {226500000, 22, 0, "ABC Kids", ""},
    {204500000, 200, 1, "Double J", ""},
  };
  struct ui_signal_group groups[4];
  const int count = signal_groups_of(channels, 7, groups, 4);
  expect(count == 3, "one group for each frequency");
  expect(!strcmp(groups[0].names, "7, 7two") && !strcmp(groups[0].name, "7"), "channel order");
  expect(!strcmp(groups[1].names, "Double J"), "a radio-only group keeps its names");
  expect(!strcmp(groups[2].names, "ABC TV, ABC Kids"), "no repeats and no radio beside TV");
  expect(groups[2].channels == 4, "every channel counted");
  static struct signal_channel many[40];
  for (int i = 0; i < 40; i++) {
    many[i] = (struct signal_channel){500000000, i + 1, 0, "", ""};
    snprintf(many[i].name, sizeof many[i].name, "Channel number %d", i + 1);
  }
  signal_groups_of(many, 40, groups, 4);
  const size_t length = strlen(groups[0].names);
  expect(length > 0 && groups[0].names[length - 1] != ',' && groups[0].names[length - 1] != ' ',
    "a long list ends after a whole name");
}

int main(void) {
  test_clean_stream();
  test_broken_stream();
  test_lost_sync();
  test_hour();
  test_good_pictures();
  test_damaged_minutes();
  test_samples();
  test_bursts();
  test_many_frequencies();
  test_groups();
  printf(failures ? "signal_table_test: %d failed\n" : "signal_table_test: ok\n", failures);
  return failures != 0;
}

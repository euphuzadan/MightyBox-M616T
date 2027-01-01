#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hidden_channels.h"

static int failures;
static char path[256];

static void test_hides_by_uuid(void);
static void test_follows_a_renumbered_channel(void);
static void test_follows_a_new_uuid_by_name_and_number(void);
static void test_new_channels_start_shown(void);
static void test_shows_again(void);
static void test_keeps_the_last_shown_channel(void);
static void test_hiding_twice_changes_nothing(void);
static void test_unknown_channel_is_refused(void);
static void test_survives_a_reload(void);
static void test_skips_malformed_lines(void);
static void test_lists_hidden_uuids(void);
static void test_keeps_twins_hidden(void);
static void write_file(const char *text);
static void read_file(char *out, size_t size);
static struct ui_channel channel(int number, const char *name, const char *uuid);
static int hidden_numbers(const struct ui_channel *channels, int count, char *out, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/hidden-channels-%d.txt", (int)getpid());
  test_hides_by_uuid();
  test_follows_a_renumbered_channel();
  test_follows_a_new_uuid_by_name_and_number();
  test_new_channels_start_shown();
  test_shows_again();
  test_keeps_the_last_shown_channel();
  test_hiding_twice_changes_nothing();
  test_unknown_channel_is_refused();
  test_survives_a_reload();
  test_skips_malformed_lines();
  test_lists_hidden_uuids();
  test_keeps_twins_hidden();
  unlink(path);
  if (failures) {
    fprintf(stderr, "hidden_channels_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("hidden_channels_test: ok\n");
  return 0;
}

static void test_hides_by_uuid(void) {
  const char *test = "uuid";
  write_file("bbb\t9\t9 HD\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb")};
  char numbers[64];
  expect(hidden_channels_apply(channels, 2) == 1, test, "one channel is hidden");
  hidden_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "9"), test, "channel 9 is the hidden one");
}

static void test_follows_a_renumbered_channel(void) {
  const char *test = "renumbered";
  write_file("bbb\t9\t9 HD\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(90, "9 HD", "bbb")};
  char numbers[64];
  hidden_channels_apply(channels, 2);
  hidden_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "90"), test, "the same UUID stays hidden at its new number");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "bbb\t90\t9 HD\n"), test, "the file holds the new number");
}

static void test_follows_a_new_uuid_by_name_and_number(void) {
  const char *test = "new uuid";
  write_file("old\t9\t9 HD\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "ccc")};
  char numbers[64];
  hidden_channels_apply(channels, 2);
  hidden_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "9"), test, "name and number match after a rescan");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "ccc\t9\t9 HD\n"), test, "the file gains the new UUID");
}

static void test_new_channels_start_shown(void) {
  const char *test = "new channels";
  write_file("bbb\t9\t9 HD\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb"),
    channel(11, "New Channel", "new")};
  char numbers[64];
  expect(hidden_channels_apply(channels, 3) == 1, test, "only the stored channel is hidden");
  hidden_numbers(channels, 3, numbers, sizeof numbers);
  expect(!strcmp(numbers, "9"), test, "a channel found by a rescan is shown");
}

static void test_shows_again(void) {
  const char *test = "show again";
  write_file("bbb\t9\t9 HD\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb")};
  hidden_channels_apply(channels, 2);
  expect(hidden_channels_set(channels, 2, "bbb", 0) == HIDDEN_CHANNELS_OK, test, "show succeeds");
  expect(!channels[1].hidden, test, "the channel is shown");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!saved[0], test, "the file is empty");
}

static void test_keeps_the_last_shown_channel(void) {
  const char *test = "last shown";
  write_file("");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb")};
  hidden_channels_apply(channels, 2);
  expect(hidden_channels_set(channels, 2, "aaa", 1) == HIDDEN_CHANNELS_OK, test, "first hide");
  expect(hidden_channels_set(channels, 2, "bbb", 1) == HIDDEN_CHANNELS_LAST_SHOWN, test,
    "the last shown channel is refused");
  expect(!channels[1].hidden && channels[0].hidden, test, "the flags stay as they were");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "aaa\t7\t7 Sydney\n"), test, "the file holds one line");
  expect(hidden_channels_set(channels, 2, "aaa", 0) == HIDDEN_CHANNELS_OK, test, "show again");
  expect(hidden_channels_set(channels, 2, "bbb", 1) == HIDDEN_CHANNELS_OK, test,
    "now the other can hide");
}

static void test_hiding_twice_changes_nothing(void) {
  const char *test = "twice";
  write_file("");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb"),
    channel(10, "10", "ccc")};
  hidden_channels_apply(channels, 3);
  hidden_channels_set(channels, 3, "bbb", 1);
  expect(hidden_channels_set(channels, 3, "bbb", 1) == HIDDEN_CHANNELS_OK, test, "second hide");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "bbb\t9\t9 HD\n"), test, "one line only");
}

static void test_unknown_channel_is_refused(void) {
  const char *test = "unknown";
  write_file("");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa")};
  expect(hidden_channels_set(channels, 1, "nope", 1) == HIDDEN_CHANNELS_NOT_FOUND, test,
    "no such channel");
}

static void test_survives_a_reload(void) {
  const char *test = "reload";
  write_file("");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb")};
  hidden_channels_apply(channels, 2);
  hidden_channels_set(channels, 2, "bbb", 1);
  hidden_channels_load(path);
  struct ui_channel again[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb")};
  char numbers[64];
  hidden_channels_apply(again, 2);
  hidden_numbers(again, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "9"), test, "channel 9 is still hidden");
}

static void test_skips_malformed_lines(void) {
  const char *test = "malformed";
  write_file("no tabs\nbbb\tx\t9 HD\nbbb\t9\t\nccc\t10\t10\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(9, "9 HD", "bbb"), channel(10, "10", "ccc")};
  char numbers[64];
  expect(hidden_channels_apply(channels, 2) == 1, test, "only the good line counts");
  hidden_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "10"), test, "channel 10 is hidden");
}

static void test_lists_hidden_uuids(void) {
  const char *test = "json";
  write_file("bbb\t9\t9 HD\nccc\t10\t10\n");
  hidden_channels_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "aaa"), channel(9, "9 HD", "bbb"),
    channel(10, "10", "ccc")};
  hidden_channels_apply(channels, 3);
  char json[128];
  expect(hidden_channels_describe_json(json, sizeof json), test, "the list fits");
  expect(!strcmp(json, "{\"channels\":[\"bbb\",\"ccc\"]}\n"), test, "the uuids are listed");
  write_file("");
  hidden_channels_load(path);
  hidden_channels_apply(channels, 3);
  hidden_channels_describe_json(json, sizeof json);
  expect(!strcmp(json, "{\"channels\":[]}\n"), test, "an empty list");
}

static void test_keeps_twins_hidden(void) {
  const char *test = "twins";
  write_file("aaa\t2\tABC TV\n");
  hidden_channels_load(path);
  expect(hidden_channels_has("bbb", 2, "ABC TV"), test, "one entry hides both twins");
  expect(!hidden_channels_has("bbb", 350, "ABC TV"), test, "until one has another number");
  expect(!hidden_channels_keep("aaa", 2, "ABC TV") && !hidden_channels_keep("bbb", 2, "ABC TV"),
    test, "each gets its own entry");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "aaa\t2\tABC TV\nbbb\t2\tABC TV\n"), test, "once, in the file");
  struct ui_channel channels[] = {channel(2, "ABC TV", "aaa"), channel(350, "ABC TV", "bbb"),
    channel(7, "7", "ccc")};
  expect(hidden_channels_apply(channels, 3) == 2, test, "both stay hidden after the new number");
}

static void write_file(const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) exit(2);
  fputs(text, file);
  fclose(file);
}

static void read_file(char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  const size_t got = fread(out, 1, size - 1, file);
  out[got] = 0;
  fclose(file);
}

static struct ui_channel channel(int number, const char *name, const char *uuid) {
  struct ui_channel made;
  memset(&made, 0, sizeof made);
  made.number = number;
  snprintf(made.name, sizeof made.name, "%s", name);
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  return made;
}

static int hidden_numbers(const struct ui_channel *channels, int count, char *out, size_t size) {
  size_t used = 0;
  out[0] = 0;
  for (int i = 0; i < count; i++) {
    if (!channels[i].hidden) continue;
    used += (size_t)snprintf(out + used, size - used, "%s%d", used ? "," : "", channels[i].number);
  }
  return (int)used;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "hidden_channels_test %s: %s\n", test, what);
  failures++;
}

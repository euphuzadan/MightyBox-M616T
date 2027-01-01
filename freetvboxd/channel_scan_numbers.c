#include <string.h>
#include "channel_scan_numbers.h"
#include "channel_scan_rules.h"

#define NUMBER_LIMIT (CHANNEL_SCAN_LAST_FREE_NUMBER + 1)

typedef int (*worth_fn)(const struct channel_scan_numbered *channel);

static void find_holders(const struct channel_scan_numbered *channels, int count, int number,
  char *left);
static int needs_a_signal(const struct channel_scan_numbered *channels, int count,
  const char *left);
static void keep_best(const struct channel_scan_numbered *channels, int count, char *left,
  worth_fn worth);
static void keep_stronger(const struct channel_scan_numbered *channels, int count, char *left);
static int set_by_a_person(const struct channel_scan_numbered *channel);
static int shown(const struct channel_scan_numbered *channel);
static int in_use(const struct channel_scan_numbered *channel);
static int received(const struct channel_scan_numbered *channel);
static int listed_before(const struct channel_scan_numbered *channel);
static int shares_number(const struct channel_scan_numbered *channels, int count, int at);
static int next_to_place(const struct channel_scan_numbered *channels, int count,
  const char *waits);
static int comes_first(const struct channel_scan_numbered *a,
  const struct channel_scan_numbered *b);

int channel_scan_number(struct channel_scan_numbered *channels, int count, const int *taken,
  int taken_count, int *shared) {
  char used[NUMBER_LIMIT] = {0};
  char waits[CHANNEL_SCAN_CHANNEL_LIMIT] = {0};
  for (int i = 0; i < taken_count; i++) {
    if (taken[i] >= 0 && taken[i] < NUMBER_LIMIT) used[taken[i]] = 1;
  }
  for (int i = 0; i < count; i++) {
    channels[i].new_number = 0;
    if (channels[i].number >= 0 && channels[i].number < NUMBER_LIMIT) used[channels[i].number] = 1;
    if (!shares_number(channels, count, i) || set_by_a_person(&channels[i])) continue;
    char holders[CHANNEL_SCAN_CHANNEL_LIMIT];
    find_holders(channels, count, channels[i].number, holders);
    waits[i] = !holders[i];
  }
  int moved = 0;
  int next = CHANNEL_SCAN_FIRST_FREE_NUMBER;
  *shared = 0;
  for (int at; (at = next_to_place(channels, count, waits)) >= 0;) {
    waits[at] = 0;
    while (next < NUMBER_LIMIT && used[next]) next++;
    if (next == NUMBER_LIMIT) {
      (*shared)++;
      continue;
    }
    channels[at].new_number = next++;
    moved++;
  }
  return moved;
}

static void find_holders(const struct channel_scan_numbered *channels, int count, int number,
  char *left) {
  for (int i = 0; i < count; i++) left[i] = channels[i].number == number;
  keep_best(channels, count, left, set_by_a_person);
  keep_best(channels, count, left, shown);
  keep_best(channels, count, left, in_use);
  keep_best(channels, count, left, received);
  keep_best(channels, count, left, listed_before);
  keep_stronger(channels, count, left);
  if (needs_a_signal(channels, count, left)) return;
  int holder = -1;
  for (int i = 0; i < count; i++) {
    if (left[i] && (holder < 0 || comes_first(&channels[i], &channels[holder]))) holder = i;
  }
  for (int i = 0; i < count; i++) left[i] = i == holder;
}

static int needs_a_signal(const struct channel_scan_numbered *channels, int count,
  const char *left) {
  int unknown = 0;
  int first = -1;
  int apart = 0;
  for (int i = 0; i < count; i++) {
    if (!left[i]) continue;
    if (!channels[i].listed_before) return 0;
    if (first < 0) first = i;
    unknown |= channels[i].strength_percent == CHANNEL_SCAN_STRENGTH_UNKNOWN;
    apart |= channels[i].frequency_hz != channels[first].frequency_hz;
  }
  return unknown && apart;
}

static void keep_best(const struct channel_scan_numbered *channels, int count, char *left,
  worth_fn worth) {
  int any = 0;
  for (int i = 0; i < count; i++) any |= left[i] && worth(&channels[i]);
  for (int i = 0; any && i < count; i++) left[i] = left[i] && worth(&channels[i]);
}

static void keep_stronger(const struct channel_scan_numbered *channels, int count, char *left) {
  int strongest = 0;
  for (int i = 0; i < count; i++) {
    if (!left[i]) continue;
    if (channels[i].strength_percent == CHANNEL_SCAN_STRENGTH_UNKNOWN) return;
    if (channels[i].strength_percent > strongest) strongest = channels[i].strength_percent;
  }
  for (int i = 0; i < count; i++) {
    left[i] = left[i] && channels[i].strength_percent > strongest - CHANNEL_SCAN_SAME_POINTS;
  }
}

static int set_by_a_person(const struct channel_scan_numbered *channel) {
  return channel->number != channel->broadcast_number;
}

static int shown(const struct channel_scan_numbered *channel) {
  return !channel->hidden;
}

static int in_use(const struct channel_scan_numbered *channel) {
  return channel->in_use;
}

static int received(const struct channel_scan_numbered *channel) {
  return !channel->gone;
}

static int listed_before(const struct channel_scan_numbered *channel) {
  return channel->listed_before;
}

static int shares_number(const struct channel_scan_numbered *channels, int count, int at) {
  if (channels[at].number <= 0) return 0;
  for (int i = 0; i < count; i++) {
    if (i != at && channels[i].number == channels[at].number) return 1;
  }
  return 0;
}

static int next_to_place(const struct channel_scan_numbered *channels, int count,
  const char *waits) {
  int next = -1;
  for (int i = 0; i < count; i++) {
    if (waits[i] && (next < 0 || comes_first(&channels[i], &channels[next]))) next = i;
  }
  return next;
}

static int comes_first(const struct channel_scan_numbered *a,
  const struct channel_scan_numbered *b) {
  if (a->radio != b->radio) return !a->radio;
  if (a->broadcast_number != b->broadcast_number) return a->broadcast_number < b->broadcast_number;
  if (a->frequency_hz != b->frequency_hz) return a->frequency_hz < b->frequency_hz;
  if (a->sid != b->sid) return a->sid < b->sid;
  return strcmp(a->uuid, b->uuid) < 0;
}

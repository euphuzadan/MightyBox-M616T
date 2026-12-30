#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recording_damage.h"
#include "signal_table.h"

#define MINUTE_MS 60000
#define BURST_MS 1000

static struct signal_reading *reading_for(struct signal_table *table, uint32_t frequency_hz);
static struct signal_reading *oldest_reading(struct signal_table *table);
static struct signal_minute *count_errors(struct signal_reading *reading, unsigned errors,
  int64_t now_ms);
static void look_for_damage(struct signal_reading *reading, struct signal_minute *slot,
  unsigned errors, int64_t now_ms);
static void begin_minute(struct signal_reading *reading, int64_t now_ms, int damaged);
static const struct signal_reading *find_reading(const struct signal_table *table,
  uint32_t frequency_hz);
static void count_last_hour(const struct signal_reading *reading, int64_t now_ms,
  struct ui_signal_group *group);
static int by_frequency_then_number(const void *left, const void *right);
static void name_group(const struct signal_channel *channels, int count,
  struct ui_signal_group *group);
static int named_before(const struct signal_channel *channels, int index);

void signal_table_note_reading(struct signal_table *table, uint32_t frequency_hz, int locked,
  int strength_percent, int64_t now_ms) {
  struct signal_reading *reading = reading_for(table, frequency_hz);
  reading->locked = locked;
  reading->strength_percent = strength_percent;
  reading->checked_at_ms = now_ms;
}

void signal_table_note_errors(struct signal_table *table, uint32_t frequency_hz, unsigned errors,
  int64_t now_ms) {
  if (!errors) return;
  struct signal_reading *reading = reading_for(table, frequency_hz);
  look_for_damage(reading, count_errors(reading, errors, now_ms), errors, now_ms);
}

void signal_table_note_sample(struct signal_table *table, uint32_t frequency_hz, unsigned errors,
  int sample_ms, int64_t now_ms) {
  if (!errors) return;
  struct signal_reading *reading = reading_for(table, frequency_hz);
  const unsigned in_a_minute = (unsigned)((uint64_t)errors * MINUTE_MS / (unsigned)sample_ms);
  look_for_damage(reading, count_errors(reading, errors, now_ms), in_a_minute, now_ms);
}

int signal_table_fill(const struct signal_table *table, struct ui_signal_group *group,
  int64_t now_ms) {
  const struct signal_reading *reading = find_reading(table, group->frequency_hz);
  group->checked = reading && reading->checked_at_ms > 0;
  if (!group->checked) return 0;
  group->locked = reading->locked;
  group->strength_percent = reading->strength_percent;
  group->checked_seconds_ago = (int)((now_ms - reading->checked_at_ms) / 1000);
  count_last_hour(reading, now_ms, group);
  return 1;
}

int signal_groups_of(struct signal_channel *channels, int count, struct ui_signal_group *groups,
  int limit) {
  qsort(channels, (size_t)count, sizeof *channels, by_frequency_then_number);
  int filled = 0;
  int first = 0;
  while (first < count && filled < limit) {
    int last = first;
    while (last < count && channels[last].frequency_hz == channels[first].frequency_hz) last++;
    memset(&groups[filled], 0, sizeof groups[filled]);
    name_group(&channels[first], last - first, &groups[filled]);
    filled++;
    first = last;
  }
  return filled;
}

static struct signal_reading *reading_for(struct signal_table *table, uint32_t frequency_hz) {
  for (int i = 0; i < table->count; i++) {
    if (table->readings[i].frequency_hz == frequency_hz) return &table->readings[i];
  }
  struct signal_reading *fresh = table->count < UI_SIGNAL_GROUPS
    ? &table->readings[table->count++]
    : oldest_reading(table);
  memset(fresh, 0, sizeof *fresh);
  fresh->frequency_hz = frequency_hz;
  return fresh;
}

static struct signal_reading *oldest_reading(struct signal_table *table) {
  struct signal_reading *oldest = &table->readings[0];
  for (int i = 1; i < table->count; i++) {
    if (table->readings[i].checked_at_ms < oldest->checked_at_ms) oldest = &table->readings[i];
  }
  return oldest;
}

static struct signal_minute *count_errors(struct signal_reading *reading, unsigned errors,
  int64_t now_ms) {
  const int64_t minute = now_ms / MINUTE_MS;
  struct signal_minute *slot = &reading->minutes[minute % SIGNAL_TABLE_MINUTES];
  if (slot->minute != minute) *slot = (struct signal_minute){.minute = minute};
  slot->errors += errors;
  const int64_t began = reading->burst_began_ms;
  if (!began || now_ms - began >= BURST_MS) {
    reading->burst_began_ms = now_ms;
    slot->bursts++;
  }
  return slot;
}

static void look_for_damage(struct signal_reading *reading, struct signal_minute *slot,
  unsigned errors, int64_t now_ms) {
  const int64_t began = reading->minute_began_ms;
  if (!began || now_ms - began >= MINUTE_MS) begin_minute(reading, now_ms, 0);
  if (reading->minute_damaged) return;
  reading->minute_errors += errors;
  if (reading->minute_errors < DAMAGED_ERRORS_PER_MINUTE) return;
  begin_minute(reading, now_ms, 1);
  slot->damaged = 1;
}

static void begin_minute(struct signal_reading *reading, int64_t now_ms, int damaged) {
  reading->minute_began_ms = now_ms;
  reading->minute_errors = 0;
  reading->minute_damaged = damaged;
}

static const struct signal_reading *find_reading(const struct signal_table *table,
  uint32_t frequency_hz) {
  for (int i = 0; i < table->count; i++) {
    if (table->readings[i].frequency_hz == frequency_hz) return &table->readings[i];
  }
  return NULL;
}

static void count_last_hour(const struct signal_reading *reading, int64_t now_ms,
  struct ui_signal_group *group) {
  const int64_t minute = now_ms / MINUTE_MS;
  group->errors = 0;
  group->damaged_minutes = 0;
  group->bursts = 0;
  for (int i = 0; i < SIGNAL_TABLE_MINUTES; i++) {
    const struct signal_minute *slot = &reading->minutes[i];
    if (minute - slot->minute >= SIGNAL_TABLE_MINUTES) continue;
    group->errors += (int)slot->errors;
    group->damaged_minutes += slot->damaged;
    group->bursts += slot->bursts;
  }
}

static int by_frequency_then_number(const void *left, const void *right) {
  const struct signal_channel *a = left;
  const struct signal_channel *b = right;
  if (a->frequency_hz != b->frequency_hz) return a->frequency_hz < b->frequency_hz ? -1 : 1;
  if (a->radio != b->radio) return a->radio - b->radio;
  return a->number - b->number;
}

static void name_group(const struct signal_channel *channels, int count,
  struct ui_signal_group *group) {
  group->frequency_hz = channels[0].frequency_hz;
  group->channels = count;
  snprintf(group->name, sizeof group->name, "%s", channels[0].name);
  size_t used = 0;
  for (int i = 0; i < count; i++) {
    const int adds_name = channels[i].name[0] && channels[i].radio == channels[0].radio;
    if (!adds_name || named_before(channels, i)) continue;
    const size_t room = sizeof group->names - used;
    const int wrote = snprintf(group->names + used, room, "%s%s", used ? ", " : "",
      channels[i].name);
    if (wrote < 0 || (size_t)wrote >= room) {
      group->names[used] = 0;
      return;
    }
    used += (size_t)wrote;
  }
}

static int named_before(const struct signal_channel *channels, int index) {
  for (int i = 0; i < index; i++) {
    if (!strcmp(channels[i].name, channels[index].name)) return 1;
  }
  return 0;
}

#ifndef FREETVBOX_SIGNAL_TABLE_H
#define FREETVBOX_SIGNAL_TABLE_H

#include <stdint.h>
#include "ui.h"

#define SIGNAL_TABLE_MINUTES 60

struct signal_minute {
  int64_t minute;
  unsigned errors;
  int damaged;
  int bursts;
};

struct signal_reading {
  uint32_t frequency_hz;
  int locked;
  int strength_percent;
  int64_t checked_at_ms;
  int64_t minute_began_ms;
  unsigned minute_errors;
  int minute_damaged;
  int64_t burst_began_ms;
  struct signal_minute minutes[SIGNAL_TABLE_MINUTES];
};

struct signal_table {
  int count;
  struct signal_reading readings[UI_SIGNAL_GROUPS];
};

struct signal_channel {
  uint32_t frequency_hz;
  int number;
  int radio;
  char name[UI_TEXT];
  char uuid[40];
};

void signal_table_note_reading(struct signal_table *table, uint32_t frequency_hz, int locked,
  int strength_percent, int64_t now_ms);
void signal_table_note_errors(struct signal_table *table, uint32_t frequency_hz, unsigned errors,
  int64_t now_ms);
void signal_table_note_sample(struct signal_table *table, uint32_t frequency_hz, unsigned errors,
  int sample_ms, int64_t now_ms);
int signal_table_fill(const struct signal_table *table, struct ui_signal_group *group,
  int64_t now_ms);
int signal_groups_of(struct signal_channel *channels, int count, struct ui_signal_group *groups,
  int limit);

#endif

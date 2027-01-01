#include "channel_scan_numbers.h"
#include "channel_scan_readings.h"

struct noted {
  uint32_t frequency_hz;
  struct channel_scan_reading reading;
};

static struct noted readings[CHANNEL_SCAN_MUX_LIMIT];
static int reading_count;

static struct noted *find(uint32_t frequency_hz);

void channel_scan_readings_clear(void) {
  reading_count = 0;
}

void channel_scan_readings_note(uint32_t frequency_hz,
  const struct channel_scan_reading *reading) {
  struct noted *entry = find(frequency_hz);
  if (!entry && reading_count == CHANNEL_SCAN_MUX_LIMIT) return;
  if (!entry) entry = &readings[reading_count++];
  *entry = (struct noted){frequency_hz, *reading};
}

struct channel_scan_reading channel_scan_readings_of(uint32_t frequency_hz) {
  const struct noted *entry = find(frequency_hz);
  return entry ? entry->reading : (struct channel_scan_reading){0};
}

int channel_scan_readings_strength(uint32_t frequency_hz) {
  const struct noted *entry = find(frequency_hz);
  return entry && entry->reading.tuner_found && entry->reading.locked &&
    !channel_scan_weak(&entry->reading) ? entry->reading.strength_percent : CHANNEL_SCAN_STRENGTH_UNKNOWN;
}

static struct noted *find(uint32_t frequency_hz) {
  for (int i = 0; i < reading_count; i++) {
    if (readings[i].frequency_hz == frequency_hz) return &readings[i];
  }
  return NULL;
}

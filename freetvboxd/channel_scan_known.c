#include <stdio.h>
#include "channel_scan_known.h"
#include "channel_scan_rules.h"
#include "durable_file.h"

struct known_frequency {
  uint32_t frequency_hz;
  int64_t offered_at;
};

static struct known_frequency known[CHANNEL_SCAN_MUX_LIMIT];
static int known_count;

static struct known_frequency *find(uint32_t frequency_hz);

void channel_scan_known_load(const char *path, int64_t now) {
  known_count = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  unsigned frequency = 0;
  long long offered_at = 0;
  while (fscanf(file, "%u %lld", &frequency, &offered_at) == 2) {
    if (offered_at <= now) channel_scan_known_note(frequency, offered_at);
  }
  fclose(file);
}

void channel_scan_known_note(uint32_t frequency_hz, int64_t offered_at) {
  if (!frequency_hz || offered_at <= 0) return;
  struct known_frequency *entry = find(frequency_hz);
  if (!entry && known_count == CHANNEL_SCAN_MUX_LIMIT) return;
  if (!entry) entry = &known[known_count++];
  *entry = (struct known_frequency){frequency_hz, offered_at};
}

void channel_scan_known_save(const char *path) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return;
  for (int i = 0; i < known_count; i++) {
    fprintf(file, "%u %lld\n", known[i].frequency_hz, (long long)known[i].offered_at);
  }
  durable_file_commit(file, temporary, path);
}

int channel_scan_known_before(uint32_t frequency_hz, int64_t first_seen) {
  const struct known_frequency *entry = find(frequency_hz);
  return entry && first_seen > 0 && first_seen < entry->offered_at;
}

static struct known_frequency *find(uint32_t frequency_hz) {
  for (int i = 0; i < known_count; i++) if (known[i].frequency_hz == frequency_hz) return &known[i];
  return NULL;
}

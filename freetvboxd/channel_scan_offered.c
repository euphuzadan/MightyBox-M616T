#include <stdio.h>
#include "channel_scan_offered.h"
#include "durable_file.h"

#define LINE_SIZE 64
#define PATH_SIZE 256

struct broadcast {
  unsigned onid;
  unsigned tsid;
  unsigned sid;
  unsigned frequency_hz;
};

static struct broadcast offered[CHANNEL_SCAN_OFFERED_LIMIT];
static int offered_count;
static char loaded_path[PATH_SIZE];

static struct broadcast broadcast_of(const struct channel_scan_mux *mux, int sid);
static int same_line(const struct broadcast *one, const struct broadcast *other);
static int same_broadcast(const struct broadcast *one, const struct broadcast *other);
static int is_outdated(const struct broadcast *kept, const struct broadcast *now);
static int same_stream(const struct broadcast *one, const struct broadcast *other);
static int same_frequency(const struct broadcast *one, const struct broadcast *other);
static void add(const struct broadcast *broadcast);

int channel_scan_offered_load(const char *path) {
  offered_count = 0;
  snprintf(loaded_path, sizeof loaded_path, "%s", path);
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  char line[LINE_SIZE];
  while (fgets(line, sizeof line, file)) {
    struct broadcast read;
    if (sscanf(line, "%u %u %u %u", &read.onid, &read.tsid, &read.sid, &read.frequency_hz) == 4) {
      add(&read);
    }
  }
  fclose(file);
  return 1;
}

int channel_scan_offered_has(const struct channel_scan_mux *mux, int sid) {
  const struct broadcast wanted = broadcast_of(mux, sid);
  for (int i = 0; i < offered_count; i++) if (same_broadcast(&offered[i], &wanted)) return 1;
  return 0;
}

void channel_scan_offered_note(const struct channel_scan_mux *mux, int sid) {
  const struct broadcast broadcast = broadcast_of(mux, sid);
  if (!broadcast.sid) return;
  int kept = 0;
  for (int i = offered_count - 1; i >= 0; i--) {
    if (same_line(&offered[i], &broadcast)) kept = 1;
    else if (is_outdated(&offered[i], &broadcast)) offered[i] = offered[--offered_count];
  }
  if (!kept) add(&broadcast);
}

void channel_scan_offered_forget(const struct channel_scan_mux *mux, int sid) {
  const struct broadcast broadcast = broadcast_of(mux, sid);
  for (int i = offered_count - 1; i >= 0; i--) {
    if (same_broadcast(&offered[i], &broadcast)) offered[i] = offered[--offered_count];
  }
}

int channel_scan_offered_save(const char *path) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  for (int i = 0; i < offered_count; i++) {
    fprintf(file, "%u %u %u %u\n", offered[i].onid, offered[i].tsid, offered[i].sid,
      offered[i].frequency_hz);
  }
  return durable_file_commit(file, temporary, path);
}

int channel_scan_offered_save_loaded(void) {
  return channel_scan_offered_save(loaded_path);
}

static struct broadcast broadcast_of(const struct channel_scan_mux *mux, int sid) {
  struct broadcast broadcast = {.sid = (unsigned)sid, .frequency_hz = mux->frequency_hz};
  if (!channel_scan_has_ids(mux)) return broadcast;
  broadcast.onid = (unsigned)mux->onid;
  broadcast.tsid = (unsigned)mux->tsid;
  return broadcast;
}

static int same_line(const struct broadcast *one, const struct broadcast *other) {
  return one->onid == other->onid && one->tsid == other->tsid && one->sid == other->sid &&
    one->frequency_hz == other->frequency_hz;
}

static int same_broadcast(const struct broadcast *one, const struct broadcast *other) {
  return one->sid == other->sid && (same_stream(one, other) || same_frequency(one, other));
}

static int is_outdated(const struct broadcast *kept, const struct broadcast *now) {
  if (kept->sid != now->sid) return 0;
  return same_frequency(kept, now) || (same_stream(kept, now) && !kept->frequency_hz);
}

static int same_stream(const struct broadcast *one, const struct broadcast *other) {
  return (one->onid || one->tsid) && one->onid == other->onid && one->tsid == other->tsid;
}

static int same_frequency(const struct broadcast *one, const struct broadcast *other) {
  return one->frequency_hz && one->frequency_hz == other->frequency_hz;
}

static void add(const struct broadcast *broadcast) {
  if (!broadcast->sid) return;
  if (offered_count < CHANNEL_SCAN_OFFERED_LIMIT) offered[offered_count++] = *broadcast;
}

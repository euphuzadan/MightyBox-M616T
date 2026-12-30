#include <stdio.h>
#include <string.h>
#include "channel_scan_report.h"
#include "cjson/cJSON.h"
#include "durable_file.h"

struct entry {
  uint32_t frequency_hz;
  int has_reading;
  struct channel_scan_reading reading;
  const char *result;
  uint32_t of_hz;
  struct channel_scan_mux mux;
};

static struct entry entries[CHANNEL_SCAN_MUX_LIMIT];
static int entry_count;

static struct entry *entry_for(uint32_t frequency_hz);
static void judge(struct entry *entry, const struct channel_scan_mux *muxes, int count, int at);
static cJSON *describe(const struct entry *entry);
static void add_reading(cJSON *item, const struct channel_scan_reading *reading);
static void add_quality(cJSON *item, const struct channel_scan_quality *quality);

void channel_scan_report_begin(void) {
  entry_count = 0;
}

void channel_scan_report_reading(uint32_t frequency_hz,
  const struct channel_scan_reading *reading) {
  struct entry *entry = entry_for(frequency_hz);
  if (!entry) return;
  entry->has_reading = 1;
  entry->reading = *reading;
  entry->result = reading->locked ? "found" : reading->tuner_found ? "no_signal" : "tuner_busy";
}

void channel_scan_report_muxes(const struct channel_scan_mux *muxes, int count) {
  for (int i = 0; i < count; i++) {
    struct entry *entry = entry_for(muxes[i].frequency_hz);
    if (entry) judge(entry, muxes, count, i);
  }
}

void channel_scan_report_save(const char *path, int64_t now, const char *problem) {
  cJSON *root = cJSON_CreateObject();
  cJSON_AddNumberToObject(root, "at", (double)now);
  cJSON_AddStringToObject(root, "by", "box");
  if (problem[0]) cJSON_AddStringToObject(root, "problem", problem);
  cJSON *list = cJSON_AddArrayToObject(root, "frequencies");
  for (int i = 0; i < entry_count; i++) cJSON_AddItemToArray(list, describe(&entries[i]));
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = text ? durable_file_open(path, temporary, sizeof temporary) : NULL;
  if (file) {
    fprintf(file, "%s\n", text);
    durable_file_commit(file, temporary, path);
  }
  cJSON_free(text);
}

static struct entry *entry_for(uint32_t frequency_hz) {
  for (int i = 0; i < entry_count; i++) {
    if (entries[i].frequency_hz == frequency_hz) return &entries[i];
  }
  if (entry_count == CHANNEL_SCAN_MUX_LIMIT) return NULL;
  struct entry *fresh = &entries[entry_count++];
  memset(fresh, 0, sizeof *fresh);
  fresh->frequency_hz = frequency_hz;
  fresh->result = "found";
  return fresh;
}

static void judge(struct entry *entry, const struct channel_scan_mux *muxes, int count, int at) {
  const struct channel_scan_mux *mux = &muxes[at];
  const int rival = channel_scan_rival(muxes, count, at);
  entry->mux = *mux;
  entry->of_hz = 0;
  if (mux->moved_away) {
    entry->result = "moved_away";
    entry->of_hz = mux->moved_to_hz;
  } else if (mux->channels) {
    entry->result = mux->added_now ? "moved_here" : "kept";
  } else if (rival >= 0) {
    entry->result = "copy";
    entry->of_hz = muxes[rival].frequency_hz;
  } else if (mux->weak) {
    entry->result = "weak";
  } else {
    entry->result = mux->scanned_ok && mux->services ? "added" : "no_data";
  }
}

static cJSON *describe(const struct entry *entry) {
  cJSON *item = cJSON_CreateObject();
  cJSON_AddNumberToObject(item, "frequency", entry->frequency_hz);
  cJSON_AddStringToObject(item, "result", entry->result);
  if (entry->of_hz) cJSON_AddNumberToObject(item, "of", entry->of_hz);
  if (entry->has_reading) add_reading(item, &entry->reading);
  if (!entry->mux.frequency_hz) return item;
  cJSON_AddBoolToObject(item, "scanned", entry->mux.scanned_ok);
  cJSON_AddNumberToObject(item, "onid", entry->mux.onid);
  cJSON_AddNumberToObject(item, "tsid", entry->mux.tsid);
  cJSON_AddNumberToObject(item, "services", entry->mux.services);
  cJSON_AddNumberToObject(item, "channels", entry->mux.channels);
  if (entry->mux.not_compared) cJSON_AddTrueToObject(item, "notCompared");
  if (entry->mux.quality.rounds) add_quality(item, &entry->mux.quality);
  return item;
}

static void add_reading(cJSON *item, const struct channel_scan_reading *reading) {
  cJSON *found = cJSON_AddObjectToObject(item, "reading");
  cJSON_AddBoolToObject(found, "locked", reading->locked);
  if (!reading->locked) return;
  cJSON_AddNumberToObject(found, "strength", reading->strength_percent);
  cJSON_AddNumberToObject(found, "errors", reading->errors);
}

static void add_quality(cJSON *item, const struct channel_scan_quality *quality) {
  cJSON *measured = cJSON_AddObjectToObject(item, "quality");
  cJSON_AddNumberToObject(measured, "rounds", quality->rounds);
  cJSON_AddNumberToObject(measured, "badRounds", quality->bad_rounds);
  cJSON_AddNumberToObject(measured, "errors", quality->errors);
  cJSON_AddNumberToObject(measured, "strength", channel_scan_strength(quality));
  cJSON_AddNumberToObject(measured, "errorsLastHour", quality->errors_last_hour);
  cJSON_AddNumberToObject(measured, "burstsLastHour", quality->bursts_last_hour);
}

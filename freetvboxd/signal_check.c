#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "channel_scan_rules.h"
#include "freetvboxd.h"
#include "monotonic.h"
#include "pace.h"
#include "signal_check.h"
#include "signal_table.h"
#include "tvh.h"

#define CHANNEL_LIMIT 256
#define NAMES_AGAIN_MS (10 * 60 * 1000)
#define NAMES_RETRY_MS 15000
#define WAIT_MS 250
#define CHECK_GAP_MS 30000
#define FRESH_READING_SECONDS 15
#define MUXES_PATH "/api/mpegts/mux/grid?limit=500"
#define SERVICES_PATH "/api/mpegts/service/grid?limit=2000"
#define CHANNELS_PATH "/api/channel/grid?limit=1000"
#define SERVICE_RADIO 2
#define SERVICE_RADIO_ADVANCED 10

static struct signal_check_hooks hooks;
static pthread_mutex_t table_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t names_lock = PTHREAD_MUTEX_INITIALIZER;
static struct signal_table table;
static struct ui_signal_group groups[UI_SIGNAL_GROUPS];
static int group_count;
static int wanted;
static struct pace check_pace;

static void *check_thread(void *argument);
static void check_every_group(void);
static uint32_t bandwidth_of(const cJSON *muxes, uint32_t frequency_hz);
static int read_moments_ago(const struct ui_signal_group *group);
static struct ui_signal_group last_hour_of(uint32_t frequency_hz);
static void note_sample(uint32_t frequency_hz, unsigned errors);
static int read_names(void);
static int read_names_alone(void);
static uint32_t frequency_of(const cJSON *muxes, const char *uuid);
static void name_service(const cJSON *service, const cJSON *channels, struct signal_channel *out);
static const cJSON *entries_of(const cJSON *grid);
static int is_listed(uint32_t frequency_hz, const uint32_t *list, int count);

int signal_check_open(const struct signal_check_hooks *given) {
  hooks = *given;
  pthread_t thread;
  if (pthread_create(&thread, NULL, check_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

int signal_check_start(void) {
  pthread_mutex_lock(&table_lock);
  const int allowed = !wanted && pace_allows(&check_pace, monotonic_ms(), CHECK_GAP_MS);
  if (allowed) wanted = 1;
  const int running = wanted;
  pthread_mutex_unlock(&table_lock);
  if (allowed && hooks.check_started) hooks.check_started();
  return running;
}

void signal_check_note_reading(uint32_t frequency_hz, int locked, int strength_percent) {
  pthread_mutex_lock(&table_lock);
  signal_table_note_reading(&table, frequency_hz, locked, strength_percent, monotonic_ms());
  pthread_mutex_unlock(&table_lock);
}

void signal_check_note_errors(uint32_t frequency_hz, unsigned errors) {
  pthread_mutex_lock(&table_lock);
  signal_table_note_errors(&table, frequency_hz, errors, monotonic_ms());
  pthread_mutex_unlock(&table_lock);
}

int signal_check_errors_last_hour(uint32_t frequency_hz) {
  return last_hour_of(frequency_hz).errors;
}

int signal_check_bursts_last_hour(uint32_t frequency_hz) {
  return last_hour_of(frequency_hz).bursts;
}

static struct ui_signal_group last_hour_of(uint32_t frequency_hz) {
  struct ui_signal_group group = {.frequency_hz = frequency_hz};
  pthread_mutex_lock(&table_lock);
  signal_table_fill(&table, &group, monotonic_ms());
  pthread_mutex_unlock(&table_lock);
  return group;
}

void signal_check_name_errors(const uint32_t *except_hz, int except_count, char *out,
  size_t size) {
  static struct ui_signal now;
  if (read_names()) {
    snprintf(out, size, "%s", "");
    return;
  }
  signal_check_copy(&now);
  const char *names[2] = {"", ""};
  int count = 0;
  for (int i = 0; i < now.count; i++) {
    if (!ui_signal_breaks_up(now.groups[i].errors, now.groups[i].bursts)) continue;
    if (is_listed(now.groups[i].frequency_hz, except_hz, except_count)) continue;
    if (count < 2) names[count] = now.groups[i].name;
    count++;
  }
  if (count > 2) snprintf(out, size, "%d channel groups", count);
  else snprintf(out, size, "%.24s%s%.24s", names[0], count == 2 ? " and " : "", names[1]);
}

void signal_check_copy(struct ui_signal *signal) {
  memset(signal, 0, sizeof *signal);
  signal->tuner_free = hooks.tuner_free && hooks.tuner_free();
  pthread_mutex_lock(&table_lock);
  signal->checking = wanted;
  signal->count = group_count;
  memcpy(signal->groups, groups, sizeof groups);
  for (int i = 0; i < group_count; i++) {
    signal_table_fill(&table, &signal->groups[i], monotonic_ms());
  }
  pthread_mutex_unlock(&table_lock);
}

char *signal_check_describe_json(void) {
  struct ui_signal *signal = malloc(sizeof *signal);
  cJSON *root = cJSON_CreateObject();
  if (!signal || !root) {
    free(signal);
    cJSON_Delete(root);
    return NULL;
  }
  signal_check_copy(signal);
  cJSON_AddBoolToObject(root, "checking", signal->checking);
  cJSON_AddBoolToObject(root, "tuner_free", signal->tuner_free);
  cJSON *list = cJSON_AddArrayToObject(root, "groups");
  for (int i = 0; i < signal->count; i++) {
    const struct ui_signal_group *group = &signal->groups[i];
    cJSON *item = cJSON_CreateObject();
    cJSON_AddItemToArray(list, item);
    cJSON_AddNumberToObject(item, "frequency", group->frequency_hz);
    cJSON_AddStringToObject(item, "name", group->name);
    cJSON_AddStringToObject(item, "names", group->names);
    cJSON_AddNumberToObject(item, "channels", group->channels);
    cJSON_AddBoolToObject(item, "checked", group->checked);
    if (!group->checked) continue;
    cJSON_AddNumberToObject(item, "checked_seconds_ago", group->checked_seconds_ago);
    cJSON_AddBoolToObject(item, "locked", group->locked);
    cJSON_AddNumberToObject(item, "strength", group->strength_percent);
    cJSON_AddNumberToObject(item, "errors", group->errors);
    cJSON_AddNumberToObject(item, "bursts", group->bursts);
    cJSON_AddBoolToObject(item, "weak", ui_signal_weak(group));
    cJSON_AddBoolToObject(item, "unsteady", ui_signal_unsteady(group));
  }
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  free(signal);
  return text;
}

static void *check_thread(void *argument) {
  (void)argument;
  int64_t names_due = 0;
  for (;;) {
    pthread_mutex_lock(&table_lock);
    const int check = wanted;
    pthread_mutex_unlock(&table_lock);
    if (check || monotonic_ms() >= names_due) {
      names_due = monotonic_ms() + (read_names() ? NAMES_RETRY_MS : NAMES_AGAIN_MS);
    }
    if (check) {
      check_every_group();
      pthread_mutex_lock(&table_lock);
      wanted = 0;
      pthread_mutex_unlock(&table_lock);
    }
    usleep(WAIT_MS * 1000);
  }
  return NULL;
}

static void check_every_group(void) {
  static struct ui_signal now;
  signal_check_copy(&now);
  cJSON *muxes = now.count ? tvh_get_json(MUXES_PATH) : NULL;
  for (int i = 0; i < now.count; i++) {
    if (read_moments_ago(&now.groups[i])) continue;
    const uint32_t frequency_hz = now.groups[i].frequency_hz;
    const struct freetvboxd_signal found = freetvboxd_check_signal(frequency_hz,
      bandwidth_of(muxes, frequency_hz));
    if (found.state == FREETVBOXD_SIGNAL_NO_TUNER) break;
    const int readable = found.state == FREETVBOXD_SIGNAL_LOCKED &&
      found.errors != FREETVBOXD_SIGNAL_UNREADABLE;
    signal_check_note_reading(frequency_hz, readable, found.strength_percent);
    if (readable) note_sample(frequency_hz, (unsigned)found.errors);
  }
  cJSON_Delete(muxes);
}

static uint32_t bandwidth_of(const cJSON *muxes, uint32_t frequency_hz) {
  const cJSON *mux;
  cJSON_ArrayForEach(mux, entries_of(muxes)) {
    const char *url = tvh_string(mux, "iptv_url");
    if (channel_scan_mux_frequency(url) == frequency_hz) {
      return (uint32_t)channel_scan_mux_bandwidth(url);
    }
  }
  return CHANNEL_SCAN_USUAL_BANDWIDTH_MHZ;
}

static int read_moments_ago(const struct ui_signal_group *group) {
  struct ui_signal_group latest = *group;
  pthread_mutex_lock(&table_lock);
  signal_table_fill(&table, &latest, monotonic_ms());
  pthread_mutex_unlock(&table_lock);
  return latest.checked && latest.locked && latest.checked_seconds_ago < FRESH_READING_SECONDS;
}

static void note_sample(uint32_t frequency_hz, unsigned errors) {
  pthread_mutex_lock(&table_lock);
  signal_table_note_sample(&table, frequency_hz, errors, FREETVBOXD_SIGNAL_SAMPLE_MS,
    monotonic_ms());
  pthread_mutex_unlock(&table_lock);
}

static int read_names(void) {
  pthread_mutex_lock(&names_lock);
  const int failed = read_names_alone();
  pthread_mutex_unlock(&names_lock);
  return failed;
}

static int read_names_alone(void) {
  static struct signal_channel channels[CHANNEL_LIMIT];
  static struct ui_signal_group fresh[UI_SIGNAL_GROUPS];
  const int count = signal_check_channels(channels, CHANNEL_LIMIT);
  if (count <= 0) return 1;
  const int filled = signal_groups_of(channels, count, fresh, UI_SIGNAL_GROUPS);
  pthread_mutex_lock(&table_lock);
  memcpy(groups, fresh, sizeof groups);
  group_count = filled;
  pthread_mutex_unlock(&table_lock);
  return 0;
}

int signal_check_channels(struct signal_channel *out, int limit) {
  cJSON *muxes = tvh_get_json(MUXES_PATH);
  cJSON *services = muxes ? tvh_get_json(SERVICES_PATH) : NULL;
  cJSON *channels = services ? tvh_get_json(CHANNELS_PATH) : NULL;
  const cJSON *listed = channels ? entries_of(services) : NULL;
  int count = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, listed) {
    if (count == limit) break;
    memset(&out[count], 0, sizeof out[count]);
    out[count].frequency_hz = frequency_of(muxes, tvh_string(service, "multiplex_uuid"));
    if (!out[count].frequency_hz) continue;
    name_service(service, channels, &out[count]);
    if (out[count].name[0]) count++;
  }
  cJSON_Delete(muxes);
  cJSON_Delete(services);
  cJSON_Delete(channels);
  return count;
}

static uint32_t frequency_of(const cJSON *muxes, const char *uuid) {
  const cJSON *mux;
  cJSON_ArrayForEach(mux, entries_of(muxes)) {
    if (strcmp(tvh_string(mux, "uuid"), uuid)) continue;
    return channel_scan_mux_frequency(tvh_string(mux, "iptv_url"));
  }
  return 0;
}

static void name_service(const cJSON *service, const cJSON *channels, struct signal_channel *out) {
  const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItem(service, "channel"), 0);
  if (!cJSON_IsString(first)) return;
  const int type = (int)tvh_number(service, "dvb_servicetype");
  out->radio = type == SERVICE_RADIO || type == SERVICE_RADIO_ADVANCED;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(channels)) {
    if (strcmp(tvh_string(channel, "uuid"), first->valuestring)) continue;
    out->number = (int)tvh_number(channel, "number");
    snprintf(out->name, sizeof out->name, "%s", tvh_string(channel, "name"));
    snprintf(out->uuid, sizeof out->uuid, "%s", first->valuestring);
    return;
  }
}

static const cJSON *entries_of(const cJSON *grid) {
  return cJSON_GetObjectItem(grid, "entries");
}

static int is_listed(uint32_t frequency_hz, const uint32_t *list, int count) {
  for (int i = 0; i < count; i++) if (list[i] == frequency_hz) return 1;
  return 0;
}

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "cancel_recording.h"
#include "clash_marks.h"
#include "failed_recordings.h"
#include "large_file.h"
#include "late_recordings.h"
#include "monotonic.h"
#include "present_programmes.h"
#include "record_by_time.h"
#include "recorded_episodes.h"
#include "recorded_length.h"
#include "recording_clash.h"
#include "recording_rules.h"
#include "recording_state.h"
#include "schedule.h"
#include "settings.h"
#include "stopped_episodes.h"
#include "tvh.h"

#define RECORDER_LATE_SECONDS 60
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000&sort=start&dir=ASC"
#define FINISHED_PATH "/api/dvr/entry/grid_finished?limit=1000&sort=start&dir=DESC"
#define FAILED_PATH "/api/dvr/entry/grid_failed?limit=1000"
#define SHOW_FAILED_PATH "/api/dvr/entry/move/finished"
#define SERVICES_PATH "/api/mpegts/service/grid?limit=2000"
#ifndef DATA_FOLDER
#define DATA_FOLDER "/tmp/sda1/freetvbox"
#endif
#define PRIORITY_FILE DATA_FOLDER "/recording-priority.txt"
#define CLASH_FILE DATA_FOLDER "/clash-skips.txt"
#define EPISODES_FILE DATA_FOLDER "/recorded-episodes.txt"
#define SHOWN_FILE DATA_FOLDER "/shown-recordings.txt"
#define RECORDINGS_ROOT DATA_FOLDER "/alpine"
#define PATH_TEXT 512
#define TUNERS 4
#define REFRESH_SECONDS 300
#define FIRST_RESULT_RETRY_SECONDS 3
#define QUEUE_LIMIT 16
#define FORM_TEXT 256
#define UUID_TEXT 40
#define CHANNEL_NETWORK_LIMIT 400
#define WATCH_REFRESHES 3
#define DEFINITION_LIMIT 400
#define SEEN_LIMIT 1000
#define NOTED_LIMIT 16
#define MOVED_EPISODE_SECONDS 120

struct request {
  enum ui_schedule_action action;
  char uuid[UI_TEXT];
  struct ui_scheduled shown;
};

struct rule {
  struct ui_series_rule shown;
  char channel_uuid[UUID_TEXT];
  int channel_named;
  int title_named;
};

struct upcoming {
  struct ui_scheduled shown;
  char channel_uuid[UUID_TEXT];
  int64_t start_real;
  int64_t stop_real;
  uint32_t broadcast;
  int enabled;
};

struct channel_definition {
  char uuid[UI_CHANNEL_UUID_SIZE];
  int definition;
  int radio;
};

struct channel_network {
  char channel[UUID_TEXT];
  char mux[UUID_TEXT];
  char network[UI_TEXT];
};

struct noted_entry {
  struct clash_entry entry;
  unsigned refresh;
};

static pthread_mutex_t schedule_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t schedule_wake;
static struct schedule_snapshot current;
static struct clash_entry published_entries[CLASH_ENTRY_LIMIT];
static int published_entry_count;
static struct channel_network published_networks[CHANNEL_NETWORK_LIMIT];
static int published_network_count;
static int published_one_off_rank = -1;
static int64_t published_warm_up_seconds;
static int64_t fresh_warm_up_seconds;
static struct noted_entry noted[NOTED_LIMIT];
static int noted_count;
static unsigned refreshes_begun;
static unsigned generation;
static int refresh_wanted;
static int schedule_started;
static struct request queue[QUEUE_LIMIT];
static int queue_count;
static struct request hiding[QUEUE_LIMIT];
static char forgotten[QUEUE_LIMIT][UUID_TEXT];
static int forgotten_count;
static int hiding_count;
static char message[UI_LONG_TEXT];
static char wanted_order[PRIORITY_LIMIT][UI_TEXT];
static int wanted_order_count = -1;
static uint32_t watched_event;
static int watched_refreshes;
static int next_check_seconds = REFRESH_SECONDS;
static struct ui_clash_prompt prompt;
static int prompt_ready;
static struct upcoming fresh_recordings[UI_SCHEDULE_LIMIT];
static struct rule fresh_rules[UI_SERIES_LIMIT];
static struct priority_rule priority_rules[UI_SERIES_LIMIT];
static char fresh_order[PRIORITY_LIMIT][UI_TEXT];
static int fresh_order_count;
static struct ui_clash fresh_clashes[UI_CLASH_LIMIT];
static int fresh_clash_count;
static struct clash_entry checked[CLASH_ENTRY_LIMIT];
static int checked_index[CLASH_ENTRY_LIMIT];
static int checked_count;
static struct clash_marks marks;
static struct recorded_episodes episodes;
static int episodes_loaded;
static char seen[SEEN_LIMIT][UUID_TEXT];
static int seen_count;
static struct channel_network channel_networks[CHANNEL_NETWORK_LIMIT];
static int channel_network_count;
static struct tvh_guide_channel channels[UI_GUIDE_CHANNELS];
static struct channel_definition definitions[DEFINITION_LIMIT];
static int definition_count;
static struct channel_definition checked_definitions[DEFINITION_LIMIT];
static int checked_definition_count;

static int records_from(const struct channel_definition *channel, int channels);
static int copy_published_entries(struct clash_entry *entries, const struct schedule_added *added);
static int build_added_entry(struct clash_entry *entries, int count,
  const struct schedule_added *added);
static void publish_noted_entries(void);
static void publish_noted_entry(const struct clash_entry *entry);
static void describe_added_clash(const struct clash_entry *entries, int added_index,
  const struct clash_addition *addition, struct schedule_added_clash *out);
static void *schedule_thread(void *argument);
static void wait_for_work(int seconds);
static int take_requests(struct request *taken);
static void forget_cancelled_clashes(void);
static void finish_requests(const struct request *taken, int count);
static void save_wanted_order(void);
static const char *perform(const struct request *request);
static const char *cancel(const struct ui_scheduled *entry);
static const char *skip_episode(const char *uuid);
static const char *skip_network(const char *uuid);
static void forget_clash_marks(const char *uuid);
static void drop_skipped_row_locked(const char *uuid);
static int find_current(const char *uuid, struct ui_scheduled *out);
static int find_current_locked(const char *uuid, struct ui_scheduled *out);
static int find_renewed_episode(const struct ui_scheduled *shown, struct ui_scheduled *out);
static int is_same_episode(const struct ui_scheduled *entry, const struct ui_scheduled *shown);
static const struct clash_entry *find_checked(const char *uuid);
static int post_uuid(const char *path, const char *uuid);
static int set_enabled(const char *uuid, int enabled);
static int is_uuid(const char *text);
static int hides_row(enum ui_schedule_action action);
static const char *set_series_paused(const char *uuid, int paused);
static int refresh(void);
static int read_recordings(const cJSON *grid);
static int apply_channel_choices(const cJSON *upcoming, const cJSON *rules);
static cJSON *reread_upcoming(cJSON *upcoming);
static void show_recording_with_many_errors(void);
static int64_t file_ended_at(const char *filename);
static int64_t warm_up_seconds(const cJSON *entry);
static void note_recorded_episodes(void);
static int programme_still_on(const char *channel_uuid, struct late_programme programme,
  int64_t now);
static int still_broadcast(const char *channel_uuid, uint16_t dvb_event_id);
static int on_air_now(uint16_t service_id, uint16_t dvb_event_id);
static int tuner_free_until(const char *uuid, int64_t stop);
static int save_extra_minutes(const char *uuid, int minutes, int64_t stop);
static void move_checked_stop(const char *uuid, int64_t stop);
static int recorded_span_of(const char *filename, struct recorded_span *span);
static int apply_repeat_choices(const cJSON *upcoming, const cJSON *rules);
static int stop_started_reruns(const cJSON *upcoming, const cJSON *rules);
static void note_seen(const cJSON *upcoming);
static int was_seen(const char *uuid);
static void airing_of(const struct upcoming *entry, char *key, size_t size);
static const char *rule_comment(const cJSON *rules, const char *rule_uuid);
static int wanted_channels(const cJSON *rules, const char *rule_uuid);
static int definition_of(const char *channel_uuid);
static int radio_channel(const char *channel_uuid);
static int read_rules(const cJSON *grid);
static int read_priority_rules(const cJSON *grid);
static void let_rules_repeat(const cJSON *grid);
static int guide_has_crids(const cJSON *upcoming);
static int add_missing_rules(int recording_count, int rule_count);
static void count_episodes(int recording_count, int rule_count);
static void name_rule_channels(int rule_count);
static struct rule *find_rule(int rule_count, const char *uuid);
static void literal_title(const char *pattern, char *out, size_t size);
static void sync_order(const cJSON *rules_grid, int priority_rule_count, int rule_count);
static int read_channel_networks(void);
static const struct channel_network *network_of(const char *channel_uuid);
static void check_clashes(int recording_count);
static int rank_of(const struct upcoming *entry);
static void apply_clash_result(void);
static void prune_clash_marks(const cJSON *upcoming);
static int listed(const cJSON *upcoming, enum clash_mark kind, const char *id);
static void look_for_watched_clash(int recording_count);
static void build_prompt(const struct upcoming *entry);
static void pick_network_to_skip(const struct clash_entry *added, struct ui_clash_prompt *out);
static void publish(int recording_count, int rule_count);
static void publish_order(int rule_count);
static int hidden(const char *uuid);
static int compare_recordings(const void *a, const void *b);
static int compare_rules(const void *a, const void *b);
static void add_clash_json(cJSON *root);
static void add_order_json(cJSON *root);
static const char *order_title(const char *id);
static void set_message(const char *text);
static int64_t monotonic_seconds(void);

int schedule_start(void) {
  pthread_condattr_t attributes;
  pthread_condattr_init(&attributes);
  pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
  pthread_cond_init(&schedule_wake, &attributes);
  pthread_condattr_destroy(&attributes);
  pthread_mutex_lock(&schedule_lock);
  schedule_started = 1;
  pthread_mutex_unlock(&schedule_lock);
  pthread_t thread;
  if (pthread_create(&thread, NULL, schedule_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

unsigned schedule_generation(void) {
  pthread_mutex_lock(&schedule_lock);
  const unsigned value = generation;
  pthread_mutex_unlock(&schedule_lock);
  return value;
}

int schedule_recording_due(int64_t now, int lead_seconds) {
  int due = 0;
  pthread_mutex_lock(&schedule_lock);
  for (int i = 0; i < current.recording_count; i++) {
    const struct ui_scheduled *entry = &current.recordings[i];
    if (entry->clash_skipped || hidden(entry->uuid) || hidden(entry->series)) continue;
    const int64_t early = entry->start_early * 60 + published_warm_up_seconds;
    const int64_t until = entry->start - early - now;
    due |= until > -RECORDER_LATE_SECONDS && until <= lead_seconds;
  }
  pthread_mutex_unlock(&schedule_lock);
  return due;
}

void schedule_copy(struct schedule_snapshot *snapshot) {
  pthread_mutex_lock(&schedule_lock);
  snapshot->recording_count = 0;
  snapshot->series_count = 0;
  for (int i = 0; i < current.recording_count; i++) {
    const struct ui_scheduled *entry = &current.recordings[i];
    if (entry->recording_now || hidden(entry->uuid) || hidden(entry->series)) continue;
    snapshot->recordings[snapshot->recording_count++] = *entry;
  }
  for (int i = 0; i < current.series_count; i++) {
    if (hidden(current.series[i].uuid)) continue;
    snapshot->series[snapshot->series_count++] = current.series[i];
  }
  snapshot->clash_count = current.clash_count;
  memcpy(snapshot->clashes, current.clashes, sizeof current.clashes[0] * (size_t)current.clash_count);
  snapshot->order_count = current.order_count;
  memcpy(snapshot->order, current.order, sizeof current.order[0] * (size_t)current.order_count);
  pthread_mutex_unlock(&schedule_lock);
}

int schedule_records(const char *uuid) {
  struct ui_scheduled entry;
  return find_current(uuid, &entry) && entry.recording_now;
}

void schedule_refresh(void) {
  pthread_mutex_lock(&schedule_lock);
  if (schedule_started) {
    refresh_wanted = 1;
    pthread_cond_signal(&schedule_wake);
  }
  pthread_mutex_unlock(&schedule_lock);
}

void schedule_forget_clash(const char *uuid) {
  if (!is_uuid(uuid)) return;
  pthread_mutex_lock(&schedule_lock);
  drop_skipped_row_locked(uuid);
  if (schedule_started && forgotten_count < QUEUE_LIMIT) {
    snprintf(forgotten[forgotten_count++], sizeof forgotten[0], "%s", uuid);
    refresh_wanted = 1;
    pthread_cond_signal(&schedule_wake);
  }
  pthread_mutex_unlock(&schedule_lock);
}

void schedule_request(enum ui_schedule_action action, const char *uuid) {
  if (!is_uuid(uuid)) return;
  pthread_mutex_lock(&schedule_lock);
  if (queue_count < QUEUE_LIMIT && hiding_count < QUEUE_LIMIT) {
    struct request *request = &queue[queue_count++];
    request->action = action;
    snprintf(request->uuid, sizeof request->uuid, "%s", uuid);
    memset(&request->shown, 0, sizeof request->shown);
    find_current_locked(uuid, &request->shown);
    if (hides_row(action)) hiding[hiding_count++] = *request;
    generation++;
  }
  pthread_cond_signal(&schedule_wake);
  pthread_mutex_unlock(&schedule_lock);
}

int schedule_take_message(char *out, size_t size) {
  pthread_mutex_lock(&schedule_lock);
  const int ready = message[0] != 0;
  if (ready) snprintf(out, size, "%s", message);
  message[0] = 0;
  pthread_mutex_unlock(&schedule_lock);
  return ready;
}

void schedule_set_priority(const char (*order)[UI_TEXT], int count) {
  if (count < 0 || count > PRIORITY_LIMIT) return;
  pthread_mutex_lock(&schedule_lock);
  memcpy(wanted_order, order, sizeof wanted_order[0] * (size_t)count);
  wanted_order_count = count;
  memcpy(current.order, order, sizeof current.order[0] * (size_t)count);
  current.order_count = count;
  refresh_wanted = 1;
  generation++;
  pthread_cond_signal(&schedule_wake);
  pthread_mutex_unlock(&schedule_lock);
}

int schedule_move_priority(const char *id, int step) {
  pthread_mutex_lock(&schedule_lock);
  char order[PRIORITY_LIMIT][UI_TEXT];
  const int count = current.order_count;
  memcpy(order, current.order, sizeof order[0] * (size_t)count);
  pthread_mutex_unlock(&schedule_lock);
  if (recording_priority_move(order, count, id, step) < 0) return 1;
  schedule_set_priority((const char (*)[UI_TEXT])order, count);
  return 0;
}

void schedule_set_channel_definitions(const struct ui_channel *fresh, int count) {
  pthread_mutex_lock(&schedule_lock);
  definition_count = count < DEFINITION_LIMIT ? count : DEFINITION_LIMIT;
  for (int i = 0; i < definition_count; i++) {
    snprintf(definitions[i].uuid, sizeof definitions[i].uuid, "%s", fresh[i].uuid);
    definitions[i].definition = fresh[i].definition;
    definitions[i].radio = fresh[i].radio;
  }
  pthread_mutex_unlock(&schedule_lock);
}

int schedule_channel_records(const char *channel_uuid, int channels) {
  int records = 0;
  pthread_mutex_lock(&schedule_lock);
  for (int i = 0; i < definition_count; i++) {
    if (!strcmp(definitions[i].uuid, channel_uuid)) records = records_from(&definitions[i], channels);
  }
  pthread_mutex_unlock(&schedule_lock);
  return records;
}

int schedule_recording_channels(int channels) {
  int count = 0;
  pthread_mutex_lock(&schedule_lock);
  for (int i = 0; i < definition_count; i++) count += records_from(&definitions[i], channels);
  pthread_mutex_unlock(&schedule_lock);
  return count;
}

static int records_from(const struct channel_definition *channel, int channels) {
  return !channel->radio && recording_rules_channels_allow(channels,
    channel->definition == UI_DEFINITION_HD, channel->definition == UI_DEFINITION_SD);
}

void schedule_watch_event(uint32_t event_id) {
  pthread_mutex_lock(&schedule_lock);
  watched_event = event_id;
  watched_refreshes = WATCH_REFRESHES;
  refresh_wanted = 1;
  pthread_cond_signal(&schedule_wake);
  pthread_mutex_unlock(&schedule_lock);
}

int schedule_take_clash_prompt(struct ui_clash_prompt *out) {
  pthread_mutex_lock(&schedule_lock);
  const int ready = prompt_ready;
  if (ready) *out = prompt;
  prompt_ready = 0;
  pthread_mutex_unlock(&schedule_lock);
  return ready;
}

int schedule_find_live_clash(int64_t now, int lead_seconds, int tuners_for_recordings,
  struct schedule_live_clash *out) {
  pthread_mutex_lock(&schedule_lock);
  const int found = recording_clash_first_live(published_entries, published_entry_count, now,
    lead_seconds, tuners_for_recordings);
  const struct clash_entry *first = found >= 0 ? &published_entries[found] : NULL;
  if (first) {
    memset(out, 0, sizeof *out);
    out->start = first->start;
    snprintf(out->title, sizeof out->title, "%s", first->title);
    for (int i = 0; i < published_entry_count && out->uuid_count < SCHEDULE_LIVE_UUIDS; i++) {
      const struct clash_entry *entry = &published_entries[i];
      const int same_start = entry->start == first->start && !strcmp(entry->mux, first->mux);
      if (same_start && !entry->skipped) {
        snprintf(out->uuids[out->uuid_count++], sizeof out->uuids[0], "%s", entry->uuid);
      }
    }
    for (int i = 0; i < current.recording_count; i++) {
      if (strcmp(current.recordings[i].uuid, first->uuid)) continue;
      snprintf(out->channel, sizeof out->channel, "%s", current.recordings[i].channel);
    }
  }
  pthread_mutex_unlock(&schedule_lock);
  return first != NULL;
}

int schedule_check_added(const struct schedule_added *added, struct schedule_added_clash *out) {
  memset(out, 0, sizeof *out);
  out->tuners = TUNERS;
  struct clash_entry *entries = calloc(CLASH_ENTRY_LIMIT + 1, sizeof *entries);
  const int added_index = entries ? copy_published_entries(entries, added) : -1;
  struct clash_addition addition = {0};
  const int loaded = added_index >= 0;
  const int on_a_network = loaded && entries[added_index].mux[0];
  const int checked_now = on_a_network
    ? recording_clash_add(entries, added_index + 1, TUNERS, &addition) : loaded;
  if (checked_now) describe_added_clash(entries, added_index, &addition, out);
  free(entries);
  return checked_now;
}

void schedule_note_added(const struct schedule_added *added, const char *uuid) {
  struct clash_entry *entries = calloc(CLASH_ENTRY_LIMIT + 1, sizeof *entries);
  const int index = entries ? copy_published_entries(entries, added) : -1;
  if (index >= 0 && entries[index].mux[0]) {
    snprintf(entries[index].uuid, sizeof entries[index].uuid, "%s", uuid);
    pthread_mutex_lock(&schedule_lock);
    if (noted_count == NOTED_LIMIT) {
      memmove(noted, noted + 1, sizeof noted[0] * (size_t)--noted_count);
    }
    noted[noted_count++] = (struct noted_entry){entries[index], refreshes_begun};
    publish_noted_entry(&entries[index]);
    pthread_mutex_unlock(&schedule_lock);
  }
  free(entries);
}

static int copy_published_entries(struct clash_entry *entries, const struct schedule_added *added) {
  pthread_mutex_lock(&schedule_lock);
  const int count = published_entry_count;
  memcpy(entries, published_entries, sizeof entries[0] * (size_t)count);
  const int loaded = build_added_entry(entries, count, added);
  pthread_mutex_unlock(&schedule_lock);
  return loaded ? count : -1;
}

static int build_added_entry(struct clash_entry *entries, int count,
  const struct schedule_added *added) {
  struct clash_entry *candidate = &entries[count];
  if (published_one_off_rank < 0) return 0;
  for (int i = 0; i < published_network_count; i++) {
    if (strcmp(published_networks[i].channel, added->channel_uuid)) continue;
    snprintf(candidate->mux, sizeof candidate->mux, "%s", published_networks[i].mux);
    snprintf(candidate->network, sizeof candidate->network, "%s", published_networks[i].network);
    break;
  }
  snprintf(candidate->uuid, sizeof candidate->uuid, "%s", SCHEDULE_ADDED_ID);
  snprintf(candidate->title, sizeof candidate->title, "%s", added->title);
  candidate->start = added->start - published_warm_up_seconds;
  candidate->stop = added->stop;
  candidate->rank = published_one_off_rank;
  candidate->recording_now = added->starts_now &&
    recording_clash_networks_at(entries, count + 1, added->start) <= TUNERS;
  return 1;
}

static void publish_noted_entries(void) {
  int kept = 0;
  for (int i = 0; i < noted_count; i++) {
    if (noted[i].refresh != refreshes_begun) continue;
    noted[kept++] = noted[i];
    publish_noted_entry(&noted[i].entry);
  }
  noted_count = kept;
}

static void publish_noted_entry(const struct clash_entry *entry) {
  for (int i = 0; i < published_entry_count; i++) {
    if (!strcmp(published_entries[i].uuid, entry->uuid)) return;
  }
  if (published_entry_count == CLASH_ENTRY_LIMIT) return;
  published_entries[published_entry_count++] = *entry;
  struct clash_addition addition;
  recording_clash_add(published_entries, published_entry_count, TUNERS, &addition);
}

static void describe_added_clash(const struct clash_entry *entries, int added_index,
  const struct clash_addition *addition, struct schedule_added_clash *out) {
  out->networks = addition->networks;
  out->skip_count = addition->skipped_count;
  for (int i = 0; i < addition->skipped_count; i++) {
    const struct clash_entry *entry = &entries[addition->skipped[i]];
    struct schedule_added_skip *skip = &out->skips[i];
    snprintf(skip->uuid, sizeof skip->uuid, "%s",
      addition->skipped[i] == added_index ? SCHEDULE_ADDED_ID : entry->uuid);
    snprintf(skip->title, sizeof skip->title, "%s", entry->title);
    snprintf(skip->network, sizeof skip->network, "%s", entry->network);
  }
}

char *schedule_describe_json(void) {
  cJSON *root = cJSON_CreateObject();
  pthread_mutex_lock(&schedule_lock);
  add_order_json(root);
  add_clash_json(root);
  pthread_mutex_unlock(&schedule_lock);
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}

static void *schedule_thread(void *argument) {
  (void)argument;
  struct request taken[QUEUE_LIMIT];
  int loaded = 0;
  for (;;) {
    save_wanted_order();
    forget_cancelled_clashes();
    const int count = take_requests(taken);
    if (count) refresh();
    for (int i = 0; i < count; i++) {
      const char *result = perform(&taken[i]);
      printf("FREETVBOXD SCHEDULE ACTION=%d UUID=%s RESULT=%s\n", (int)taken[i].action, taken[i].uuid,
        result);
      set_message(result);
    }
    loaded |= refresh();
    finish_requests(taken, count);
    wait_for_work(stopped_episodes_next_check(
      loaded ? next_check_seconds : FIRST_RESULT_RETRY_SECONDS));
  }
  return NULL;
}

static void wait_for_work(int seconds) {
  const int64_t deadline = monotonic_seconds() + seconds;
  pthread_mutex_lock(&schedule_lock);
  while (!queue_count && !refresh_wanted && monotonic_seconds() < deadline) {
    struct timespec until = {(time_t)deadline, 0};
    if (pthread_cond_timedwait(&schedule_wake, &schedule_lock, &until) == ETIMEDOUT) break;
  }
  refresh_wanted = 0;
  pthread_mutex_unlock(&schedule_lock);
}

static int take_requests(struct request *taken) {
  pthread_mutex_lock(&schedule_lock);
  const int count = queue_count;
  memcpy(taken, queue, sizeof queue[0] * (size_t)count);
  queue_count = 0;
  pthread_mutex_unlock(&schedule_lock);
  return count;
}

static void forget_cancelled_clashes(void) {
  char taken[QUEUE_LIMIT][UUID_TEXT];
  pthread_mutex_lock(&schedule_lock);
  const int count = forgotten_count;
  memcpy(taken, forgotten, sizeof taken[0] * (size_t)count);
  forgotten_count = 0;
  pthread_mutex_unlock(&schedule_lock);
  for (int i = 0; i < count; i++) forget_clash_marks(taken[i]);
}

static void finish_requests(const struct request *taken, int count) {
  pthread_mutex_lock(&schedule_lock);
  for (int i = 0; i < count; i++) {
    for (int at = 0; at < hiding_count; at++) {
      if (strcmp(hiding[at].uuid, taken[i].uuid)) continue;
      memmove(&hiding[at], &hiding[at + 1], sizeof hiding[0] * (size_t)(hiding_count - at - 1));
      hiding_count--;
      break;
    }
  }
  generation++;
  pthread_mutex_unlock(&schedule_lock);
}

static void save_wanted_order(void) {
  char order[PRIORITY_LIMIT][UI_TEXT];
  pthread_mutex_lock(&schedule_lock);
  const int count = wanted_order_count;
  if (count > 0) memcpy(order, wanted_order, sizeof order[0] * (size_t)count);
  wanted_order_count = -1;
  pthread_mutex_unlock(&schedule_lock);
  if (count <= 0) return;
  const int failed = recording_priority_save(PRIORITY_FILE, (const char (*)[UI_TEXT])order, count);
  printf("FREETVBOXD PRIORITY SAVED ITEMS=%d RC=%d\n", count, failed);
  if (failed) set_message("Recording priority could not be saved");
}

static const char *perform(const struct request *request) {
  if (request->action == UI_SCHEDULE_SKIP_NETWORK) return skip_network(request->uuid);
  if (request->action == UI_SCHEDULE_PAUSE_SERIES) return set_series_paused(request->uuid, 1);
  if (request->action == UI_SCHEDULE_RESUME_SERIES) return set_series_paused(request->uuid, 0);
  if (request->action == UI_SCHEDULE_CANCEL_SERIES) {
    return post_uuid("/api/idnode/delete", request->uuid)
      ? "The series recording could not be cancelled"
      : "Series recording cancelled";
  }
  struct ui_scheduled entry;
  if (!find_current(request->uuid, &entry) && !find_renewed_episode(&request->shown, &entry)) {
    return "That recording is no longer scheduled";
  }
  if (request->action == UI_SCHEDULE_STOP) {
    return tvh_stop_recording(entry.uuid) ? "The recording could not be stopped"
      : "Recording stopped";
  }
  if (entry.recording_now) return "That recording has already started";
  forget_clash_marks(entry.uuid);
  return cancel(&entry);
}

static const char *cancel(const struct ui_scheduled *entry) {
  if (entry->series[0]) return skip_episode(entry->uuid);
  const struct cancel_port tvheadend = {tvh_get_json, tvh_post_form};
  const enum cancel_result result = cancel_recording(&tvheadend, entry->uuid);
  if (result == CANCEL_ALREADY_RECORDING) return "That recording has already started";
  return result == CANCEL_FAILED ? "The recording could not be cancelled" : "Recording cancelled";
}

static const char *skip_episode(const char *uuid) {
  stopped_episodes_note(uuid);
  return set_enabled(uuid, 0) ? "The episode could not be skipped" : "Episode skipped";
}

static const char *skip_network(const char *uuid) {
  static char result[UI_LONG_TEXT];
  const struct clash_entry *chosen = find_checked(uuid);
  if (!chosen || !chosen->clash) return "That clash is no longer in the schedule";
  clash_marks_load(CLASH_FILE, &marks);
  for (int i = 0; i < checked_count; i++) {
    if (checked[i].clash != chosen->clash) continue;
    clash_marks_set(&marks, CLASH_MARK_KEEP, checked[i].uuid, strcmp(checked[i].mux, chosen->mux));
  }
  if (clash_marks_save(CLASH_FILE, &marks)) return "The clash choice could not be saved";
  snprintf(result, sizeof result, "%s skipped for the clash", chosen->network);
  return result;
}

static void forget_clash_marks(const char *uuid) {
  clash_marks_load(CLASH_FILE, &marks);
  char airing[UI_TEXT] = "";
  for (int i = 0; i < UI_SCHEDULE_LIMIT; i++) {
    if (!strcmp(fresh_recordings[i].shown.uuid, uuid)) {
      airing_of(&fresh_recordings[i], airing, sizeof airing);
    }
  }
  const int changed = clash_marks_set(&marks, CLASH_MARK_SKIP, airing, 0) |
    clash_marks_set(&marks, CLASH_MARK_KEEP, uuid, 0);
  if (changed) clash_marks_save(CLASH_FILE, &marks);
}

static void drop_skipped_row_locked(const char *uuid) {
  for (int i = 0; i < current.recording_count; i++) {
    const struct ui_scheduled *row = &current.recordings[i];
    if (!row->clash_skipped || strcmp(row->uuid, uuid)) continue;
    current.recording_count--;
    memmove(&current.recordings[i], &current.recordings[i + 1],
      sizeof current.recordings[0] * (size_t)(current.recording_count - i));
    generation++;
    return;
  }
}

static int find_current(const char *uuid, struct ui_scheduled *out) {
  pthread_mutex_lock(&schedule_lock);
  const int found = find_current_locked(uuid, out);
  pthread_mutex_unlock(&schedule_lock);
  return found;
}

static int find_current_locked(const char *uuid, struct ui_scheduled *out) {
  for (int i = 0; i < current.recording_count; i++) {
    if (strcmp(current.recordings[i].uuid, uuid)) continue;
    *out = current.recordings[i];
    return 1;
  }
  return 0;
}

static int find_renewed_episode(const struct ui_scheduled *shown, struct ui_scheduled *out) {
  if (!shown->series[0]) return 0;
  int found = 0;
  pthread_mutex_lock(&schedule_lock);
  for (int i = 0; i < current.recording_count && !found; i++) {
    found = is_same_episode(&current.recordings[i], shown);
    if (found) *out = current.recordings[i];
  }
  pthread_mutex_unlock(&schedule_lock);
  return found;
}

static int is_same_episode(const struct ui_scheduled *entry, const struct ui_scheduled *shown) {
  const int64_t apart = entry->start > shown->start ? entry->start - shown->start
    : shown->start - entry->start;
  return apart <= MOVED_EPISODE_SECONDS && !strcmp(entry->series, shown->series) &&
    !strcmp(entry->channel, shown->channel) && !strcmp(entry->title, shown->title);
}

static const struct clash_entry *find_checked(const char *uuid) {
  for (int i = 0; i < checked_count; i++) if (!strcmp(checked[i].uuid, uuid)) return &checked[i];
  return NULL;
}

static int post_uuid(const char *path, const char *uuid) {
  char form[FORM_TEXT];
  snprintf(form, sizeof form, "uuid=%s", uuid);
  return tvh_post_form(path, form);
}

static int set_enabled(const char *uuid, int enabled) {
  char form[FORM_TEXT];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22enabled%%22%%3A%s%%7D", uuid,
    enabled ? "true" : "false");
  return tvh_post_form("/api/idnode/save", form);
}

static int hides_row(enum ui_schedule_action action) {
  return action != UI_SCHEDULE_SKIP_NETWORK && action != UI_SCHEDULE_PAUSE_SERIES &&
    action != UI_SCHEDULE_RESUME_SERIES;
}

static const char *set_series_paused(const char *uuid, int paused) {
  if (set_enabled(uuid, !paused)) {
    return paused ? "The series recording could not be paused"
      : "The series recording could not be resumed";
  }
  return paused ? "Series recording paused" : "Series recording resumed";
}

static int is_uuid(const char *text) {
  if (!text || !text[0] || strlen(text) >= UUID_TEXT) return 0;
  for (const char *at = text; *at; at++) if (!isxdigit((unsigned char)*at)) return 0;
  return 1;
}

static int refresh(void) {
  next_check_seconds = REFRESH_SECONDS;
  pthread_mutex_lock(&schedule_lock);
  refreshes_begun++;
  pthread_mutex_unlock(&schedule_lock);
  cJSON *upcoming = tvh_get_json(UPCOMING_PATH);
  if (!upcoming) return 0;
  if (stopped_episodes_enforce(upcoming)) {
    cJSON_Delete(upcoming);
    upcoming = tvh_get_json(UPCOMING_PATH);
    if (!upcoming) return 0;
  }
  const int follow = settings_follow_late_programmes();
  if (late_recordings_stop_overdue(upcoming, follow, (int64_t)time(NULL), tvh_stop_recording)) {
    upcoming = reread_upcoming(upcoming);
  }
  cJSON *rules = tvh_get_json("/api/dvr/autorec/grid?limit=1000");
  if (rules && guide_has_crids(upcoming)) let_rules_repeat(rules);
  clash_marks_load(CLASH_FILE, &marks);
  show_recording_with_many_errors();
  note_recorded_episodes();
  if (rules && stop_started_reruns(upcoming, rules)) upcoming = reread_upcoming(upcoming);
  if (rules && episodes_loaded) note_seen(upcoming);
  if (rules && apply_channel_choices(upcoming, rules)) upcoming = reread_upcoming(upcoming);
  if (rules && apply_repeat_choices(upcoming, rules)) upcoming = reread_upcoming(upcoming);
  const int recording_count = read_recordings(upcoming);
  int rule_count = read_rules(rules);
  const int priority_rule_count = read_priority_rules(rules);
  rule_count = add_missing_rules(recording_count, rule_count);
  count_episodes(recording_count, rule_count);
  name_rule_channels(rule_count);
  sync_order(rules, priority_rule_count, rule_count);
  check_clashes(recording_count);
  prune_clash_marks(upcoming);
  look_for_watched_clash(recording_count);
  static const struct late_recordings_steps steps = {
    programme_still_on, tuner_free_until, save_extra_minutes,
  };
  late_recordings_remember_events(upcoming);
  if (follow && late_recordings_extend(upcoming, (int64_t)time(NULL), &steps)) {
    upcoming = reread_upcoming(upcoming);
    late_recordings_remember_events(upcoming);
  }
  next_check_seconds = late_recordings_next_check(upcoming, follow, (int64_t)time(NULL),
    REFRESH_SECONDS);
  cJSON_Delete(rules);
  cJSON_Delete(upcoming);
  publish(recording_count, rule_count);
  printf("FREETVBOXD SCHEDULE RECORDINGS=%d SERIES=%d CLASHES=%d\n", recording_count, rule_count,
    fresh_clash_count);
  stopped_episodes_remove_aborted();
  return 1;
}

static cJSON *reread_upcoming(cJSON *upcoming) {
  cJSON *fresh = tvh_get_json(UPCOMING_PATH);
  if (!fresh) return upcoming;
  cJSON_Delete(upcoming);
  return fresh;
}

static int programme_still_on(const char *channel_uuid, struct late_programme programme,
  int64_t now) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "/api/epg/events/grid?sort=start&dir=ASC&limit=1&channel=%s",
    channel_uuid);
  cJSON *events = tvh_get_json(path);
  const int in_guide = late_recordings_still_on(events, programme, now);
  cJSON_Delete(events);
  const int on_air = !in_guide && still_broadcast(channel_uuid, programme.dvb_event_id);
  printf("FREETVBOXD LATE_RECORDING STILL_ON UUID=%s GUIDE=%d BROADCAST=%s EVENT=%u\n",
    programme.recording_uuid, in_guide, in_guide ? "not_asked" : on_air ? "1" : "0",
    programme.dvb_event_id);
  return in_guide || on_air;
}

static int still_broadcast(const char *channel_uuid, uint16_t dvb_event_id) {
  cJSON *services = tvh_get_json(SERVICES_PATH);
  const int on_air = late_recordings_still_broadcast(services, channel_uuid, dvb_event_id,
    on_air_now);
  cJSON_Delete(services);
  return on_air;
}

static int on_air_now(uint16_t service_id, uint16_t dvb_event_id) {
  return present_programmes_running(service_id, dvb_event_id, monotonic_ms());
}

static int tuner_free_until(const char *uuid, int64_t stop) {
  struct clash_entry *entries = calloc(CLASH_ENTRY_LIMIT, sizeof *entries);
  if (!entries) return 0;
  memcpy(entries, checked, sizeof entries[0] * (size_t)checked_count);
  int found = 0;
  for (int i = 0; i < checked_count; i++) {
    if (strcmp(entries[i].uuid, uuid)) continue;
    entries[i].stop = stop;
    found = 1;
  }
  struct clash_addition addition = {0};
  const int free_tuner = found &&
    recording_clash_add(entries, checked_count, TUNERS, &addition) && !addition.skipped_count;
  free(entries);
  return free_tuner;
}

static int save_extra_minutes(const char *uuid, int minutes, int64_t stop) {
  char form[FORM_TEXT];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22stop_extra%%22%%3A%d%%7D", uuid, minutes);
  if (tvh_post_form("/api/idnode/save", form)) return 1;
  move_checked_stop(uuid, stop);
  return 0;
}

static void move_checked_stop(const char *uuid, int64_t stop) {
  for (int i = 0; i < checked_count; i++) {
    if (!strcmp(checked[i].uuid, uuid)) checked[i].stop = stop;
  }
}

static int read_recordings(const cJSON *grid) {
  const int64_t now = (int64_t)time(NULL);
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == UI_SCHEDULE_LIMIT) break;
    const int enabled = !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
    const char *uuid = tvh_string(entry, "uuid");
    char airing_key[UI_TEXT];
    recorded_episodes_airing_key(entry, airing_key, sizeof airing_key);
    if (clash_marks_has(&marks, CLASH_MARK_CHANNEL, airing_key)) continue;
    if (!enabled && clash_marks_has(&marks, CLASH_MARK_REPEAT, airing_key)) continue;
    if (!enabled && !clash_marks_has(&marks, CLASH_MARK_SKIP, airing_key)) continue;
    if (tvh_number(entry, "duplicate") > 0) continue;
    struct upcoming *fresh = &fresh_recordings[count++];
    memset(fresh, 0, sizeof *fresh);
    struct ui_scheduled *out = &fresh->shown;
    snprintf(out->uuid, sizeof out->uuid, "%s", uuid);
    snprintf(out->series, sizeof out->series, "%s", tvh_string(entry, "autorec"));
    snprintf(out->title, sizeof out->title, "%s", tvh_string(entry, "disp_title"));
    snprintf(out->subtitle, sizeof out->subtitle, "%s", tvh_string(entry, "disp_subtitle"));
    snprintf(out->channel, sizeof out->channel, "%s", tvh_string(entry, "channelname"));
    out->start = (int64_t)tvh_number(entry, "start");
    out->stop = (int64_t)tvh_number(entry, "stop");
    out->start_early = (int)tvh_number(entry, "start_extra");
    out->finish_late = (int)tvh_number(entry, "stop_extra");
    const char *status = tvh_string(entry, "sched_status");
    const int airing = out->start <= now && now < out->stop;
    out->recording_now = status[0] ? !strncmp(status, "recording", 9) : airing;
    snprintf(fresh->channel_uuid, sizeof fresh->channel_uuid, "%s", tvh_string(entry, "channel"));
    const int64_t start_real = (int64_t)tvh_number(entry, "start_real");
    const int64_t stop_real = (int64_t)tvh_number(entry, "stop_real");
    fresh->start_real = start_real ? start_real : out->start;
    fresh->stop_real = stop_real ? stop_real : out->stop;
    if (start_real) fresh_warm_up_seconds = warm_up_seconds(entry);
    fresh->broadcast = (uint32_t)tvh_number(entry, "broadcast");
    fresh->enabled = enabled;
    out->clash_skipped = !enabled;
    out->by_time = record_by_time_is(tvh_string(entry, "comment"));
  }
  qsort(fresh_recordings, (size_t)count, sizeof fresh_recordings[0], compare_recordings);
  return count;
}

static int64_t warm_up_seconds(const cJSON *entry) {
  const int64_t file_start = (int64_t)tvh_number(entry, "start") -
    (int64_t)tvh_number(entry, "start_extra") * 60;
  const int64_t seconds = file_start - (int64_t)tvh_number(entry, "start_real");
  return seconds > 0 ? seconds : 0;
}

static int apply_channel_choices(const cJSON *upcoming, const cJSON *rules) {
  pthread_mutex_lock(&schedule_lock);
  checked_definition_count = definition_count;
  memcpy(checked_definitions, definitions, sizeof definitions[0] * (size_t)definition_count);
  pthread_mutex_unlock(&schedule_lock);
  int changed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    const char *uuid = tvh_string(entry, "uuid");
    if (!strncmp(tvh_string(entry, "sched_status"), "recording", 9)) continue;
    const int definition = definition_of(tvh_string(entry, "channel"));
    const int allowed = !radio_channel(tvh_string(entry, "channel")) &&
      recording_rules_channels_allow(wanted_channels(rules, tvh_string(entry, "autorec")),
      definition == UI_DEFINITION_HD, definition == UI_DEFINITION_SD);
    const int enabled = !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
    char airing[UI_TEXT];
    recorded_episodes_airing_key(entry, airing, sizeof airing);
    const int marked = clash_marks_has(&marks, CLASH_MARK_CHANNEL, airing);
    if (!allowed && enabled && !set_enabled(uuid, 0)) {
      changed |= clash_marks_set(&marks, CLASH_MARK_CHANNEL, airing, 1);
      clash_marks_set(&marks, CLASH_MARK_SKIP, airing, 0);
      printf("FREETVBOXD CHANNEL_CHOICE SKIP UUID=%s\n", uuid);
    }
    if (allowed && marked && (enabled || !set_enabled(uuid, 1))) {
      changed |= clash_marks_set(&marks, CLASH_MARK_CHANNEL, airing, 0);
      printf("FREETVBOXD CHANNEL_CHOICE RECORD UUID=%s\n", uuid);
    }
  }
  if (changed) clash_marks_save(CLASH_FILE, &marks);
  return changed;
}

static void show_recording_with_many_errors(void) {
  cJSON *failed = tvh_get_json(FAILED_PATH);
  char uuid[FAILED_RECORDING_UUID];
  const int found = failed_recordings_next(failed, SHOWN_FILE, recording_state_gone, file_ended_at,
    uuid);
  cJSON_Delete(failed);
  if (!found) return;
  const int refused = failed_recordings_remember(SHOWN_FILE, uuid) ||
    post_uuid(SHOW_FAILED_PATH, uuid);
  printf("FREETVBOXD MANY_ERRORS SHOWN UUID=%s RC=%d\n", uuid, refused);
}

static int64_t file_ended_at(const char *filename) {
  char path[PATH_TEXT];
  const int length = snprintf(path, sizeof path, "%s%s", RECORDINGS_ROOT, filename);
  if (!filename[0] || length < 0 || (size_t)length >= sizeof path) return 0;
  return large_file_modified(path);
}

static void note_recorded_episodes(void) {
  if (!episodes_loaded) episodes_loaded = !recorded_episodes_load(EPISODES_FILE, &episodes);
  cJSON *finished = episodes_loaded ? tvh_get_json(FINISHED_PATH) : NULL;
  if (!finished) return;
  const int added = recorded_episodes_note_finished(&episodes, finished, recorded_span_of);
  cJSON_Delete(finished);
  const int failed = recorded_episodes_save(EPISODES_FILE, &episodes);
  if (added || failed) {
    printf("FREETVBOXD RECORDED_EPISODES ADDED=%d TOTAL=%d RC=%d\n", added, episodes.count, failed);
  }
}

static int recorded_span_of(const char *filename, struct recorded_span *span) {
  char path[PATH_TEXT];
  const int length = snprintf(path, sizeof path, "%s%s", RECORDINGS_ROOT, filename);
  if (!filename[0] || length < 0 || (size_t)length >= sizeof path) return 0;
  span->ended = large_file_modified(path);
  const int seconds = recorded_length_of_file(path, 0);
  span->began = span->ended - seconds;
  return span->ended > 0 && seconds > 0;
}

static int stop_started_reruns(const cJSON *upcoming, const cJSON *rules) {
  if (!episodes_loaded) return 0;
  int changed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (strncmp(tvh_string(entry, "sched_status"), "recording", 9)) continue;
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (was_seen(tvh_string(entry, "uuid"))) continue;
    if (!recording_rules_skips_recorded(rule_comment(rules, tvh_string(entry, "autorec")))) continue;
    if (!recorded_episodes_is_rerun(&episodes, entry)) continue;
    changed += stopped_episodes_turn_off(entry);
  }
  return changed;
}

static void note_seen(const cJSON *upcoming) {
  seen_count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (seen_count == SEEN_LIMIT) return;
    snprintf(seen[seen_count++], sizeof seen[0], "%s", tvh_string(entry, "uuid"));
  }
}

static int was_seen(const char *uuid) {
  for (int i = 0; i < seen_count; i++) if (!strcmp(seen[i], uuid)) return 1;
  return 0;
}

static void airing_of(const struct upcoming *entry, char *key, size_t size) {
  snprintf(key, size, "%s-%lld", entry->channel_uuid, (long long)entry->shown.start);
}

static int apply_repeat_choices(const cJSON *upcoming, const cJSON *rules) {
  if (!episodes_loaded) return 0;
  int changed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    const char *uuid = tvh_string(entry, "uuid");
    if (!strncmp(tvh_string(entry, "sched_status"), "recording", 9)) continue;
    char airing[UI_TEXT];
    recorded_episodes_airing_key(entry, airing, sizeof airing);
    const char *comment = rule_comment(rules, tvh_string(entry, "autorec"));
    const int repeat = recording_rules_skips_recorded(comment) &&
      recorded_episodes_is_repeat(&episodes, upcoming, entry);
    const int enabled = !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
    const int clash_skipped = clash_marks_has(&marks, CLASH_MARK_SKIP, airing);
    if (repeat && (enabled || clash_skipped) && (!enabled || !set_enabled(uuid, 0))) {
      clash_marks_set(&marks, CLASH_MARK_REPEAT, airing, 1);
      clash_marks_set(&marks, CLASH_MARK_SKIP, airing, 0);
      clash_marks_set(&marks, CLASH_MARK_KEEP, uuid, 0);
      changed = 1;
      printf("FREETVBOXD REPEAT SKIP UUID=%s URI=%s\n", uuid, tvh_string(entry, "uri"));
    }
    const int marked = clash_marks_has(&marks, CLASH_MARK_REPEAT, airing);
    if (!repeat && marked && (enabled || !set_enabled(uuid, 1))) {
      changed |= clash_marks_set(&marks, CLASH_MARK_REPEAT, airing, 0);
      cJSON_SetBoolValue(cJSON_GetObjectItem(entry, "enabled"), 1);
      printf("FREETVBOXD REPEAT RECORD UUID=%s URI=%s\n", uuid, tvh_string(entry, "uri"));
    }
  }
  if (changed) clash_marks_save(CLASH_FILE, &marks);
  return changed;
}

static int wanted_channels(const cJSON *rules, const char *rule_uuid) {
  const char *comment = rule_comment(rules, rule_uuid);
  return recording_rules_is_watch(comment)
    ? recording_rules_channels_of(comment) : RECORDING_CHANNELS_BOTH;
}

static const char *rule_comment(const cJSON *rules, const char *rule_uuid) {
  if (!rule_uuid[0]) return "";
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItem(rules, "entries")) {
    if (!strcmp(tvh_string(rule, "uuid"), rule_uuid)) return tvh_string(rule, "comment");
  }
  return "";
}

static int definition_of(const char *channel_uuid) {
  for (int i = 0; i < checked_definition_count; i++) {
    if (!strcmp(checked_definitions[i].uuid, channel_uuid)) return checked_definitions[i].definition;
  }
  return UI_DEFINITION_UNKNOWN;
}

static int radio_channel(const char *channel_uuid) {
  for (int i = 0; i < checked_definition_count; i++) {
    if (!strcmp(checked_definitions[i].uuid, channel_uuid)) return checked_definitions[i].radio;
  }
  return 0;
}

static int guide_has_crids(const cJSON *upcoming) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (strstr(tvh_string(entry, "uri"), "crid://")) return 1;
  }
  return 0;
}

static void let_rules_repeat(const cJSON *grid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if ((int)tvh_number(entry, "record") == RECORDING_RULES_RECORD_ALL) continue;
    char form[FORM_TEXT];
    snprintf(form, sizeof form,
      "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22record%%22%%3A%d%%7D",
      tvh_string(entry, "uuid"), RECORDING_RULES_RECORD_ALL);
    const int failed = tvh_post_form("/api/idnode/save", form);
    printf("FREETVBOXD SERIES_RECORD_ALL UUID=%s RC=%d\n", tvh_string(entry, "uuid"), failed);
  }
}

static int read_rules(const cJSON *grid) {
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == UI_SERIES_LIMIT) break;
    struct rule *out = &fresh_rules[count++];
    memset(out, 0, sizeof *out);
    out->shown.paused = cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
    snprintf(out->shown.uuid, sizeof out->shown.uuid, "%s", tvh_string(entry, "uuid"));
    snprintf(out->channel_uuid, sizeof out->channel_uuid, "%s", tvh_string(entry, "channel"));
    out->shown.start_early = (int)tvh_number(entry, "start_extra");
    out->shown.finish_late = (int)tvh_number(entry, "stop_extra");
    out->shown.keep = recording_rules_keep_of(tvh_string(entry, "comment"));
    out->shown.watch = recording_rules_is_watch(tvh_string(entry, "comment"));
    out->shown.channels = recording_rules_channels_of(tvh_string(entry, "comment"));
    out->shown.record_repeats = !recording_rules_skips_recorded(tvh_string(entry, "comment"));
    out->shown.words = recording_rules_is_words(tvh_string(entry, "comment"));
    out->title_named = out->shown.words;
    const char *name = tvh_string(entry, "name");
    if (name[0]) snprintf(out->shown.title, sizeof out->shown.title, "%s", name);
    else literal_title(tvh_string(entry, "title"), out->shown.title, sizeof out->shown.title);
  }
  return count;
}

static int read_priority_rules(const cJSON *grid) {
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == UI_SERIES_LIMIT) break;
    struct priority_rule *out = &priority_rules[count++];
    snprintf(out->uuid, sizeof out->uuid, "%s", tvh_string(entry, "uuid"));
    out->fetch_rank = recording_priority_fetch_rank(tvh_string(entry, "comment"));
  }
  return count;
}

static int add_missing_rules(int recording_count, int rule_count) {
  for (int i = 0; i < recording_count && rule_count < UI_SERIES_LIMIT; i++) {
    const struct ui_scheduled *entry = &fresh_recordings[i].shown;
    if (!entry->series[0] || find_rule(rule_count, entry->series)) continue;
    struct rule *out = &fresh_rules[rule_count++];
    memset(out, 0, sizeof *out);
    snprintf(out->shown.uuid, sizeof out->shown.uuid, "%s", entry->series);
    snprintf(out->shown.channel, sizeof out->shown.channel, "%s", entry->channel);
    out->shown.keep = RECORDING_RULES_KEEP_ALL;
    out->channel_named = 1;
  }
  return rule_count;
}

static void count_episodes(int recording_count, int rule_count) {
  for (int i = 0; i < recording_count; i++) {
    const struct ui_scheduled *entry = &fresh_recordings[i].shown;
    struct rule *rule = entry->series[0] ? find_rule(rule_count, entry->series) : NULL;
    if (!rule) continue;
    if (!entry->recording_now && !rule->shown.upcoming++) rule->shown.next_start = entry->start;
    if (!rule->title_named && entry->title[0]) {
      snprintf(rule->shown.title, sizeof rule->shown.title, "%s", entry->title);
      rule->title_named = 1;
    }
    if (!rule->channel_named && rule->channel_uuid[0] && entry->channel[0]) {
      snprintf(rule->shown.channel, sizeof rule->shown.channel, "%s", entry->channel);
      rule->channel_named = 1;
    }
  }
}

static void name_rule_channels(int rule_count) {
  int channel_count = -1;
  for (int i = 0; i < rule_count; i++) {
    struct rule *rule = &fresh_rules[i];
    if (rule->channel_named) continue;
    if (!rule->channel_uuid[0]) {
      snprintf(rule->shown.channel, sizeof rule->shown.channel, "Any channel");
      continue;
    }
    if (channel_count < 0) channel_count = tvh_read_guide_channels(channels, UI_GUIDE_CHANNELS);
    for (int at = 0; at < channel_count; at++) {
      if (strcmp(channels[at].uuid, rule->channel_uuid)) continue;
      snprintf(rule->shown.channel, sizeof rule->shown.channel, "%s", channels[at].name);
    }
  }
}

static struct rule *find_rule(int rule_count, const char *uuid) {
  for (int i = 0; i < rule_count; i++) {
    if (!strcmp(fresh_rules[i].shown.uuid, uuid)) return &fresh_rules[i];
  }
  return NULL;
}

static void literal_title(const char *pattern, char *out, size_t size) {
  size_t used = 0;
  const char *at = pattern[0] == '^' ? pattern + 1 : pattern;
  for (; *at && used + 1 < size; at++) {
    if (*at == '\\' && at[1]) {
      out[used++] = *++at;
      continue;
    }
    if (strchr("$()|[]*+?{}.", *at)) break;
    out[used++] = *at;
  }
  out[used] = 0;
}

static void sync_order(const cJSON *rules_grid, int priority_rule_count, int rule_count) {
  fresh_order_count = recording_priority_load(PRIORITY_FILE, fresh_order, PRIORITY_LIMIT);
  if (!rules_grid) return;
  char before[PRIORITY_LIMIT][UI_TEXT];
  const int before_count = fresh_order_count;
  memcpy(before, fresh_order, sizeof before[0] * (size_t)before_count);
  fresh_order_count = recording_priority_merge(fresh_order, fresh_order_count, priority_rules,
    priority_rule_count, PRIORITY_LIMIT);
  const int changed = before_count != fresh_order_count ||
    memcmp(before, fresh_order, sizeof before[0] * (size_t)before_count);
  if (changed) {
    const int failed = recording_priority_save(PRIORITY_FILE,
      (const char (*)[UI_TEXT])fresh_order, fresh_order_count);
    printf("FREETVBOXD PRIORITY MERGED ITEMS=%d RULES=%d RC=%d\n", fresh_order_count, rule_count,
      failed);
  }
}

static int read_channel_networks(void) {
  cJSON *services = tvh_get_json(SERVICES_PATH);
  if (!services) return 0;
  channel_network_count = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(services, "entries")) {
    const char *mux = tvh_string(service, "multiplex_uuid");
    const char *provider = tvh_string(service, "provider");
    const char *network = provider[0] ? provider : tvh_string(service, "multiplex");
    const cJSON *channel;
    cJSON_ArrayForEach(channel, cJSON_GetObjectItem(service, "channel")) {
      if (!cJSON_IsString(channel) || !mux[0]) continue;
      if (channel_network_count == CHANNEL_NETWORK_LIMIT || network_of(channel->valuestring)) continue;
      struct channel_network *out = &channel_networks[channel_network_count++];
      snprintf(out->channel, sizeof out->channel, "%s", channel->valuestring);
      snprintf(out->mux, sizeof out->mux, "%s", mux);
      snprintf(out->network, sizeof out->network, "%s", network);
    }
  }
  cJSON_Delete(services);
  return channel_network_count > 0;
}

static const struct channel_network *network_of(const char *channel_uuid) {
  for (int i = 0; i < channel_network_count; i++) {
    if (!strcmp(channel_networks[i].channel, channel_uuid)) return &channel_networks[i];
  }
  return NULL;
}

static void check_clashes(int recording_count) {
  checked_count = 0;
  fresh_clash_count = 0;
  if (!read_channel_networks()) return;
  for (int i = 0; i < recording_count && checked_count < CLASH_ENTRY_LIMIT; i++) {
    const struct upcoming *entry = &fresh_recordings[i];
    const struct channel_network *network = network_of(entry->channel_uuid);
    if (!network) continue;
    struct clash_entry *out = &checked[checked_count];
    memset(out, 0, sizeof *out);
    snprintf(out->uuid, sizeof out->uuid, "%s", entry->shown.uuid);
    snprintf(out->mux, sizeof out->mux, "%s", network->mux);
    snprintf(out->network, sizeof out->network, "%s", network->network);
    snprintf(out->title, sizeof out->title, "%s", entry->shown.title);
    out->start = entry->start_real;
    out->stop = late_recordings_busy_until(entry->stop_real, entry->shown.recording_now,
      (int64_t)time(NULL));
    out->rank = rank_of(entry);
    out->recording_now = entry->shown.recording_now;
    out->kept = clash_marks_has(&marks, CLASH_MARK_KEEP, entry->shown.uuid);
    checked_index[checked_count++] = i;
  }
  fresh_clash_count = recording_clash_check(checked, checked_count, TUNERS, fresh_clashes,
    UI_CLASH_LIMIT);
  apply_clash_result();
}

static int rank_of(const struct upcoming *entry) {
  const char *id = entry->shown.series[0] ? entry->shown.series : UI_PRIORITY_ONE_OFFS;
  const int rank = recording_priority_rank((const char (*)[UI_TEXT])fresh_order, fresh_order_count,
    id);
  return rank >= 0 ? rank : fresh_order_count;
}

static void apply_clash_result(void) {
  int changed = 0;
  for (int i = 0; i < checked_count; i++) {
    const struct clash_entry *result = &checked[i];
    struct upcoming *entry = &fresh_recordings[checked_index[i]];
    const char *uuid = entry->shown.uuid;
    char airing[UI_TEXT];
    airing_of(entry, airing, sizeof airing);
    if (result->skipped && entry->enabled && !set_enabled(uuid, 0)) {
      entry->enabled = 0;
      changed |= clash_marks_set(&marks, CLASH_MARK_SKIP, airing, 1);
      printf("FREETVBOXD CLASH SKIP UUID=%s NETWORK=%s\n", uuid, result->network);
    }
    if (!result->skipped && !entry->enabled && !set_enabled(uuid, 1)) {
      entry->enabled = 1;
      changed |= clash_marks_set(&marks, CLASH_MARK_SKIP, airing, 0);
      printf("FREETVBOXD CLASH RECORD UUID=%s NETWORK=%s\n", uuid, result->network);
    }
    entry->shown.clash = result->clash;
    entry->shown.clash_skipped = !entry->enabled;
  }
  if (changed) clash_marks_save(CLASH_FILE, &marks);
}

static void prune_clash_marks(const cJSON *upcoming) {
  int changed = 0;
  for (int kind = 0; kind < CLASH_MARK_KINDS; kind++) {
    for (int i = marks.counts[kind] - 1; i >= 0; i--) {
      char id[UI_TEXT];
      snprintf(id, sizeof id, "%s", marks.uuids[kind][i]);
      if (listed(upcoming, (enum clash_mark)kind, id)) continue;
      changed |= clash_marks_set(&marks, (enum clash_mark)kind, id, 0);
    }
  }
  if (changed) clash_marks_save(CLASH_FILE, &marks);
}

static int listed(const cJSON *upcoming, enum clash_mark kind, const char *id) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    char airing[UI_TEXT];
    recorded_episodes_airing_key(entry, airing, sizeof airing);
    const char *own = kind == CLASH_MARK_KEEP ? tvh_string(entry, "uuid") : airing;
    if (!strcmp(own, id)) return 1;
  }
  return 0;
}

static void look_for_watched_clash(int recording_count) {
  pthread_mutex_lock(&schedule_lock);
  const uint32_t event_id = watched_event;
  if (event_id && --watched_refreshes <= 0) watched_event = 0;
  pthread_mutex_unlock(&schedule_lock);
  if (!event_id) return;
  for (int i = 0; i < recording_count; i++) {
    const struct upcoming *entry = &fresh_recordings[i];
    if (entry->broadcast != event_id) continue;
    pthread_mutex_lock(&schedule_lock);
    watched_event = 0;
    pthread_mutex_unlock(&schedule_lock);
    if (entry->shown.clash) build_prompt(entry);
    return;
  }
}

static void build_prompt(const struct upcoming *entry) {
  struct ui_clash_prompt fresh = {0};
  fresh.clash = fresh_clashes[entry->shown.clash - 1];
  snprintf(fresh.title, sizeof fresh.title, "%s", entry->shown.title);
  snprintf(fresh.channel, sizeof fresh.channel, "%s", entry->shown.channel);
  snprintf(fresh.uuid, sizeof fresh.uuid, "%s", entry->shown.uuid);
  snprintf(fresh.series, sizeof fresh.series, "%s", entry->shown.series);
  const struct clash_entry *added = find_checked(entry->shown.uuid);
  if (added) pick_network_to_skip(added, &fresh);
  pthread_mutex_lock(&schedule_lock);
  prompt = fresh;
  prompt_ready = fresh.skip_uuid[0] != 0;
  pthread_mutex_unlock(&schedule_lock);
  printf("FREETVBOXD CLASH PROMPT UUID=%s SKIP=%s\n", fresh.uuid, fresh.skip_name);
}

static void pick_network_to_skip(const struct clash_entry *added, struct ui_clash_prompt *out) {
  const struct clash_entry *loser = NULL;
  for (int i = 0; i < checked_count; i++) {
    const struct clash_entry *entry = &checked[i];
    if (entry->clash != added->clash || !strcmp(entry->mux, added->mux)) continue;
    if (entry->recording_now) continue;
    if (!added->skipped && entry->skipped) {
      loser = entry;
      break;
    }
    if (!loser || entry->rank > loser->rank) loser = entry;
  }
  if (!loser) return;
  snprintf(out->skip_name, sizeof out->skip_name, "%s", loser->network);
  snprintf(out->skip_uuid, sizeof out->skip_uuid, "%s", loser->uuid);
}

static void publish(int recording_count, int rule_count) {
  qsort(fresh_rules, (size_t)rule_count, sizeof fresh_rules[0], compare_rules);
  pthread_mutex_lock(&schedule_lock);
  for (int i = 0; i < recording_count; i++) current.recordings[i] = fresh_recordings[i].shown;
  current.recording_count = recording_count;
  for (int i = 0; i < rule_count; i++) current.series[i] = fresh_rules[i].shown;
  current.series_count = rule_count;
  memcpy(current.clashes, fresh_clashes, sizeof fresh_clashes[0] * (size_t)fresh_clash_count);
  current.clash_count = fresh_clash_count;
  memcpy(published_entries, checked, sizeof checked[0] * (size_t)checked_count);
  published_entry_count = checked_count;
  memcpy(published_networks, channel_networks,
    sizeof channel_networks[0] * (size_t)channel_network_count);
  published_network_count = channel_network_count;
  const int one_offs = recording_priority_rank((const char (*)[UI_TEXT])fresh_order,
    fresh_order_count, UI_PRIORITY_ONE_OFFS);
  published_warm_up_seconds = fresh_warm_up_seconds;
  published_one_off_rank = one_offs >= 0 ? one_offs : fresh_order_count;
  publish_noted_entries();
  if (wanted_order_count < 0) publish_order(rule_count);
  generation++;
  pthread_mutex_unlock(&schedule_lock);
}

static void publish_order(int rule_count) {
  current.order_count = 0;
  for (int i = 0; i < fresh_order_count; i++) {
    const int one_offs = !strcmp(fresh_order[i], UI_PRIORITY_ONE_OFFS);
    if (!one_offs && !find_rule(rule_count, fresh_order[i])) continue;
    snprintf(current.order[current.order_count++], UI_TEXT, "%s", fresh_order[i]);
  }
}

static int hidden(const char *uuid) {
  if (!uuid[0]) return 0;
  for (int i = 0; i < hiding_count; i++) if (!strcmp(hiding[i].uuid, uuid)) return 1;
  return 0;
}

static int compare_recordings(const void *a, const void *b) {
  const struct ui_scheduled *left = &((const struct upcoming *)a)->shown;
  const struct ui_scheduled *right = &((const struct upcoming *)b)->shown;
  return left->start < right->start ? -1 : left->start > right->start;
}

static int compare_rules(const void *a, const void *b) {
  const struct ui_series_rule *left = &((const struct rule *)a)->shown;
  const struct ui_series_rule *right = &((const struct rule *)b)->shown;
  if (left->paused != right->paused) return left->paused ? 1 : -1;
  if (!left->upcoming != !right->upcoming) return left->upcoming ? -1 : 1;
  if (left->next_start != right->next_start) return left->next_start < right->next_start ? -1 : 1;
  return strcasecmp(left->title, right->title);
}

static void add_clash_json(cJSON *root) {
  cJSON *clashes = cJSON_AddArrayToObject(root, "clashes");
  for (int i = 0; i < current.clash_count; i++) {
    const struct ui_clash *clash = &current.clashes[i];
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "start", (double)clash->start);
    cJSON_AddNumberToObject(item, "stop", (double)clash->stop);
    cJSON_AddNumberToObject(item, "tuners", clash->tuners);
    cJSON *networks = cJSON_AddArrayToObject(item, "networks");
    for (int at = 0; at < clash->network_count; at++) {
      cJSON *network = cJSON_CreateObject();
      cJSON_AddStringToObject(network, "name", clash->networks[at].name);
      cJSON_AddStringToObject(network, "shows", clash->networks[at].shows);
      cJSON_AddBoolToObject(network, "skipped", clash->networks[at].skipped);
      cJSON_AddItemToArray(networks, network);
    }
    cJSON_AddItemToArray(clashes, item);
  }
  cJSON *entries = cJSON_AddArrayToObject(root, "entries");
  for (int i = 0; i < current.recording_count; i++) {
    const struct ui_scheduled *recording = &current.recordings[i];
    if (!recording->clash) continue;
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "uuid", recording->uuid);
    cJSON_AddNumberToObject(item, "clash", recording->clash - 1);
    cJSON_AddBoolToObject(item, "skipped", recording->clash_skipped);
    cJSON_AddItemToArray(entries, item);
  }
}

static void add_order_json(cJSON *root) {
  cJSON *order = cJSON_AddArrayToObject(root, "order");
  for (int i = 0; i < current.order_count; i++) {
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "id", current.order[i]);
    cJSON_AddStringToObject(item, "title", order_title(current.order[i]));
    cJSON_AddItemToArray(order, item);
  }
}

static const char *order_title(const char *id) {
  if (!strcmp(id, UI_PRIORITY_ONE_OFFS)) return "One-off recordings";
  for (int i = 0; i < current.series_count; i++) {
    if (!strcmp(current.series[i].uuid, id)) return current.series[i].title;
  }
  return "";
}

static void set_message(const char *text) {
  pthread_mutex_lock(&schedule_lock);
  snprintf(message, sizeof message, "%s", text);
  pthread_mutex_unlock(&schedule_lock);
}

static int64_t monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec;
}

#include <arpa/inet.h>
#include <ctype.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "monotonic.h"
#include "recorded_length.h"
#include "recording_damage.h"
#include "tvh.h"
#include "ui_up_next_rules.h"
#include "tvh_streams.h"
#include "stopped_episodes.h"

#define CHILDRENS_GENRE 5
#ifndef TVH_PORT
#define TVH_PORT 9981
#endif
#define RESPONSE_LIMIT (4 * 1024 * 1024)
#define TIMEOUT_SECONDS 10
#define USUAL_BANDWIDTH_MHZ 7
#define TV_TAG_NAME "TV channels"
#define RADIO_TAG_NAME "Radio channels"
#define SD_TAG_NAME "SDTV"
#define HD_TAGS 3
#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define FIRST_READ_SIZE 65536
#define STREAMS_WAIT_MS 2000
#define STREAMS_BYTES 65536

struct request_limits {
  int milliseconds;
  size_t bytes;
  int whole_request;
};

static const struct request_limits usual_limits = {TIMEOUT_SECONDS * 1000, RESPONSE_LIMIT, 0};

struct type_tags {
  char *tv;
  char *radio;
  char *sd;
  char *hd[HD_TAGS];
};

static const char *const hd_tag_names[HD_TAGS] = {"HDTV", "FHDTV", "UHDTV"};

static char *http_get(const char *path);
static char *http_post(const char *path, const char *form);
static int post_uuid(const char *path, const char *uuid);
static void block_rerecord(const char *uuid);
static int add_recordings(const cJSON *grid, int active_only, tvh_gone_fn gone, int want_gone,
  struct ui_recording *recordings, int count, int limit);
static int records_now(const cJSON *entry);
static void fill_recording(const cJSON *entry, int recording_now, struct ui_recording *out);
static int has_childrens_genre(const cJSON *entry);
static int recorded_seconds(const cJSON *entry, int planned_seconds);
static char *http_request(const char *method, const char *path, const char *form, size_t *size);
static char *limited_request(const char *method, const char *path, const char *form, size_t *size,
  const struct request_limits *limits);
static int read_response(int fd, const struct request_limits *limits, char **out, size_t *used);
static void wait_at_most(int fd, int64_t ms);
static int connect_local(int milliseconds);
static int send_request(int fd, const char *method, const char *path, const char *form);
static int is_listed_channel(const cJSON *channel, const char *tv_tag, const char *radio_tag);
static int is_radio_channel(const cJSON *channel, const char *tv_tag, const char *radio_tag);
static cJSON *get_json(const char *path);
static const char *string_of(const cJSON *object, const char *name);
static double number_of(const cJSON *object, const char *name);
static char *tag_uuid_in(const cJSON *tags, const char *name);
static int find_type_tags(struct type_tags *tags);
static void free_type_tags(struct type_tags *tags);
static enum ui_definition definition_of(const cJSON *channel, const struct type_tags *tags);
static int has_tag(const cJSON *channel, const char *tag);
static const cJSON *now_event(const cJSON *events, const char *channel_uuid);
static int channel_offers_subtitles(const cJSON *services, int *answering);
static int service_offers_subtitles(const char *service_uuid);
static int compare_channels(const void *a, const void *b);
static int compare_guide_channels(const void *a, const void *b);
static void describe_recording(const cJSON *entry, int length_seconds, char *out, size_t size);

int tvh_read_channels(struct ui_channel *channels, int limit) {
  cJSON *grid = get_json("/api/channel/grid?limit=1000&sort=number");
  if (!grid) return -1;
  struct type_tags tags;
  if (find_type_tags(&tags)) {
    cJSON_Delete(grid);
    return -1;
  }
  cJSON *events = get_json("/api/epg/events/grid?mode=now&limit=1000");
  int count = 0;
  int streams_answering = 1;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (!is_listed_channel(channel, tags.tv, tags.radio)) continue;
    struct ui_channel *out = &channels[count++];
    memset(out, 0, sizeof *out);
    out->number = (int)number_of(channel, "number");
    out->radio = is_radio_channel(channel, tags.tv, tags.radio);
    out->definition = definition_of(channel, &tags);
    snprintf(out->name, sizeof out->name, "%s", string_of(channel, "name"));
    snprintf(out->uuid, sizeof out->uuid, "%s", string_of(channel, "uuid"));
    const cJSON *services = cJSON_GetObjectItem(channel, "services");
    const cJSON *first_service = cJSON_GetArrayItem(services, 0);
    if (cJSON_IsString(first_service)) {
      snprintf(out->service, sizeof out->service, "%s", first_service->valuestring);
    }
    out->subtitles_offered = channel_offers_subtitles(services, &streams_answering);
    const cJSON *now = now_event(events, string_of(channel, "uuid"));
    const char *title = string_of(now, "title");
    if (title[0]) snprintf(out->now, sizeof out->now, "Now: %s", title);
    out->now_rating = ui_rating_from_age((int)number_of(now, "ageRating"));
  }
  qsort(channels, (size_t)count, sizeof channels[0], compare_channels);
  free_type_tags(&tags);
  cJSON_Delete(events);
  cJSON_Delete(grid);
  return count;
}

int tvh_now_age(const char *channel_uuid) {
  char path[128];
  snprintf(path, sizeof path, "/api/epg/events/grid?mode=now&limit=1&channel=%s", channel_uuid);
  cJSON *events = get_json(path);
  if (!events) return -1;
  const int age = (int)number_of(now_event(events, channel_uuid), "ageRating");
  cJSON_Delete(events);
  return age;
}

int tvh_recording_age(const char *uuid, char *channel_uuid, size_t size) {
  cJSON *grid = get_json("/api/dvr/entry/grid_finished?limit=2000");
  if (!grid) return -1;
  int age = -1;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(string_of(entry, "uuid"), uuid)) continue;
    age = (int)number_of(entry, "age_rating");
    snprintf(channel_uuid, size, "%s", string_of(entry, "channel"));
    break;
  }
  cJSON_Delete(grid);
  return age;
}

int tvh_read_recordings(struct ui_recording *recordings, int limit, tvh_gone_fn gone) {
  cJSON *grid = get_json("/api/dvr/entry/grid_finished?limit=2000&sort=start&dir=DESC");
  if (!grid) return -1;
  cJSON *upcoming = get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  if (!upcoming) {
    cJSON_Delete(grid);
    return -1;
  }
  int count = add_recordings(upcoming, 1, gone, 0, recordings, 0, limit);
  count = add_recordings(grid, 0, gone, 0, recordings, count, limit);
  count = add_recordings(grid, 0, gone, 1, recordings, count, limit);
  cJSON_Delete(upcoming);
  cJSON_Delete(grid);
  return count;
}

int tvh_still_records(const char *uuid) {
  cJSON *upcoming = get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  if (!upcoming) return 1;
  int records = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!strcmp(string_of(entry, "uuid"), uuid)) records = records_now(entry);
  }
  cJSON_Delete(upcoming);
  return records;
}

int tvh_remove_recording(const char *uuid) {
  return post_uuid("/api/idnode/delete", uuid);
}

int tvh_stop_recording(const char *uuid) {
  stopped_episodes_note(uuid);
  const int failed = post_uuid("/api/dvr/entry/stop", uuid);
  if (!failed) block_rerecord(uuid);
  return failed;
}

int tvh_set_recording_protected(const char *uuid, int protected) {
  if (!uuid[0]) return 1;
  for (const char *at = uuid; *at; at++) if (!isxdigit((unsigned char)*at)) return 1;
  char form[192];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22removal%%22%%3A%d%%7D", uuid,
    protected ? TVH_KEEP_FOREVER : 0);
  return tvh_post_form("/api/idnode/save", form);
}

enum tvh_finding tvh_find_finished(const char *uuid, struct tvh_finished *out) {
  cJSON *grid = get_json("/api/dvr/entry/grid_finished?limit=2000");
  if (!grid) return TVH_NO_ANSWER;
  enum tvh_finding finding = TVH_NOT_FOUND;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(string_of(entry, "uuid"), uuid)) continue;
    snprintf(out->path, sizeof out->path, "%s", string_of(entry, "filename"));
    out->protected = number_of(entry, "removal") == TVH_KEEP_FOREVER;
    finding = TVH_FOUND;
    break;
  }
  cJSON_Delete(grid);
  return finding;
}

static int add_recordings(const cJSON *grid, int active_only, tvh_gone_fn gone, int want_gone,
  struct ui_recording *recordings, int count, int limit) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    const int recording_now = records_now(entry);
    if (active_only && !recording_now) continue;
    if (number_of(entry, "fileremoved") || !string_of(entry, "filename")[0]) continue;
    if (!active_only && gone(string_of(entry, "uuid")) != want_gone) continue;
    fill_recording(entry, recording_now, &recordings[count++]);
  }
  return count;
}

int tvh_status(const char *path) {
  const int fd = connect_local(TIMEOUT_SECONDS * 1000);
  if (fd < 0) return -1;
  if (send_request(fd, "GET", path, NULL)) {
    close(fd);
    return -1;
  }
  char head[32] = "";
  ssize_t used = 0;
  while (used < (ssize_t)sizeof head - 1) {
    const ssize_t got = read(fd, head + used, sizeof head - 1 - (size_t)used);
    if (got <= 0) break;
    used += got;
  }
  close(fd);
  head[used > 0 ? used : 0] = 0;
  int status = -1;
  return sscanf(head, "HTTP/1.%*d %d", &status) == 1 ? status : -1;
}

int tvh_answering(void) {
  char *body = http_get("/api/serverinfo");
  const int answered = body != NULL;
  free(body);
  return answered;
}

static int records_now(const cJSON *entry) {
  return !strncmp(string_of(entry, "sched_status"), "recording", 9);
}

static void fill_recording(const cJSON *entry, int recording_now, struct ui_recording *out) {
  memset(out, 0, sizeof *out);
  snprintf(out->title, sizeof out->title, "%s", string_of(entry, "disp_title"));
  out->rating = ui_rating_from_age((int)number_of(entry, "age_rating"));
  out->childrens = has_childrens_genre(entry);
  const int planned_seconds = (int)number_of(entry, "duration");
  const int length_seconds = recording_now
    ? planned_seconds
    : recorded_seconds(entry, planned_seconds);
  describe_recording(entry, length_seconds, out->detail, sizeof out->detail);
  snprintf(out->path, sizeof out->path, "%s", string_of(entry, "filename"));
  snprintf(out->uuid, sizeof out->uuid, "%s", string_of(entry, "uuid"));
  snprintf(out->subtitle, sizeof out->subtitle, "%s", string_of(entry, "disp_subtitle"));
  snprintf(out->channel, sizeof out->channel, "%s", string_of(entry, "channelname"));
  snprintf(out->channel_uuid, sizeof out->channel_uuid, "%s", string_of(entry, "channel"));
  snprintf(out->series, sizeof out->series, "%s", string_of(entry, "autorec"));
  ui_episode_numbers(string_of(entry, "episode_disp"), &out->season, &out->episode);
  out->start_time = (int64_t)number_of(entry, "start");
  out->duration_seconds = length_seconds;
  const double stop = number_of(entry, "stop_real");
  out->stop_time = (int64_t)(stop > 0 ? stop : number_of(entry, "stop"));
  const double started = number_of(entry, "start_real");
  const double created = number_of(entry, "create");
  if (recording_now) out->began_at = (int64_t)(created > started ? created : started);
  if (recording_now && started > 0) out->duration_seconds = (int)(time(NULL) - (time_t)started);
  out->size_bytes = (int64_t)number_of(entry, "filesize");
  out->recording_now = recording_now;
  out->protected = number_of(entry, "removal") == TVH_KEEP_FOREVER;
  out->damaged = recording_damaged(entry, length_seconds);
}

static int has_childrens_genre(const cJSON *entry) {
  const cJSON *genre;
  cJSON_ArrayForEach(genre, cJSON_GetObjectItem(entry, "genre")) {
    if (cJSON_IsNumber(genre) && genre->valueint >> 4 == CHILDRENS_GENRE) return 1;
  }
  return 0;
}

static int recorded_seconds(const cJSON *entry, int planned_seconds) {
  char host_path[512];
  const int written = snprintf(host_path, sizeof host_path, "%s%s", ALPINE_ROOT,
    string_of(entry, "filename"));
  if (written <= 0 || (size_t)written >= sizeof host_path) return planned_seconds;
  return recorded_length_of_file(host_path, planned_seconds);
}

int tvh_read_guide_channels(struct tvh_guide_channel *channels, int limit) {
  cJSON *grid = get_json("/api/channel/grid?limit=1000&sort=number");
  if (!grid) return -1;
  struct type_tags tags;
  if (find_type_tags(&tags)) {
    cJSON_Delete(grid);
    return -1;
  }
  int count = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (!is_listed_channel(channel, tags.tv, tags.radio)) continue;
    struct tvh_guide_channel *out = &channels[count++];
    memset(out, 0, sizeof *out);
    out->number = (int)number_of(channel, "number");
    out->radio = is_radio_channel(channel, tags.tv, tags.radio);
    snprintf(out->uuid, sizeof out->uuid, "%s", string_of(channel, "uuid"));
    snprintf(out->name, sizeof out->name, "%s", string_of(channel, "name"));
    snprintf(out->icon, sizeof out->icon, "%s", string_of(channel, "icon_public_url"));
  }
  qsort(channels, (size_t)count, sizeof channels[0], compare_guide_channels);
  free_type_tags(&tags);
  cJSON_Delete(grid);
  return count;
}

cJSON *tvh_get_json(const char *path) {
  return get_json(path);
}

cJSON *tvh_get_json_within(const char *path, int milliseconds, size_t bytes) {
  const struct request_limits limits = {milliseconds, bytes, 1};
  size_t size = 0;
  char *body = limited_request("GET", path, NULL, &size, &limits);
  if (!body) return NULL;
  cJSON *json = cJSON_Parse(body);
  free(body);
  return json;
}

char *tvh_get_bytes(const char *path, size_t *size) {
  return http_request("GET", path, NULL, size);
}

int tvh_post_form(const char *path, const char *form) {
  size_t size = 0;
  char *body = http_request("POST", path, form, &size);
  if (!body) return 1;
  free(body);
  return 0;
}

cJSON *tvh_post_json(const char *path, const char *form) {
  char *body = http_post(path, form);
  if (!body) return NULL;
  cJSON *json = cJSON_Parse(body);
  free(body);
  return json;
}

int tvh_read_series_rules(struct tvh_series_rule *rules, int limit) {
  cJSON *grid = get_json("/api/dvr/autorec/grid?limit=1000");
  if (!grid) return -1;
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    struct tvh_series_rule *out = &rules[count++];
    snprintf(out->uuid, sizeof out->uuid, "%s", string_of(entry, "uuid"));
    snprintf(out->name, sizeof out->name, "%s", string_of(entry, "name"));
    snprintf(out->channel, sizeof out->channel, "%s", string_of(entry, "channel"));
    snprintf(out->comment, sizeof out->comment, "%s", string_of(entry, "comment"));
    out->enabled = !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
  }
  cJSON_Delete(grid);
  return count;
}

const char *tvh_string(const cJSON *object, const char *name) {
  return string_of(object, name);
}

double tvh_number(const cJSON *object, const char *name) {
  return number_of(object, name);
}

static const char *const audio_preference[] = {"MPEG2AUDIO", "AAC", "AAC-LATM", "AC3", "EAC3"};
#define AUDIO_PREFERENCES (sizeof audio_preference / sizeof audio_preference[0])
#define TVH_AUDIO_DESCRIPTION 3

static int is_video_type(const char *type) {
  return !strcmp(type, "MPEG2VIDEO") || !strcmp(type, "H264") || !strcmp(type, "HEVC");
}

static unsigned audio_rank(const char *type) {
  for (unsigned i = 0; i < AUDIO_PREFERENCES; i++) if (!strcmp(type, audio_preference[i])) return i;
  return AUDIO_PREFERENCES;
}

static void keep_audio_track(struct ts_tracks *tracks, const cJSON *stream, uint16_t pid,
  const char *type) {
  if (audio_rank(type) == AUDIO_PREFERENCES || tracks->audio_count >= TS_AUDIO_LIMIT) return;
  struct ts_audio_track *track = &tracks->audio[tracks->audio_count++];
  memset(track, 0, sizeof *track);
  track->pid = pid;
  snprintf(track->codec, sizeof track->codec, "%s", type);
  snprintf(track->language, sizeof track->language, "%s", string_of(stream, "language"));
  track->description = number_of(stream, "audio_type") == TVH_AUDIO_DESCRIPTION;
}

static void order_tracks(struct ts_tracks *tracks, uint16_t main_pid) {
  struct ts_audio_track ordered[TS_AUDIO_LIMIT];
  int used = 0;
  const int main_index = ts_tracks_find(tracks, main_pid);
  if (main_index >= 0) ordered[used++] = tracks->audio[main_index];
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < tracks->audio_count; i++) {
      if (i == main_index || tracks->audio[i].description != pass) continue;
      ordered[used++] = tracks->audio[i];
    }
  }
  memcpy(tracks->audio, ordered, sizeof ordered[0] * (size_t)used);
  tracks->audio_count = used;
}

static void pick_streams(const cJSON *streams, struct tvh_live_service *service) {
  unsigned best_audio = AUDIO_PREFERENCES;
  struct ts_tracks *tracks = &service->tracks;
  const cJSON *stream;
  cJSON_ArrayForEach(stream, streams) {
    const char *type = string_of(stream, "type");
    const uint16_t pid = (uint16_t)number_of(stream, "pid");
    if (!strcmp(type, "PCR")) service->pcr_pid = pid;
    if (is_video_type(type) && !service->video_pid) {
      service->video_pid = pid;
      snprintf(service->video_type, sizeof service->video_type, "%s", type);
    }
    keep_audio_track(tracks, stream, pid, type);
    tvh_streams_keep_teletext(tracks, pid, type);
    const unsigned rank = audio_rank(type);
    if (rank >= best_audio || number_of(stream, "audio_type") != 0) continue;
    best_audio = rank;
    service->audio_pid = pid;
    snprintf(service->audio_type, sizeof service->audio_type, "%s", type);
  }
  const uint16_t clock_pid = service->video_pid ? service->video_pid : service->audio_pid;
  if (!service->pcr_pid) service->pcr_pid = clock_pid;
  tvh_streams_settle_teletext(tracks);
  order_tracks(tracks, service->audio_pid);
}

static void read_mux_tuning(const char *mux_name, struct tvh_live_service *service) {
  cJSON *muxes = get_json("/api/mpegts/mux/grid?limit=200");
  const cJSON *mux;
  cJSON_ArrayForEach(mux, cJSON_GetObjectItem(muxes, "entries")) {
    if (strcmp(string_of(mux, "name"), mux_name)) continue;
    const char *at = strstr(string_of(mux, "iptv_url"), "/mux/");
    if (!at) continue;
    char *end = NULL;
    service->frequency_hz = (uint32_t)strtoul(at + 5, &end, 10);
    service->bandwidth_mhz = *end == '/' ? (uint32_t)strtoul(end + 1, NULL, 10)
      : USUAL_BANDWIDTH_MHZ;
  }
  cJSON_Delete(muxes);
}

static void mux_name_of(const char *service_name, char *out, size_t size) {
  out[0] = 0;
  const char *start = strchr(service_name, '/');
  if (!start) return;
  start++;
  const char *end = strchr(start, '/');
  const size_t length = end ? (size_t)(end - start) : strlen(start);
  snprintf(out, size, "%.*s", (int)length, start);
}

int tvh_read_live_service(const char *service_uuid, struct tvh_live_service *service) {
  memset(service, 0, sizeof *service);
  char path[160];
  snprintf(path, sizeof path, "/api/service/streams?uuid=%s", service_uuid);
  cJSON *streams = get_json(path);
  if (!streams) return 1;
  pick_streams(cJSON_GetObjectItem(streams, "streams"), service);
  char mux_name[64];
  mux_name_of(string_of(streams, "name"), mux_name, sizeof mux_name);
  cJSON_Delete(streams);
  if (!service->video_pid && !service->audio_pid) return 2;
  read_mux_tuning(mux_name, service);
  return service->frequency_hz ? 0 : 3;
}

static void describe_recording(const cJSON *entry, int length_seconds, char *out, size_t size) {
  const time_t start = (time_t)number_of(entry, "start");
  struct tm local;
  localtime_r(&start, &local);
  char date[48];
  strftime(date, sizeof date, "%A %-d %B", &local);
  const int minutes = (int)((length_seconds + 30) / 60);
  char length[32];
  if (minutes >= 60 && minutes % 60) snprintf(length, sizeof length, "%dh %d min", minutes / 60, minutes % 60);
  else if (minutes >= 60) snprintf(length, sizeof length, "%dh", minutes / 60);
  else snprintf(length, sizeof length, "%d min", minutes);
  const char *subtitle = string_of(entry, "disp_subtitle");
  const char *channel = string_of(entry, "channelname");
  if (subtitle[0]) snprintf(out, size, "%s · %s · %s", subtitle, date, length);
  else snprintf(out, size, "%s · %s · %s", channel, date, length);
}

static char *tag_uuid_in(const cJSON *tags, const char *name) {
  char *uuid = NULL;
  const cJSON *tag;
  cJSON_ArrayForEach(tag, cJSON_GetObjectItem(tags, "entries")) {
    if (!uuid && strcmp(string_of(tag, "name"), name) == 0) uuid = strdup(string_of(tag, "uuid"));
  }
  return uuid;
}

static int find_type_tags(struct type_tags *tags) {
  memset(tags, 0, sizeof *tags);
  cJSON *grid = get_json("/api/channeltag/grid?limit=200");
  if (!grid) return 1;
  tags->tv = tag_uuid_in(grid, TV_TAG_NAME);
  tags->radio = tag_uuid_in(grid, RADIO_TAG_NAME);
  tags->sd = tag_uuid_in(grid, SD_TAG_NAME);
  for (int i = 0; i < HD_TAGS; i++) tags->hd[i] = tag_uuid_in(grid, hd_tag_names[i]);
  cJSON_Delete(grid);
  return 0;
}

static void free_type_tags(struct type_tags *tags) {
  free(tags->tv);
  free(tags->radio);
  free(tags->sd);
  for (int i = 0; i < HD_TAGS; i++) free(tags->hd[i]);
}

static enum ui_definition definition_of(const cJSON *channel, const struct type_tags *tags) {
  for (int i = 0; i < HD_TAGS; i++) {
    if (tags->hd[i] && has_tag(channel, tags->hd[i])) return UI_DEFINITION_HD;
  }
  if (tags->sd && has_tag(channel, tags->sd)) return UI_DEFINITION_SD;
  return UI_DEFINITION_UNKNOWN;
}

static int is_listed_channel(const cJSON *channel, const char *tv_tag, const char *radio_tag) {
  if (!cJSON_IsTrue(cJSON_GetObjectItem(channel, "enabled"))) return 0;
  if (!tv_tag) return 1;
  return has_tag(channel, tv_tag) || (radio_tag && has_tag(channel, radio_tag));
}

static int is_radio_channel(const cJSON *channel, const char *tv_tag, const char *radio_tag) {
  if (!radio_tag || !has_tag(channel, radio_tag)) return 0;
  return !tv_tag || !has_tag(channel, tv_tag);
}

static int has_tag(const cJSON *channel, const char *tag) {
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "tags")) {
    if (cJSON_IsString(item) && strcmp(item->valuestring, tag) == 0) return 1;
  }
  return 0;
}

static const cJSON *now_event(const cJSON *events, const char *channel_uuid) {
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(events, "entries")) {
    if (strcmp(string_of(event, "channelUuid"), channel_uuid) == 0) return event;
  }
  return NULL;
}

static int channel_offers_subtitles(const cJSON *services, int *answering) {
  int offered = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, services) {
    if (!cJSON_IsString(service)) continue;
    const int answer = *answering
      ? service_offers_subtitles(service->valuestring)
      : TVH_SUBTITLES_UNKNOWN;
    if (answer == 1) return 1;
    if (answer != TVH_SUBTITLES_UNKNOWN) continue;
    *answering = 0;
    offered = TVH_SUBTITLES_UNKNOWN;
  }
  return offered;
}

static int service_offers_subtitles(const char *service_uuid) {
  char path[160];
  snprintf(path, sizeof path, "/api/service/streams?uuid=%s", service_uuid);
  cJSON *streams = tvh_get_json_within(path, STREAMS_WAIT_MS, STREAMS_BYTES);
  if (!streams) return TVH_SUBTITLES_UNKNOWN;
  const int offered = tvh_streams_offer_subtitles(cJSON_GetObjectItem(streams, "streams"));
  cJSON_Delete(streams);
  return offered;
}

static int compare_channels(const void *a, const void *b) {
  return ((const struct ui_channel *)a)->number - ((const struct ui_channel *)b)->number;
}

static int compare_guide_channels(const void *a, const void *b) {
  return ((const struct tvh_guide_channel *)a)->number -
    ((const struct tvh_guide_channel *)b)->number;
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static cJSON *get_json(const char *path) {
  char *body = http_get(path);
  if (!body) return NULL;
  cJSON *json = cJSON_Parse(body);
  free(body);
  return json;
}

static int connect_local(int milliseconds) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  struct timeval timeout = {milliseconds / 1000, (milliseconds % 1000) * 1000};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_port = htons(TVH_PORT);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(fd, (struct sockaddr *)&address, sizeof address)) {
    close(fd);
    return -1;
  }
  return fd;
}

static void block_rerecord(const char *uuid) {
  char form[160];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22norerecord%%22%%3Atrue%%7D", uuid);
  if (tvh_post_form("/api/idnode/save", form)) printf("FREETVBOXD NORERECORD FAILED UUID=%s\n", uuid);
}

static int post_uuid(const char *path, const char *uuid) {
  if (!uuid[0]) return 1;
  for (const char *at = uuid; *at; at++) if (!isxdigit((unsigned char)*at)) return 1;
  char form[96];
  snprintf(form, sizeof form, "uuid=%s", uuid);
  char *body = http_post(path, form);
  if (!body) return 2;
  free(body);
  return 0;
}

static char *http_get(const char *path) {
  size_t size = 0;
  return http_request("GET", path, NULL, &size);
}

static char *http_post(const char *path, const char *form) {
  size_t size = 0;
  return http_request("POST", path, form, &size);
}

static int send_request(int fd, const char *method, const char *path, const char *form) {
  const size_t form_length = form ? strlen(form) : 0;
  char header[1024];
  const int length = form
    ? snprintf(header, sizeof header, "%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nConnection: close\r\n"
      "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: %zu\r\n\r\n", method,
      path, form_length)
    : snprintf(header, sizeof header,
      "%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", method, path);
  if (length < 0 || length >= (int)sizeof header) return 1;
  if (write(fd, header, (size_t)length) != length) return 1;
  return form_length && write(fd, form, form_length) != (ssize_t)form_length;
}

static char *http_request(const char *method, const char *path, const char *form, size_t *size) {
  return limited_request(method, path, form, size, &usual_limits);
}

static char *limited_request(const char *method, const char *path, const char *form, size_t *size,
  const struct request_limits *limits) {
  const int fd = connect_local(limits->milliseconds);
  if (fd < 0) return NULL;
  if (send_request(fd, method, path, form)) {
    close(fd);
    return NULL;
  }
  char *response = NULL;
  size_t used = 0;
  const int cut_short = read_response(fd, limits, &response, &used);
  close(fd);
  if (!response) return NULL;
  response[used] = 0;
  char *body = strstr(response, "\r\n\r\n");
  const int failed = cut_short && limits->whole_request;
  if (failed || strncmp(response, "HTTP/1.", 7) || !strstr(response, " 200 ") || !body) {
    free(response);
    return NULL;
  }
  *size = used - (size_t)(body + 4 - response);
  memmove(response, body + 4, *size + 1);
  return response;
}

static int read_response(int fd, const struct request_limits *limits, char **out, size_t *used) {
  const int64_t deadline = monotonic_ms() + limits->milliseconds;
  size_t capacity = limits->bytes < FIRST_READ_SIZE ? limits->bytes : FIRST_READ_SIZE;
  char *response = malloc(capacity + 1);
  *used = 0;
  int cut_short = 1;
  for (;;) {
    if (!response) break;
    if (limits->whole_request && monotonic_ms() > deadline) break;
    if (*used == capacity) {
      if (capacity >= limits->bytes) break;
      capacity = capacity * 2 < limits->bytes ? capacity * 2 : limits->bytes;
      char *grown = realloc(response, capacity + 1);
      if (!grown) break;
      response = grown;
    }
    if (limits->whole_request) wait_at_most(fd, deadline - monotonic_ms());
    const ssize_t got = read(fd, response + *used, capacity - *used);
    if (got < 0) break;
    if (!got) {
      cut_short = 0;
      break;
    }
    *used += (size_t)got;
  }
  *out = response;
  return cut_short;
}

static void wait_at_most(int fd, int64_t ms) {
  const long kept = ms > 0 ? (long)ms : 1;
  struct timeval timeout = {kept / 1000, (kept % 1000) * 1000};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
}

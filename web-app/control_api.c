#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "../freetvboxd/guide_event.h"
#include "control_api.h"
#include "upstream.h"

#define FREETVBOXD_POWER "/power"
#define FREETVBOXD_SETTINGS "/settings"
#define FREETVBOXD_RESTART "/restart"
#define FREETVBOXD_GUIDE_UPDATE "/guide/update"
#define FREETVBOXD_CHANNEL_SCAN "/channels/scan"
#define FREETVBOXD_SIGNAL_GROUPS "/signal/groups"
#define FREETVBOXD_STATUS_CHECK "/status/check"
#define FREETVBOXD_INTERNET_SPEED "/internet-speed"
#define FREETVBOXD_SLEEP_TIMER "/sleep-timer"
#define FREETVBOXD_REMINDERS "/reminders"
#define FREETVBOXD_FAVOURITES "/favourites"
#define FREETVBOXD_STREAMS "/streams"
#define FREETVBOXD_AUDIO "/audio"
#define FREETVBOXD_WATCH "/watch"
#define FREETVBOXD_PARENTAL "/parental"
#define FREETVBOXD_KIDS_MENU "/kids-menu"
#define FREETVBOXD_PARENTAL_LOCKED "/parental/locked?recording="
#define STREAM_CHECK_SECONDS 80
#define STREAM_LOGO_BYTES (160 * 1024)
#define STREAM_ID_DIGITS 16
#define FREETVBOXD_BY_TIME "/schedule/by-time"
#define EVENT_DIGITS_LIMIT 10

static const struct api_config *settings;
static pthread_mutex_t favourites_lock = PTHREAD_MUTEX_INITIALIZER;

static int relay_get(int client, const char *path);
static int relay_patiently(int client, const char *path, const char *body);
static int relay_stream_logo(int client, const struct http_request *request);
static int send_stream_logo(int client, const char *query);
static int relay_with_body(int client, const char *method, const char *path, const char *body);
static int relay_cjson(int client, const char *method, const char *path, cJSON *json);
static const char *event_refusal(const cJSON *loaded, const cJSON *event, int *status);
static cJSON *loaded_event(uint32_t event_id);
static cJSON *tvheadend_json(const char *path);
static int read_event_id(const cJSON *item, uint32_t *event_id);
static int audio_track_count(int *count);
static int relay_audio(int client, const char *path);
static const char *string_of(const cJSON *object, const char *name);
static int fail(int client, int status, const char *message);

void control_api_configure(const struct api_config *config) {
  settings = config;
}

int control_api_power(int client) {
  return relay_get(client, FREETVBOXD_POWER);
}

int control_api_set_power(int client, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  const char *state = string_of(body, "state");
  const cJSON *tv = cJSON_GetObjectItem(body, "tv");
  const int wake = !strcmp(state, "on");
  const int valid = (wake || !strcmp(state, "standby")) && (!tv || cJSON_IsBool(tv));
  const int tv_wanted = !tv || cJSON_IsTrue(tv);
  cJSON_Delete(body);
  if (!valid) return fail(client, 400, "Send a state of on or standby, and tv as true or false");
  char path[64];
  snprintf(path, sizeof path, "%s/%s?tv=%d", FREETVBOXD_POWER, wake ? "wake" : "standby",
    tv_wanted);
  return relay_get(client, path);
}

int control_api_settings(int client) {
  return relay_get(client, FREETVBOXD_SETTINGS);
}

int control_api_change_settings(int client, const struct http_request *request) {
  return relay_with_body(client, "PATCH", FREETVBOXD_SETTINGS, request->body);
}

int control_api_restart(int client) {
  return relay_get(client, FREETVBOXD_RESTART);
}

int control_api_update_guide(int client) {
  return relay_get(client, FREETVBOXD_GUIDE_UPDATE);
}

int control_api_channel_scan(int client) {
  return relay_get(client, FREETVBOXD_CHANNEL_SCAN);
}

int control_api_signal(int client) {
  return relay_get(client, FREETVBOXD_SIGNAL_GROUPS);
}

int control_api_check_status(int client) {
  return relay_with_body(client, "POST", FREETVBOXD_STATUS_CHECK, NULL);
}

int control_api_internet_speed(int client, const struct http_request *request) {
  return relay_with_body(client, request->method, FREETVBOXD_INTERNET_SPEED, NULL);
}

int control_api_sleep_timer(int client, const struct http_request *request) {
  if (!strcmp(request->method, "GET")) return relay_get(client, FREETVBOXD_SLEEP_TIMER);
  const int post = !strcmp(request->method, "POST");
  return relay_with_body(client, request->method, FREETVBOXD_SLEEP_TIMER,
    post ? request->body : NULL);
}

int control_api_record_by_time(int client, const struct http_request *request) {
  if (!strcmp(request->method, "GET")) return relay_get(client, FREETVBOXD_BY_TIME);
  return relay_with_body(client, "POST", FREETVBOXD_BY_TIME, request->body);
}

int control_api_check_by_time(int client, const struct http_request *request) {
  return relay_with_body(client, "POST", FREETVBOXD_BY_TIME "/check", request->body);
}

int control_api_reminders(int client) {
  return relay_get(client, FREETVBOXD_REMINDERS);
}

int control_api_add_reminder(int client, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  uint32_t event_id = 0;
  const int read = read_event_id(cJSON_GetObjectItem(body, "event_id"), &event_id);
  cJSON_Delete(body);
  if (!read) return fail(client, 400, "Send the event_id of a programme in the guide");
  int status = 0;
  const char *problem = "";
  cJSON *reminder = control_api_reminder_for_event(event_id, &status, &problem);
  if (!reminder) return fail(client, status, problem);
  return relay_cjson(client, "POST", FREETVBOXD_REMINDERS, reminder);
}

int control_api_remove_reminder(int client, const char *event_id) {
  const size_t digits = strspn(event_id, "0123456789");
  const int zero = strtoul(event_id, NULL, 10) == 0;
  if (!digits || digits > EVENT_DIGITS_LIMIT || event_id[digits] || zero) {
    return fail(client, 404, "No reminder for that programme");
  }
  char path[64];
  snprintf(path, sizeof path, "%s/%s", FREETVBOXD_REMINDERS, event_id);
  return relay_with_body(client, "DELETE", path, NULL);
}

int control_api_favourites(int client, const struct http_request *request) {
  if (!strcmp(request->method, "GET")) return relay_get(client, FREETVBOXD_FAVOURITES);
  control_api_lock_favourites();
  const int status = relay_with_body(client, "PUT", FREETVBOXD_FAVOURITES, request->body);
  control_api_unlock_favourites();
  return status;
}

void control_api_lock_favourites(void) {
  pthread_mutex_lock(&favourites_lock);
}

void control_api_unlock_favourites(void) {
  pthread_mutex_unlock(&favourites_lock);
}

int control_api_streams(int client, const struct http_request *request, const char *route) {
  static const char *const posts[] = {"/add", "/try", "/change", "/delete", "/order", "/check",
    "/recheck"};
  const int get = !strcmp(request->method, "GET");
  const int post = !strcmp(request->method, "POST");
  if (get && !*route) return relay_get(client, FREETVBOXD_STREAMS);
  if (!strcmp(route, "/logo") && get) return send_stream_logo(client, request->query);
  if (!strcmp(route, "/logo") && post) return relay_stream_logo(client, request);
  if (!strcmp(route, "/logo")) return fail(client, 405, "Use GET or POST");
  for (size_t i = 0; i < sizeof posts / sizeof posts[0]; i++) {
    if (strcmp(route, posts[i])) continue;
    if (!post) return fail(client, 405, "Use POST");
    char path[64];
    snprintf(path, sizeof path, "%s%s", FREETVBOXD_STREAMS, posts[i]);
    return relay_patiently(client, path, request->body);
  }
  return 0;
}

int control_api_audio(int client) {
  return relay_audio(client, FREETVBOXD_AUDIO);
}

int control_api_choose_audio(int client, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  const cJSON *index = cJSON_GetObjectItem(body, "index");
  const int read = cJSON_IsNumber(index) && index->valuedouble == (double)index->valueint &&
    index->valueint >= 0;
  const int wanted = read ? index->valueint : -1;
  cJSON_Delete(body);
  if (!read) return fail(client, 400, "Send the index of an audio track");
  int count = 0;
  const int status = audio_track_count(&count);
  if (status == 404) return fail(client, 409, "No TV screen on this box");
  if (status != 200) return fail(client, 502, "No response from the box");
  if (!count) return fail(client, 409, "Nothing is playing on the TV");
  if (wanted >= count) return fail(client, 404, "No audio track with that index");
  char path[32];
  snprintf(path, sizeof path, "%s/%d", FREETVBOXD_AUDIO, wanted);
  return relay_audio(client, path);
}

int control_api_watch(int client, const struct http_request *request) {
  return relay_with_body(client, "POST", FREETVBOXD_WATCH, request->body);
}

int control_api_parental(int client) {
  return relay_get(client, FREETVBOXD_PARENTAL);
}

int control_api_change_parental(int client, const struct http_request *request) {
  return relay_with_body(client, "PATCH", FREETVBOXD_PARENTAL, request->body);
}

int control_api_kids_menu(int client, const struct http_request *request) {
  if (!strcmp(request->method, "GET")) return relay_get(client, FREETVBOXD_KIDS_MENU);
  return relay_with_body(client, "PATCH", FREETVBOXD_KIDS_MENU, request->body);
}

int control_api_kids_menu_action(int client, const struct http_request *request,
  const char *action) {
  char path[64];
  snprintf(path, sizeof path, "%s/%s", FREETVBOXD_KIDS_MENU, action);
  return relay_with_body(client, "POST", path, request->body);
}

int control_api_recording_locked(int client, const char *uuid) {
  char path[96];
  snprintf(path, sizeof path, "%s%s", FREETVBOXD_PARENTAL_LOCKED, uuid);
  return relay_get(client, path);
}

static int relay_get(int client, const char *path) {
  struct upstream_response response;
  const int failed = upstream_get(&settings->freetvboxd_control, path, &response);
  return api_relay_json(client, failed, &response);
}

static int relay_patiently(int client, const char *path, const char *body) {
  const struct upstream patient = {settings->freetvboxd_control.port, STREAM_CHECK_SECONDS};
  struct upstream_response response;
  const int failed = upstream_send(&patient, "POST", path, "application/json", body, &response);
  return api_relay_json(client, failed, &response);
}

static int relay_stream_logo(int client, const struct http_request *request) {
  const long size = request->content_length;
  if (size <= 0 || size > STREAM_LOGO_BYTES) {
    return fail(client, size > 0 ? 413 : 400, "Choose a smaller picture");
  }
  char *body = calloc(1, (size_t)size + 1);
  if (!body) return fail(client, 503, "Out of memory");
  size_t have = request->body_size;
  memcpy(body, request->body, have);
  while (have < (size_t)size) {
    const ssize_t got = recv(client, body + have, (size_t)size - have, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    have += (size_t)got;
  }
  const int status = have == (size_t)size
    ? relay_patiently(client, FREETVBOXD_STREAMS "/logo", body)
    : fail(client, 400, "The upload stopped part way");
  free(body);
  return status;
}

static int send_stream_logo(int client, const char *query) {
  static const char wanted[] = "id=stream-";
  const size_t digits = strncmp(query, wanted, sizeof wanted - 1) ? 0
    : strspn(query + sizeof wanted - 1, "0123456789abcdef");
  if (digits != STREAM_ID_DIGITS) return fail(client, 400, "Send the id of a stream");
  char path[64];
  snprintf(path, sizeof path, "%s/logo?%.*s", FREETVBOXD_STREAMS,
    (int)(sizeof wanted - 1 + digits), query);
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd_control, path, &response)) {
    return fail(client, 502, "No response from the box");
  }
  const int status = response.status;
  if (status == 200) {
    http_reply(client, 200, "image/png", "Cache-Control: private, max-age=86400\r\n",
      response.body, response.size);
  }
  upstream_response_free(&response);
  return status == 200 ? status : fail(client, 404, "This stream has no logo");
}

static int relay_with_body(int client, const char *method, const char *path, const char *body) {
  struct upstream_response response;
  const int failed = upstream_send(&settings->freetvboxd_control, method, path,
    body ? "application/json" : NULL, body, &response);
  return api_relay_json(client, failed, &response);
}

static int relay_cjson(int client, const char *method, const char *path, cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text) return fail(client, 503, "Out of memory");
  const int status = relay_with_body(client, method, path, text);
  free(text);
  return status;
}

cJSON *control_api_reminder_for_event(uint32_t event_id, int *status, const char **problem) {
  cJSON *loaded = loaded_event(event_id);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(loaded, "entries"), 0);
  *problem = event_refusal(loaded, event, status);
  if (*problem) {
    cJSON_Delete(loaded);
    return NULL;
  }
  cJSON *reminder = cJSON_CreateObject();
  cJSON_AddNumberToObject(reminder, "event_id", event_id);
  cJSON_AddNumberToObject(reminder, "start", cJSON_GetObjectItem(event, "start")->valuedouble);
  cJSON_AddNumberToObject(reminder, "stop", cJSON_GetObjectItem(event, "stop")->valuedouble);
  cJSON_AddNumberToObject(reminder, "channel_number", atoi(string_of(event, "channelNumber")));
  cJSON_AddStringToObject(reminder, "channel_uuid", string_of(event, "channelUuid"));
  cJSON_AddStringToObject(reminder, "channel", string_of(event, "channelName"));
  cJSON_AddStringToObject(reminder, "title", string_of(event, "title"));
  cJSON_Delete(loaded);
  return reminder;
}

static const char *event_refusal(const cJSON *loaded, const cJSON *event, int *status) {
  const cJSON *start = cJSON_GetObjectItem(event, "start");
  const cJSON *stop = cJSON_GetObjectItem(event, "stop");
  *status = 502;
  if (!loaded) return "No response from the TV service";
  *status = 404;
  const int listed = string_of(event, "title")[0] && cJSON_IsNumber(start) &&
    cJSON_IsNumber(stop);
  if (!listed) return "That programme is no longer in the guide";
  *status = 409;
  return start->valuedouble <= (double)time(NULL) ? "That programme has already started" : NULL;
}

static cJSON *loaded_event(uint32_t event_id) {
  return guide_event_load(tvheadend_json, event_id);
}

static cJSON *tvheadend_json(const char *path) {
  struct upstream_response response;
  if (upstream_get(&settings->tvheadend, path, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json;
}

static int read_event_id(const cJSON *item, uint32_t *event_id) {
  const int whole = cJSON_IsNumber(item) && item->valuedouble >= 1 &&
    item->valuedouble <= UINT32_MAX && item->valuedouble == (double)(uint32_t)item->valuedouble;
  if (whole) *event_id = (uint32_t)item->valuedouble;
  return whole;
}

static int audio_track_count(int *count) {
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd_control, FREETVBOXD_AUDIO, &response)) return 502;
  const int status = response.status;
  cJSON *json = status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  const cJSON *playing = cJSON_GetObjectItem(json, "playing");
  const int is_playing = cJSON_IsNumber(playing) && playing->valueint;
  *count = is_playing ? cJSON_GetArraySize(cJSON_GetObjectItem(json, "tracks")) : 0;
  cJSON_Delete(json);
  return status;
}

static int relay_audio(int client, const char *path) {
  struct upstream_response response;
  const int failed = upstream_get(&settings->freetvboxd_control, path, &response);
  if (!failed && response.status == 404) {
    upstream_response_free(&response);
    return fail(client, 409, "No TV screen on this box");
  }
  return api_relay_json(client, failed, &response);
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int fail(int client, int status, const char *message) {
  http_reply_error(client, status, message);
  return status;
}

#include <stdio.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "own_stream_rules.h"
#include "parental_api.h"

static const char *const limit_names[UI_LIMIT_COUNT] = {
  [UI_LIMIT_NONE] = "none",
  [UI_LIMIT_G] = "g",
  [UI_LIMIT_PG] = "pg",
  [UI_LIMIT_M] = "m",
  [UI_LIMIT_MA15] = "ma15",
};

static int read_item(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static int read_pin(const cJSON *item, struct parental_patch *patch, char *problem, size_t size);
static int read_limit(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static int read_unrated(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static int read_channel(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static int read_pin_needed(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static int read_pin_time(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static int read_unlock_minutes(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size);
static void add_time(cJSON *json, const char *name, int minute);
static int read_lock_pin(const cJSON *json, const char *name, char *out, size_t out_size);
static void wipe_string(const cJSON *json, const char *name);
static int hex_uuid(const char *text);
static int refuse(char *problem, size_t size, const char *message);

int parental_patch_read(const char *body, struct parental_patch *patch, char *problem,
  size_t size) {
  memset(patch, 0, sizeof *patch);
  cJSON *json = body ? cJSON_Parse(body) : NULL;
  int failed = !cJSON_IsObject(json);
  if (failed) refuse(problem, size, "Send a JSON object");
  for (const cJSON *item = json ? json->child : NULL; item && !failed; item = item->next) {
    failed = read_item(item, patch, problem, size);
  }
  const int changes = patch->has_limit || patch->has_unrated || patch->has_channel ||
    patch->has_hours || patch->has_unlock;
  if (!failed && !changes) {
    failed = refuse(problem, size, "Send rating_limit, unrated_needs_pin, channel, "
      "pin_needed, pin_from, pin_until or unlock_minutes");
  }
  wipe_string(json, "pin");
  cJSON_Delete(json);
  if (failed) parental_patch_wipe(patch);
  return failed;
}

int parental_patch_protects(const struct parental_patch *patch) {
  return (patch->has_limit && patch->limit != UI_LIMIT_NONE) ||
    (patch->has_unrated && patch->unrated_needs_pin) ||
    (patch->has_channel && patch->channel_blocked);
}

enum parental_gate parental_patch_gate(const struct parental_patch *patch, int lock_on) {
  if (lock_on) return PARENTAL_GATE_CHECK_PIN;
  return parental_patch_protects(patch) ? PARENTAL_GATE_NEEDS_LOCK : PARENTAL_GATE_OPEN;
}

struct ui_pin_hours parental_patch_hours(const struct parental_patch *patch,
  struct ui_pin_hours current) {
  if (patch->has_limited) current.limited = patch->hours.limited;
  if (patch->has_from) current.from = patch->hours.from;
  if (patch->has_until) current.until = patch->hours.until;
  return current;
}

void parental_patch_wipe(struct parental_patch *patch) {
  memset(patch->pin, 0, sizeof patch->pin);
  patch->has_pin = 0;
}

char *parental_api_json(const struct parental_state *state) {
  const struct ui_parental parental = {
    state->lock_on, state->limit, state->unrated_needs_pin, state->blocked_count, state->hours,
    state->unlock_minutes, 0,
  };
  cJSON *json = cJSON_CreateObject();
  cJSON_AddBoolToObject(json, "lock_on", state->lock_on != 0);
  cJSON_AddBoolToObject(json, "active", ui_parental_active(&parental));
  cJSON_AddNumberToObject(json, "wait_seconds", state->wait_seconds);
  cJSON_AddStringToObject(json, "rating_limit",
    limit_names[ui_rating_limit_checked((int)state->limit)]);
  cJSON_AddBoolToObject(json, "unrated_needs_pin", state->unrated_needs_pin != 0);
  cJSON_AddStringToObject(json, "pin_needed", state->hours.limited ? "set_hours" : "always");
  add_time(json, "pin_from", state->hours.from);
  add_time(json, "pin_until", state->hours.until);
  cJSON_AddNumberToObject(json, "unlock_minutes", state->unlock_minutes);
  cJSON *blocked = cJSON_AddArrayToObject(json, "blocked_channels");
  for (int i = 0; i < state->blocked_count; i++) {
    cJSON_AddItemToArray(blocked, cJSON_CreateString(state->blocked[i]));
  }
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

char *parental_api_pin_error(const char *message, int wait_seconds) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "error", message);
  cJSON_AddNumberToObject(json, "wait_seconds", wait_seconds);
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

int settings_lock_request_read(const char *body, int needs_new_pin,
  struct settings_lock_request *request, char *problem, size_t size) {
  memset(request, 0, sizeof *request);
  cJSON *json = body && *body ? cJSON_Parse(body) : cJSON_CreateObject();
  int failed = !cJSON_IsObject(json);
  if (failed) refuse(problem, size, "Send a JSON object");
  const int pin = failed ? 0 : read_lock_pin(json, "pin", request->pin, sizeof request->pin);
  const int old_pin = failed ? 0 : read_lock_pin(json, "old_pin", request->old_pin,
    sizeof request->old_pin);
  request->has_pin = pin > 0;
  request->has_old_pin = old_pin > 0;
  if (!failed && (pin < 0 || (needs_new_pin && !pin))) {
    failed = refuse(problem, size, "Send a pin of 4 digits");
  }
  if (!failed && old_pin < 0) failed = refuse(problem, size, "Send an old_pin of 4 digits");
  wipe_string(json, "pin");
  wipe_string(json, "old_pin");
  cJSON_Delete(json);
  if (failed) settings_lock_request_wipe(request);
  return failed;
}

enum settings_lock_gate settings_lock_request_gate(const struct settings_lock_request *request,
  int lock_on) {
  if (!lock_on) return SETTINGS_LOCK_GATE_OPEN;
  return request->has_old_pin
    ? SETTINGS_LOCK_GATE_CHECK_OLD_PIN
    : SETTINGS_LOCK_GATE_NEEDS_OLD_PIN;
}

void settings_lock_request_wipe(struct settings_lock_request *request) {
  memset(request, 0, sizeof *request);
}

static int read_lock_pin(const cJSON *json, const char *name, char *out, size_t out_size) {
  const cJSON *item = cJSON_GetObjectItem(json, name);
  if (!item) return 0;
  if (!cJSON_IsString(item) || !settings_lock_valid_pin(item->valuestring)) return -1;
  snprintf(out, out_size, "%s", item->valuestring);
  return 1;
}

static void wipe_string(const cJSON *json, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(json, name);
  if (cJSON_IsString(item)) memset(item->valuestring, 0, strlen(item->valuestring));
}

static int read_item(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  const char *name = item->string;
  if (!strcmp(name, "pin")) return read_pin(item, patch, problem, size);
  if (!strcmp(name, "rating_limit")) return read_limit(item, patch, problem, size);
  if (!strcmp(name, "unrated_needs_pin")) return read_unrated(item, patch, problem, size);
  if (!strcmp(name, "channel")) return read_channel(item, patch, problem, size);
  if (!strcmp(name, "pin_needed")) return read_pin_needed(item, patch, problem, size);
  if (!strcmp(name, "pin_from")) return read_pin_time(item, patch, problem, size);
  if (!strcmp(name, "pin_until")) return read_pin_time(item, patch, problem, size);
  if (!strcmp(name, "unlock_minutes")) return read_unlock_minutes(item, patch, problem, size);
  snprintf(problem, size, "Unknown field %s", name);
  return 1;
}

static int read_pin(const cJSON *item, struct parental_patch *patch, char *problem, size_t size) {
  if (!cJSON_IsString(item) || !settings_lock_valid_pin(item->valuestring)) {
    return refuse(problem, size, "Send a pin of 4 digits");
  }
  snprintf(patch->pin, sizeof patch->pin, "%s", item->valuestring);
  patch->has_pin = 1;
  return 0;
}

static int read_limit(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  for (int i = 0; cJSON_IsString(item) && i < UI_LIMIT_COUNT; i++) {
    if (strcmp(item->valuestring, limit_names[i])) continue;
    patch->has_limit = 1;
    patch->limit = (enum ui_rating_limit)i;
    return 0;
  }
  return refuse(problem, size, "Send a rating_limit of none, g, pg, m or ma15");
}

static int read_unrated(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  if (!cJSON_IsBool(item)) return refuse(problem, size, "Send unrated_needs_pin as true or false");
  patch->has_unrated = 1;
  patch->unrated_needs_pin = cJSON_IsTrue(item);
  return 0;
}

static int read_channel(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  const cJSON *uuid = cJSON_GetObjectItem(item, "uuid");
  const cJSON *blocked = cJSON_GetObjectItem(item, "blocked");
  const int valid = cJSON_IsObject(item) && cJSON_IsString(uuid) && hex_uuid(uuid->valuestring) &&
    cJSON_IsBool(blocked);
  if (!valid) return refuse(problem, size, "Send channel as {\"uuid\": ..., \"blocked\": true}");
  snprintf(patch->channel_uuid, sizeof patch->channel_uuid, "%s", uuid->valuestring);
  patch->has_channel = 1;
  patch->channel_blocked = cJSON_IsTrue(blocked);
  return 0;
}

static int read_pin_needed(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  const char *text = cJSON_IsString(item) ? item->valuestring : "";
  if (strcmp(text, "always") && strcmp(text, "set_hours")) {
    return refuse(problem, size, "Send pin_needed as always or set_hours");
  }
  patch->has_hours = 1;
  patch->has_limited = 1;
  patch->hours.limited = !strcmp(text, "set_hours");
  return 0;
}

static int read_pin_time(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  int hour = -1;
  int minute = -1;
  char after = 0;
  const char *text = cJSON_IsString(item) ? item->valuestring : "";
  const int shaped = strlen(text) == 5 && strspn(text, "0123456789") == 2 && text[2] == ':' &&
    sscanf(text, "%2d:%2d%c", &hour, &minute, &after) == 2;
  const int valid = shaped && hour < 24 && minute < 60 && minute % UI_PIN_HOURS_STEP == 0;
  if (!valid) {
    snprintf(problem, size, "Send %s as a 24-hour time in 15-minute steps, such as 20:30",
      item->string);
    return 1;
  }
  const int from = !strcmp(item->string, "pin_from");
  patch->has_hours = 1;
  if (from) patch->has_from = 1;
  else patch->has_until = 1;
  *(from ? &patch->hours.from : &patch->hours.until) = hour * 60 + minute;
  return 0;
}

static int read_unlock_minutes(const cJSON *item, struct parental_patch *patch, char *problem,
  size_t size) {
  const int whole = cJSON_IsNumber(item) && item->valuedouble == (double)item->valueint;
  if (!whole || !ui_unlock_minutes_valid(item->valueint)) {
    return refuse(problem, size, "Send unlock_minutes of 0, 15, 30, 60, 120 or 180");
  }
  patch->has_unlock = 1;
  patch->unlock_minutes = item->valueint;
  return 0;
}

static void add_time(cJSON *json, const char *name, int minute) {
  char text[16];
  snprintf(text, sizeof text, "%02d:%02d", minute / 60 % 24, minute % 60);
  cJSON_AddStringToObject(json, name, text);
}

static int hex_uuid(const char *text) {
  if (own_stream_id_good(text)) return 1;
  const size_t length = strlen(text);
  return length && length < UI_CHANNEL_UUID_SIZE &&
    strspn(text, "0123456789abcdefABCDEF") == length;
}

static int refuse(char *problem, size_t size, const char *message) {
  snprintf(problem, size, "%s", message);
  return 1;
}

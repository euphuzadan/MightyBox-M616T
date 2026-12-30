#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "api.h"
#include "control_api.h"
#include "guide_api.h"
#include "mcp_actions.h"
#include "mcp_guide.h"
#include "mcp_text.h"
#include "mcp_tools.h"

#define TYPICAL_HD_GB_PER_HOUR 2.0
#define LOW_SPACE_HOURS 20
#define MOST_HOURS 100000
#define HOT_DISK_CELSIUS 60
#define HOT_BOX_CELSIUS 90
#define SHORT_GUIDE_DAYS 2
#define LINK_ERRORS_WORTH_A_WARNING 10
#define STREAM_CHECK_SECONDS 40
#define STREAM_ID_PREFIX "stream-"
#define FAVOURITE_LIMIT 200
#define PROBLEM_SIZE 256
#define SIGNAL_NAME_CHARACTERS 60

static int add_summary(struct mcp_call *call, const cJSON *signal);
static void add_update(cJSON *output, const cJSON *update);
static double add_disk(cJSON *output, const cJSON *sensors);
static void add_network(const struct mcp_call *call, cJSON *output);
static int tuners_in_use(const cJSON *tuners);
static void add_stopped_player(cJSON *problems, const cJSON *stopped);
static void add_problems(cJSON *problems, const cJSON *sensors, double hours_left,
  const cJSON *signal);
static void add_disk_problems(cJSON *problems, const cJSON *disk);
static void add_guide_problem(cJSON *problems, const cJSON *sensors);
static void add_problem(cJSON *problems, const char *format, ...)
  __attribute__((format(printf, 2, 3)));
static void add_signal(cJSON *output, const cJSON *signal);
static void add_settings(cJSON *output, const cJSON *settings);
static int includes(const struct mcp_call *call, const char *part);
static int remove_reminder(struct mcp_call *call, const cJSON *event, int listed);
static int add_reminder(struct mcp_call *call, const cJSON *event, int listed);
static int has_reminder(const cJSON *reminders, double event_id);
static int change_favourites(struct mcp_call *call, const cJSON *channels, const cJSON *streams);
static cJSON *picked_uuids(struct mcp_call *call, const char *field, const cJSON *channels,
  const cJSON *streams);
static cJSON *merged_favourites(struct mcp_call *call, const cJSON *now, const cJSON *add,
  const cJSON *remove);
static int names_text(const cJSON *list, const char *text);
static cJSON *favourite_row(const void *context, int index);
static int stream_known(struct mcp_call *call, const cJSON *streams, const char *address);
static int stream_refused(struct mcp_call *call, const cJSON *check);
static const cJSON *stream_with(const cJSON *streams, const char *id);

int mcp_box_status(struct mcp_call *call) {
  const int summary = !mcp_has(call, "include") || includes(call, "summary");
  cJSON *signal = mcp_peek_box(call, "/signal/groups");
  int refused = summary ? add_summary(call, signal) : 0;
  if (!refused && includes(call, "signal")) {
    if (signal) add_signal(call->output, signal);
    else refused = mcp_refuse(call, "box_busy");
  }
  if (!refused && includes(call, "settings")) {
    struct api_answer settings = {0, NULL};
    refused = mcp_ask_box(call, "GET", "/settings", NULL, MCP_BOX_SECONDS, &settings);
    if (!refused) add_settings(call->output, settings.json);
    api_answer_free(&settings);
  }
  cJSON_Delete(signal);
  return refused;
}

int mcp_change_settings(struct mcp_call *call) {
  if (!cJSON_GetArraySize(call->input)) {
    return mcp_refuse_with(call, "bad_input", "Give at least one setting. Call box_status with "
      "include settings to see the names and values.");
  }
  struct api_answer answer = {0, NULL};
  const int refused = mcp_ask_box(call, "PATCH", "/settings", cJSON_Duplicate(call->input, 1),
    MCP_BOX_SECONDS, &answer);
  if (!refused) add_settings(call->output, answer.json);
  api_answer_free(&answer);
  return refused;
}

int mcp_set_reminder(struct mcp_call *call) {
  if (mcp_clock_missing(call)) return 1;
  struct mcp_programme programme;
  if (mcp_resolve_programme(call, mcp_text(call, "programme_id"), &programme)) return 1;
  struct api_answer reminders = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/reminders", NULL, MCP_BOX_SECONDS, &reminders);
  if (!refused) refused = mcp_key_refused(call);
  if (!refused) {
    const int listed = has_reminder(cJSON_GetObjectItemCaseSensitive(reminders.json, "reminders"),
      mcp_number_of(programme.event, "id"));
    refused = mcp_switch(call, "on", 1) ? add_reminder(call, programme.event, listed)
      : remove_reminder(call, programme.event, listed);
  }
  if (!refused) {
    cJSON_AddBoolToObject(call->output, "reminder", mcp_switch(call, "on", 1));
    mcp_add_text(call->output, "title", mcp_string_of(programme.event, "title"),
      MCP_TITLE_CHARACTERS);
    mcp_add_text(call->output, "channel_name", programme.channel_name, MCP_TITLE_CHARACTERS);
    mcp_add_time(call->output, "start", mcp_number_of(programme.event, "start"));
  }
  api_answer_free(&reminders);
  cJSON_Delete(programme.event);
  return refused;
}

int mcp_change_favourites(struct mcp_call *call) {
  const cJSON *add = cJSON_GetObjectItemCaseSensitive(call->input, "add");
  const cJSON *remove = cJSON_GetObjectItemCaseSensitive(call->input, "remove");
  if (!cJSON_GetArraySize(add) && !cJSON_GetArraySize(remove)) {
    return mcp_refuse_field(call, "add", "or remove needs at least one channel.");
  }
  if (mcp_has(call, "position") && !cJSON_GetArraySize(add)) {
    return mcp_refuse_field(call, "position", "needs add.");
  }
  cJSON *channels = guide_api_channels();
  if (!channels) return mcp_refuse(call, "recorder_silent");
  cJSON *streams = mcp_peek_box(call, "/streams");
  control_api_lock_favourites();
  const int refused = change_favourites(call, channels, streams);
  control_api_unlock_favourites();
  cJSON_Delete(streams);
  cJSON_Delete(channels);
  return refused;
}

int mcp_add_stream(struct mcp_call *call) {
  const char *address = mcp_text(call, "address");
  if (strncasecmp(address, "http://", 7) && strncasecmp(address, "https://", 8)) {
    return mcp_refuse(call, "address_refused");
  }
  struct api_answer before = {0, NULL};
  struct api_answer check = {0, NULL};
  struct api_answer after = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/streams", NULL, MCP_BOX_SECONDS, &before) ||
    stream_known(call, before.json, address);
  if (!refused) {
    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "address", address);
    const int status = mcp_try_box(call, "POST", "/streams/check", body, STREAM_CHECK_SECONDS,
      &check);
    refused = status == 400 ? mcp_refuse(call, "address_refused")
      : status != 200 ? mcp_refuse_answer(call, &check)
      : stream_refused(call, check.json) || mcp_key_refused(call);
  }
  if (!refused) {
    cJSON *body = cJSON_CreateObject();
    cJSON *wish = cJSON_CreateObject();
    cJSON_AddItemToArray(cJSON_AddArrayToObject(body, "streams"), wish);
    mcp_add_text(wish, "name", mcp_text(call, "name"), MCP_TITLE_CHARACTERS);
    cJSON_AddStringToObject(wish, "address", address);
    cJSON_AddBoolToObject(wish, "radio", strcmp(mcp_string_of(check.json, "kind"), "tv"));
    refused = mcp_ask_box(call, "POST", "/streams/add", body, MCP_BOX_SECONDS, &after);
  }
  const cJSON *added = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(after.json, "added"),
    0);
  const cJSON *stream = cJSON_IsString(added) ? stream_with(after.json, added->valuestring) : NULL;
  if (!refused && !stream) refused = mcp_refuse(call, "already_added");
  if (!refused) {
    cJSON_AddStringToObject(call->output, "stream_id", mcp_string_of(stream, "id"));
    mcp_add_text(call->output, "name", mcp_string_of(stream, "name"), MCP_TITLE_CHARACTERS);
    cJSON_AddStringToObject(call->output, "kind", mcp_true_of(stream, "radio") ? "radio" : "tv");
    cJSON_AddNumberToObject(call->output, "number", mcp_number_of(stream, "number"));
  }
  api_answer_free(&before);
  api_answer_free(&check);
  api_answer_free(&after);
  return refused;
}

static int add_summary(struct mcp_call *call, const cJSON *signal) {
  struct api_answer status = {0, NULL};
  if (mcp_ask_box(call, "GET", "/status", NULL, MCP_BOX_SECONDS, &status)) {
    api_answer_free(&status);
    return 1;
  }
  cJSON *output = call->output;
  const cJSON *sensors = cJSON_GetObjectItemCaseSensitive(status.json, "sensors");
  const double guide_days = mcp_number_of(sensors, "guide_days");
  const double uptime = mcp_number_of(sensors, "uptime_seconds");
  mcp_add_text(output, "version", mcp_string_of(status.json, "version"), MCP_TITLE_CHARACTERS);
  add_update(output, cJSON_GetObjectItemCaseSensitive(status.json, "update"));
  const double hours_left = add_disk(output, sensors);
  if (mcp_number_of(sensors, "box_celsius") > 0) {
    cJSON_AddNumberToObject(output, "box_celsius", mcp_number_of(sensors, "box_celsius"));
  }
  add_network(call, output);
  cJSON_AddNumberToObject(output, "tuners_in_use",
    tuners_in_use(cJSON_GetObjectItemCaseSensitive(status.json, "tuners")));
  if (guide_days > 0) cJSON_AddNumberToObject(output, "guide_days", guide_days);
  if (uptime > 0) mcp_add_time(output, "up_since", (double)call->now - uptime);
  cJSON *problems = cJSON_AddArrayToObject(output, "problems");
  add_stopped_player(problems, cJSON_GetObjectItemCaseSensitive(status.json, "player_stopped"));
  add_problems(problems, sensors, hours_left, signal);
  api_answer_free(&status);
  return 0;
}

static void add_update(cJSON *output, const cJSON *update) {
  if (!cJSON_IsObject(update)) return;
  cJSON *json = cJSON_AddObjectToObject(output, "update");
  mcp_add_text(json, "state", mcp_string_of(update, "state"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "available", mcp_string_of(update, "available"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "waiting", mcp_string_of(update, "waiting"), MCP_TITLE_CHARACTERS);
}

static double add_disk(cJSON *output, const cJSON *sensors) {
  const cJSON *health = cJSON_GetObjectItemCaseSensitive(sensors, "disk");
  const double measured = mcp_number_of(sensors, "recording_gb_per_hour");
  const double rate = measured > 0 ? measured : TYPICAL_HD_GB_PER_HOUR;
  cJSON *space = api_disk_json();
  const int known = cJSON_IsObject(space);
  const double free_bytes = mcp_number_of(space, "free_bytes");
  const double hours_left = known ? fmin(free_bytes / 1e9 / rate, MOST_HOURS) : LOW_SPACE_HOURS;
  cJSON *json = cJSON_AddObjectToObject(output, "disk");
  if (known) {
    cJSON_AddNumberToObject(json, "free_gb", mcp_gigabytes(free_bytes));
    cJSON_AddNumberToObject(json, "total_gb",
      mcp_gigabytes(mcp_number_of(space, "total_bytes")));
    cJSON_AddNumberToObject(json, "hours_of_hd_left", (int)hours_left);
  }
  if (mcp_number_of(health, "checked") > 0) {
    cJSON_AddBoolToObject(json, "healthy", mcp_number_of(health, "passed") > 0 &&
      mcp_number_of(health, "worn_sectors") <= 0);
  }
  if (mcp_number_of(health, "celsius") > 0) {
    cJSON_AddNumberToObject(json, "celsius", mcp_number_of(health, "celsius"));
  }
  cJSON_Delete(space);
  return hours_left;
}

static void add_network(const struct mcp_call *call, cJSON *output) {
  cJSON *network = mcp_peek_box(call, "/network");
  const char *kind = mcp_string_of(network, "kind");
  if (kind[0]) {
    cJSON *json = cJSON_AddObjectToObject(output, "network");
    mcp_add_text(json, "kind", kind, MCP_TITLE_CHARACTERS);
    if (!strcmp(kind, "wifi")) {
      cJSON_AddNumberToObject(json, "bars", mcp_number_of(network, "bars"));
    }
  }
  cJSON_Delete(network);
}

static int tuners_in_use(const cJSON *tuners) {
  int count = 0;
  const cJSON *tuner;
  cJSON_ArrayForEach(tuner, tuners) count += strcmp(mcp_string_of(tuner, "state"), "idle") != 0;
  return count;
}

static void add_stopped_player(cJSON *problems, const cJSON *stopped) {
  if (!cJSON_IsObject(stopped)) return;
  add_problem(problems, "%s. %s", mcp_string_of(stopped, "title"),
    mcp_string_of(stopped, "detail"));
}

static void add_problems(cJSON *problems, const cJSON *sensors, double hours_left,
  const cJSON *signal) {
  const double box_celsius = mcp_number_of(sensors, "box_celsius");
  if (!mcp_recorder_answers()) add_problem(problems, "The recorder does not answer.");
  if (hours_left < LOW_SPACE_HOURS) {
    add_problem(problems, "The disk has room for only about %d hours of HD.", (int)hours_left);
  }
  add_disk_problems(problems, cJSON_GetObjectItemCaseSensitive(sensors, "disk"));
  if (box_celsius >= HOT_BOX_CELSIUS) {
    add_problem(problems, "The box is hot (%.0f °C). Keep the vents clear.", box_celsius);
  }
  add_guide_problem(problems, sensors);
  const cJSON *group;
  cJSON_ArrayForEach(group, cJSON_GetObjectItemCaseSensitive(signal, "groups")) {
    if (!mcp_true_of(group, "weak")) continue;
    char name[PROBLEM_SIZE / 2];
    mcp_text_clean(mcp_string_of(group, "name"), SIGNAL_NAME_CHARACTERS, MCP_TEXT_ONE_LINE, name,
      sizeof name);
    add_problem(problems, "The signal is weak on %s.", name);
  }
}

static void add_disk_problems(cJSON *problems, const cJSON *disk) {
  const double celsius = mcp_number_of(disk, "celsius");
  const int checked = mcp_number_of(disk, "checked") > 0;
  if (checked && mcp_number_of(disk, "passed") <= 0) {
    add_problem(problems, "The disk is failing. Copy recordings you want to keep.");
  }
  else if (checked && mcp_number_of(disk, "worn_sectors") > 0) {
    add_problem(problems, "The disk has worn areas. Copy recordings you want to keep.");
  }
  else if (checked && mcp_number_of(disk, "new_link_errors") >= LINK_ERRORS_WORTH_A_WARNING) {
    add_problem(problems, "The disk had connection errors since the box started.");
  }
  if (celsius >= HOT_DISK_CELSIUS) {
    add_problem(problems, "The disk is hot (%.0f °C). Keep the vents clear.", celsius);
  }
}

static void add_guide_problem(cJSON *problems, const cJSON *sensors) {
  const double days = mcp_number_of(sensors, "guide_days");
  if (days < 0) add_problem(problems, "The guide has no programmes yet.");
  else if (mcp_number_of(sensors, "guide_programmes") > 0 && days < SHORT_GUIDE_DAYS) {
    add_problem(problems, "The guide has programmes for only the next %d hours.",
      (int)(days * 24));
  }
}

static void add_problem(cJSON *problems, const char *format, ...) {
  char text[PROBLEM_SIZE];
  va_list values;
  va_start(values, format);
  vsnprintf(text, sizeof text, format, values);
  va_end(values);
  cJSON_AddItemToArray(problems, cJSON_CreateString(text));
}

static void add_signal(cJSON *output, const cJSON *signal) {
  cJSON *list = cJSON_AddArrayToObject(output, "signal");
  const cJSON *group;
  cJSON_ArrayForEach(group, cJSON_GetObjectItemCaseSensitive(signal, "groups")) {
    cJSON *json = cJSON_CreateObject();
    mcp_add_text(json, "channels", mcp_string_of(group, "names"), MCP_TITLE_CHARACTERS);
    if (mcp_true_of(group, "checked")) {
      cJSON_AddNumberToObject(json, "strength", mcp_number_of(group, "strength"));
      cJSON_AddNumberToObject(json, "errors_last_hour", mcp_number_of(group, "errors"));
      cJSON_AddBoolToObject(json, "weak", mcp_true_of(group, "weak"));
    }
    else cJSON_AddFalseToObject(json, "checked");
    cJSON_AddItemToArray(list, json);
  }
}

static void add_settings(cJSON *output, const cJSON *settings) {
  const struct mcp_tool *tool = mcp_tool_named("change_settings");
  cJSON *json = cJSON_AddObjectToObject(output, "settings");
  const char *name;
  for (int i = 0; (name = mcp_tool_field(tool, i)); i++) {
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(settings, name);
    if (value) cJSON_AddItemToObject(json, name, cJSON_Duplicate(value, 1));
  }
}

static int includes(const struct mcp_call *call, const char *part) {
  return names_text(cJSON_GetObjectItemCaseSensitive(call->input, "include"), part);
}

static int remove_reminder(struct mcp_call *call, const cJSON *event, int listed) {
  if (!listed) return 0;
  char path[64];
  struct api_answer answer = {0, NULL};
  snprintf(path, sizeof path, "/reminders/%.0f", mcp_number_of(event, "id"));
  const int status = mcp_try_box(call, "DELETE", path, NULL, MCP_BOX_SECONDS, &answer);
  const int refused = status == 200 || status == 404 ? 0 : mcp_refuse_answer(call, &answer);
  api_answer_free(&answer);
  return refused;
}

static int add_reminder(struct mcp_call *call, const cJSON *event, int listed) {
  if (listed) {
    cJSON_AddTrueToObject(call->output, "already_set");
    return 0;
  }
  if (mcp_number_of(event, "start") <= (double)call->now) {
    return mcp_refuse(call, "already_started");
  }
  int status = 0;
  const char *problem = "";
  cJSON *reminder = control_api_reminder_for_event((uint32_t)mcp_number_of(event, "id"), &status,
    &problem);
  if (!reminder) {
    return mcp_refuse(call, status == 409 ? "already_started" : status == 404 ? "programme_moved"
      : "recorder_silent");
  }
  struct api_answer answer = {0, NULL};
  status = mcp_try_box(call, "POST", "/reminders", reminder, MCP_BOX_SECONDS, &answer);
  const int full = status == 409 && mcp_contains(mcp_string_of(answer.json, "error"), "full");
  const int refused = status == 200 ? 0 : full ? mcp_refuse(call, "reminders_full")
    : mcp_refuse_answer(call, &answer);
  api_answer_free(&answer);
  return refused;
}

static int has_reminder(const cJSON *reminders, double event_id) {
  const cJSON *reminder;
  cJSON_ArrayForEach(reminder, reminders) {
    if (mcp_number_of(reminder, "event_id") == event_id) return 1;
  }
  return 0;
}

static int change_favourites(struct mcp_call *call, const cJSON *channels, const cJSON *streams) {
  struct api_answer now = {0, NULL};
  struct api_answer changed = {0, NULL};
  cJSON *add = picked_uuids(call, "add", channels, streams);
  cJSON *remove = add ? picked_uuids(call, "remove", channels, streams) : NULL;
  int refused = !remove ||
    mcp_ask_box(call, "GET", "/favourites", NULL, MCP_BOX_SECONDS, &now);
  cJSON *merged = refused ? NULL : merged_favourites(call,
    cJSON_GetObjectItemCaseSensitive(now.json, "channels"), add, remove);
  if (!refused && cJSON_GetArraySize(merged) > FAVOURITE_LIMIT) {
    refused = mcp_refuse_with(call, "favourites_full", "The list can have 200 favourites.");
    cJSON_Delete(merged);
  }
  if (!refused && mcp_key_refused(call)) {
    refused = 1;
    cJSON_Delete(merged);
  }
  if (!refused) {
    cJSON *body = cJSON_CreateObject();
    cJSON_AddItemToObject(body, "channels", merged);
    refused = mcp_ask_box(call, "PUT", "/favourites", body, MCP_BOX_SECONDS, &changed);
  }
  if (!refused) {
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(changed.json, "channels");
    const struct mcp_page page = {"favourites", cJSON_GetArraySize(list), FAVOURITE_LIMIT,
      MCP_PAGE_BYTES, favourite_row, list};
    mcp_add_whole(call, &page, "total");
  }
  cJSON_Delete(add);
  cJSON_Delete(remove);
  api_answer_free(&now);
  api_answer_free(&changed);
  return refused;
}

static cJSON *picked_uuids(struct mcp_call *call, const char *field, const cJSON *channels,
  const cJSON *streams) {
  cJSON *uuids = cJSON_CreateArray();
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(call->input, field)) {
    const char *wanted = item->valuestring;
    const int own_stream = !strncmp(wanted, STREAM_ID_PREFIX, strlen(STREAM_ID_PREFIX));
    const cJSON *channel = NULL;
    const int refused = !own_stream ? mcp_find_channel(call, channels, wanted, &channel)
      : stream_with(streams, wanted) ? 0 : mcp_refuse(call, "no_stream");
    if (refused) {
      cJSON_Delete(uuids);
      return NULL;
    }
    const char *uuid = own_stream ? wanted : mcp_string_of(channel, "uuid");
    if (!names_text(uuids, uuid)) cJSON_AddItemToArray(uuids, cJSON_CreateString(uuid));
  }
  return uuids;
}

static cJSON *merged_favourites(struct mcp_call *call, const cJSON *now, const cJSON *add,
  const cJSON *remove) {
  const int placed = mcp_has(call, "position");
  cJSON *merged = cJSON_CreateArray();
  const cJSON *item;
  cJSON_ArrayForEach(item, now) {
    const char *uuid = mcp_string_of(item, "uuid");
    if (names_text(remove, uuid) || (placed && names_text(add, uuid))) continue;
    cJSON_AddItemToArray(merged, cJSON_CreateString(uuid));
  }
  int place = placed ? mcp_whole(call, "position", 1) - 1 : cJSON_GetArraySize(merged);
  cJSON_ArrayForEach(item, add) {
    if (names_text(merged, item->valuestring)) continue;
    cJSON *uuid = cJSON_CreateString(item->valuestring);
    if (place >= cJSON_GetArraySize(merged)) cJSON_AddItemToArray(merged, uuid);
    else cJSON_InsertItemInArray(merged, place, uuid);
    place++;
  }
  return merged;
}

static int names_text(const cJSON *list, const char *text) {
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, text)) return 1;
  }
  return 0;
}

static cJSON *favourite_row(const void *context, int index) {
  return mcp_channel_choice(cJSON_GetArrayItem(context, index));
}

static int stream_known(struct mcp_call *call, const cJSON *streams, const char *address) {
  const cJSON *list = cJSON_GetObjectItemCaseSensitive(streams, "streams");
  const double limit = mcp_number_of(streams, "limit");
  const cJSON *stream;
  cJSON_ArrayForEach(stream, list) {
    if (strcmp(mcp_string_of(stream, "address"), address)) continue;
    return mcp_refuse(call, "already_added");
  }
  return limit > 0 && cJSON_GetArraySize(list) >= limit ? mcp_refuse(call, "streams_full") : 0;
}

static int stream_refused(struct mcp_call *call, const cJSON *check) {
  const char *refusal = mcp_string_of(check, "refusal");
  const char *codec = mcp_string_of(check, "codec");
  if (mcp_true_of(check, "plays")) return 0;
  const int wrong_kind = codec[0] || !strcmp(refusal, "unreadable") ||
    !strcmp(refusal, "nothing_to_play");
  return mcp_refuse_with(call, wrong_kind ? "cannot_play" : refusal, mcp_string_of(check, "reason"));
}

static const cJSON *stream_with(const cJSON *streams, const char *id) {
  const cJSON *stream;
  cJSON_ArrayForEach(stream, cJSON_GetObjectItemCaseSensitive(streams, "streams")) {
    if (!strcmp(mcp_string_of(stream, "id"), id)) return stream;
  }
  return NULL;
}

#include <stdio.h>
#include <string.h>
#include "box_control.h"
#include "cjson/cJSON.h"

static int whole_number(const cJSON *item, int *out);
static int copy_text(const cJSON *item, char *out, size_t size);
static int read_watch_channel(const cJSON *channel, struct watch_request *out);
static int read_tv_wanted(const cJSON *body, int *tv_wanted);
static int read_favourite_pick(const cJSON *item, struct favourite_pick *out);
static int repeated_pick(const struct favourite_pick *picks, int count,
  const struct favourite_pick *pick);
static char *printed(cJSON *json);

enum box_control_answer box_control_restart(const struct restart_facts *facts) {
  if (facts->recordings_now) return BOX_CONTROL_RECORDING;
  if (facts->scanning) return BOX_CONTROL_SCANNING;
  if (facts->recording_due) return BOX_CONTROL_RECORDING_SOON;
  return BOX_CONTROL_OK;
}

const char *box_control_restart_refusal(enum box_control_answer answer) {
  if (answer == BOX_CONTROL_RECORDING) return "MightyBox can't restart during a recording";
  if (answer == BOX_CONTROL_SCANNING) return "MightyBox can't restart during a channel scan";
  if (answer == BOX_CONTROL_RECORDING_SOON) {
    return "MightyBox can't restart just before a recording";
  }
  return NULL;
}

int box_control_read_sleep(const char *body, int *minutes) {
  cJSON *json = body ? cJSON_Parse(body) : NULL;
  int wanted = 0;
  const int read = whole_number(cJSON_GetObjectItem(json, "minutes"), &wanted);
  cJSON_Delete(json);
  const int on_step = wanted % UI_SLEEP_STEP_MINUTES == 0;
  if (!read || !on_step || wanted <= 0 || wanted > UI_SLEEP_LONGEST_MINUTES) return 1;
  *minutes = wanted;
  return 0;
}

char *box_control_sleep_json(const struct sleep_state *state) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddNumberToObject(json, "minutes", state->minutes);
  cJSON_AddNumberToObject(json, "minutes_left", state->minutes_left);
  return printed(json);
}

int box_control_read_reminder(const char *body, struct ui_reminder *out) {
  memset(out, 0, sizeof *out);
  cJSON *json = body ? cJSON_Parse(body) : NULL;
  const cJSON *start = cJSON_GetObjectItem(json, "start");
  const cJSON *stop = cJSON_GetObjectItem(json, "stop");
  const cJSON *event_id = cJSON_GetObjectItem(json, "event_id");
  int channel_number = 0;
  const int read = cJSON_IsNumber(start) && cJSON_IsNumber(stop) && cJSON_IsNumber(event_id) &&
    whole_number(cJSON_GetObjectItem(json, "channel_number"), &channel_number) &&
    copy_text(cJSON_GetObjectItem(json, "title"), out->title, sizeof out->title) &&
    copy_text(cJSON_GetObjectItem(json, "channel"), out->channel, sizeof out->channel) &&
    copy_text(cJSON_GetObjectItem(json, "channel_uuid"), out->channel_uuid,
      sizeof out->channel_uuid);
  if (read) {
    out->start = (int64_t)start->valuedouble;
    out->stop = (int64_t)stop->valuedouble;
    out->event_id = (uint32_t)event_id->valuedouble;
    out->channel_number = channel_number;
  }
  cJSON_Delete(json);
  return !read || !out->title[0] || out->start <= 0 || out->stop <= out->start;
}

char *box_control_reminders_json(const struct ui_reminder *list, int count) {
  cJSON *json = cJSON_CreateObject();
  cJSON *reminders = cJSON_AddArrayToObject(json, "reminders");
  for (int i = 0; i < count; i++) {
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "event_id", list[i].event_id);
    cJSON_AddNumberToObject(item, "start", (double)list[i].start);
    cJSON_AddNumberToObject(item, "stop", (double)list[i].stop);
    cJSON_AddNumberToObject(item, "channel_number", list[i].channel_number);
    cJSON_AddStringToObject(item, "channel_uuid", list[i].channel_uuid);
    cJSON_AddStringToObject(item, "channel", list[i].channel);
    cJSON_AddStringToObject(item, "title", list[i].title);
    cJSON_AddItemToArray(reminders, item);
  }
  return printed(json);
}

int box_control_read_favourites(const char *body, struct favourite_pick *picks, int limit) {
  cJSON *json = body ? cJSON_Parse(body) : NULL;
  const cJSON *channels = cJSON_GetObjectItem(json, "channels");
  int count = cJSON_IsArray(channels) ? 0 : -1;
  const cJSON *item;
  cJSON_ArrayForEach(item, channels) {
    struct favourite_pick pick;
    const int usable = count >= 0 && count < limit && read_favourite_pick(item, &pick) &&
      !repeated_pick(picks, count, &pick);
    count = usable ? count : -1;
    if (usable) picks[count++] = pick;
  }
  cJSON_Delete(json);
  return count;
}

char *box_control_favourites_json(const struct favourite_channel *list, int count) {
  cJSON *json = cJSON_CreateObject();
  cJSON *channels = cJSON_AddArrayToObject(json, "channels");
  for (int i = 0; i < count; i++) {
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "number", list[i].number);
    cJSON_AddStringToObject(item, "name", list[i].name);
    cJSON_AddStringToObject(item, "uuid", list[i].uuid);
    cJSON_AddBoolToObject(item, "radio", list[i].radio);
    cJSON_AddItemToArray(channels, item);
  }
  return printed(json);
}

int box_control_read_watch(const char *body, struct watch_request *out) {
  memset(out, 0, sizeof *out);
  cJSON *json = body ? cJSON_Parse(body) : NULL;
  const cJSON *channel = cJSON_GetObjectItem(json, "channel");
  const cJSON *recording = cJSON_GetObjectItem(json, "recording");
  int read = read_tv_wanted(json, &out->tv_wanted) && (!channel != !recording);
  if (read && channel) read = read_watch_channel(channel, out);
  if (read && recording) {
    out->kind = WATCH_RECORDING;
    read = copy_text(recording, out->uuid, sizeof out->uuid) && out->uuid[0];
  }
  cJSON_Delete(json);
  return !read;
}

static int read_watch_channel(const cJSON *channel, struct watch_request *out) {
  out->kind = WATCH_CHANNEL;
  out->number = -1;
  if (cJSON_IsString(channel)) {
    return copy_text(channel, out->uuid, sizeof out->uuid) && out->uuid[0];
  }
  return whole_number(channel, &out->number) && out->number >= 0;
}

static int read_tv_wanted(const cJSON *body, int *tv_wanted) {
  const cJSON *tv = cJSON_GetObjectItem(body, "tv");
  *tv_wanted = !tv || cJSON_IsTrue(tv);
  return cJSON_IsObject(body) && (!tv || cJSON_IsBool(tv));
}

static int whole_number(const cJSON *item, int *out) {
  if (!cJSON_IsNumber(item) || item->valuedouble != (double)item->valueint) return 0;
  *out = item->valueint;
  return 1;
}

static int copy_text(const cJSON *item, char *out, size_t size) {
  if (!cJSON_IsString(item)) return 0;
  snprintf(out, size, "%s", item->valuestring);
  return 1;
}

static int read_favourite_pick(const cJSON *item, struct favourite_pick *out) {
  memset(out, 0, sizeof *out);
  out->number = -1;
  if (!cJSON_IsString(item)) return whole_number(item, &out->number) && out->number >= 0;
  const size_t length = strlen(item->valuestring);
  return length && length < sizeof out->uuid && copy_text(item, out->uuid, sizeof out->uuid);
}

static int repeated_pick(const struct favourite_pick *picks, int count,
  const struct favourite_pick *pick) {
  for (int i = 0; i < count; i++) {
    if (picks[i].number == pick->number && !strcmp(picks[i].uuid, pick->uuid)) return 1;
  }
  return 0;
}

static char *printed(cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

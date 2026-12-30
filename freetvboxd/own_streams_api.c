#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "own_stream_check.h"
#include "own_stream_reasons.h"
#include "own_streams_api.h"

#define STATUS_OK 200

struct route {
  const char *path;
  int (*run)(const cJSON *asked, const struct own_streams_hooks *hooks, cJSON **answer);
};

static int check_address(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer);
static int add_streams(const cJSON *asked, const struct own_streams_hooks *hooks, cJSON **answer);
static int try_stream(const cJSON *asked, const struct own_streams_hooks *hooks, cJSON **answer);
static int change_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer);
static int delete_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer);
static int order_streams(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer);
static int recheck_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer);
static int change_logo(const cJSON *asked, const struct own_streams_hooks *hooks, cJSON **answer);
static cJSON *list_json(void);
static cJSON *stream_json(const struct own_stream *stream);
static cJSON *facts_json(const struct own_stream_facts *facts);
static void add_reason(cJSON *json, const char *refusal, const char *codec);
static int refused(char *refusal, cJSON **answer);
static void wipe_pin(const cJSON *asked);
static int read_wish(const cJSON *item, struct own_stream_wish *wish);
static int read_ids(const cJSON *list, char (*ids)[UI_CHANNEL_UUID_SIZE]);
static int answer_of(enum own_streams_answer outcome, cJSON **answer);
static int refuse(int status, const char *problem, cJSON **answer);
static const char *text_in(const cJSON *object, const char *name);

static const struct route routes[] = {
  {"/check ", check_address}, {"/add ", add_streams}, {"/try ", try_stream},
  {"/change ", change_stream}, {"/delete ", delete_stream}, {"/order ", order_streams},
  {"/recheck ", recheck_stream}, {"/logo ", change_logo},
};

int own_streams_api_run(const char *method, const char *path, const char *body,
  const struct own_streams_hooks *hooks, char **json) {
  cJSON *answer = NULL;
  int status = 404;
  if (!strcmp(method, "GET") && path[0] == ' ') {
    status = STATUS_OK;
    answer = list_json();
  }
  cJSON *asked = !strcmp(method, "POST") && body ? cJSON_Parse(body) : NULL;
  for (size_t i = 0; !answer && i < sizeof routes / sizeof routes[0]; i++) {
    if (strncmp(path, routes[i].path, strlen(routes[i].path))) continue;
    if (strcmp(method, "POST")) status = refuse(405, "Use POST", &answer);
    else if (!cJSON_IsObject(asked)) status = refuse(400, "Send a JSON object", &answer);
    else status = routes[i].run(asked, hooks, &answer);
  }
  wipe_pin(asked);
  cJSON_Delete(asked);
  if (!answer) refuse(404, "Use GET /streams, or POST /streams/check, add, try, change, delete, "
    "order, recheck or logo", &answer);
  *json = answer ? cJSON_PrintUnformatted(answer) : NULL;
  cJSON_Delete(answer);
  return status;
}

static int check_address(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  (void)hooks;
  const char *address = text_in(asked, "address");
  struct own_stream_facts facts = {.kind = OWN_STREAM_KIND_UNKNOWN, .refusal = "address_too_long"};
  if (own_stream_address_long(address)) {
    *answer = facts_json(&facts);
    return STATUS_OK;
  }
  if (!own_stream_address_good(address)) {
    const int status = answer_of(OWN_STREAMS_BAD_ADDRESS, answer);
    add_reason(*answer, "address_refused", "");
    return status;
  }
  char *playlist = NULL;
  const enum own_stream_check_answer outcome = own_stream_check(address, &facts, &playlist);
  if (outcome == OWN_STREAM_CHECK_BUSY) {
    return refuse(429, "Two checks are already running", answer);
  }
  if (outcome == OWN_STREAM_CHECK_FAILED) {
    return refuse(503, "The media program is not on the box yet", answer);
  }
  *answer = facts_json(&facts);
  if (playlist) cJSON_AddStringToObject(*answer, "playlist", playlist);
  free(playlist);
  return STATUS_OK;
}

static int add_streams(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  const cJSON *list = cJSON_GetObjectItemCaseSensitive(asked, "streams");
  const int count = cJSON_GetArraySize(list);
  if (!cJSON_IsArray(list) || !count || count > OWN_STREAMS_LIMIT) {
    return refuse(400, "Send a list of up to 100 streams", answer);
  }
  struct own_stream_wish wish;
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    if (read_wish(item, &wish)) {
      return refuse(400, "Send a name, an address and radio for each stream", answer);
    }
  }
  enum own_streams_answer outcome = OWN_STREAMS_OK;
  int added = 0;
  cJSON *ids = cJSON_CreateArray();
  cJSON_ArrayForEach(item, list) {
    char id[UI_CHANNEL_UUID_SIZE] = "";
    read_wish(item, &wish);
    outcome = own_streams_add(&wish, id, sizeof id);
    if (outcome == OWN_STREAMS_OK) {
      added++;
      if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item, "plays"))) {
        own_streams_note_plays(id, OWN_STREAM_KIND_UNKNOWN, hooks->now());
      }
      cJSON_AddItemToArray(ids, cJSON_CreateString(id));
    }
    const int stops = outcome == OWN_STREAMS_FULL || outcome == OWN_STREAMS_NOT_SAVED;
    if (stops) break;
  }
  hooks->changed();
  if (!added) {
    cJSON_Delete(ids);
    return answer_of(outcome, answer);
  }
  *answer = list_json();
  cJSON_AddItemToObject(*answer, "added", ids);
  return STATUS_OK;
}

static int try_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  struct own_stream_wish wish;
  if (read_wish(asked, &wish)) return refuse(400, "Send a name, an address and radio", answer);
  int status = STATUS_OK;
  if (refused(hooks->refuse_play(&status), answer)) return status;
  char id[UI_CHANNEL_UUID_SIZE] = "";
  const enum own_streams_answer outcome = own_streams_try(&wish, id, sizeof id);
  if (outcome != OWN_STREAMS_OK) return answer_of(outcome, answer);
  hooks->changed();
  status = hooks->play(id);
  if (status != STATUS_OK) {
    if (own_streams_end_trial("")) hooks->changed();
    return refuse(status, "The TV could not start this stream", answer);
  }
  *answer = cJSON_CreateObject();
  cJSON_AddStringToObject(*answer, "id", id);
  return STATUS_OK;
}

static int change_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  const cJSON *name = cJSON_GetObjectItemCaseSensitive(asked, "name");
  const cJSON *address = cJSON_GetObjectItemCaseSensitive(asked, "address");
  const int good = (name || address) && (!name || cJSON_IsString(name)) &&
    (!address || cJSON_IsString(address));
  if (!good) return refuse(400, "Send an id with a name or an address", answer);
  const char *id = text_in(asked, "id");
  struct own_stream before;
  const int moves = address && own_streams_find(id, &before) &&
    strcmp(before.address, address->valuestring);
  int status = STATUS_OK;
  if (moves && refused(hooks->refuse_change(id, text_in(asked, "pin"), &status), answer)) {
    return status;
  }
  const enum own_streams_answer outcome = own_streams_change(id, name ? name->valuestring : NULL,
    address ? address->valuestring : NULL);
  if (outcome == OWN_STREAMS_OK && moves && own_stream_check_saw_video(address->valuestring)) {
    own_streams_note_plays(id, OWN_STREAM_TV, hooks->now());
  }
  if (outcome == OWN_STREAMS_OK) hooks->changed();
  return answer_of(outcome, answer);
}

static int delete_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  int status = STATUS_OK;
  const char *id = text_in(asked, "id");
  if (refused(hooks->refuse_change(id, text_in(asked, "pin"), &status), answer)) return status;
  const enum own_streams_answer outcome = own_streams_remove(id);
  if (outcome == OWN_STREAMS_OK) {
    hooks->remove_logo(id);
    hooks->changed();
  }
  return answer_of(outcome, answer);
}

static int order_streams(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  const cJSON *radio = cJSON_GetObjectItemCaseSensitive(asked, "radio");
  char (*ids)[UI_CHANNEL_UUID_SIZE] = calloc(OWN_STREAMS_LIMIT, sizeof *ids);
  if (!ids) return refuse(503, "Out of memory", answer);
  const int count = read_ids(cJSON_GetObjectItemCaseSensitive(asked, "ids"), ids);
  const enum own_streams_answer outcome = count < 0 || !cJSON_IsBool(radio)
    ? OWN_STREAMS_BAD_ORDER
    : own_streams_order(cJSON_IsTrue(radio), (const char (*)[UI_CHANNEL_UUID_SIZE])ids, count);
  free(ids);
  if (outcome == OWN_STREAMS_OK) hooks->changed();
  return answer_of(outcome, answer);
}

static int recheck_stream(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  struct own_stream stream;
  if (!own_streams_find(text_in(asked, "id"), &stream)) {
    return answer_of(OWN_STREAMS_NOT_FOUND, answer);
  }
  struct own_stream_facts facts;
  char *playlist = NULL;
  const enum own_stream_check_answer outcome = own_stream_check(stream.address, &facts, &playlist);
  free(playlist);
  if (outcome == OWN_STREAM_CHECK_BUSY) {
    return refuse(429, "Two checks are already running", answer);
  }
  if (outcome == OWN_STREAM_CHECK_FAILED) {
    return refuse(503, "The media program is not on the box yet", answer);
  }
  if (facts.plays) own_streams_note_plays(stream.id, facts.kind, hooks->now());
  else own_streams_note_silent(stream.id, facts.refusal, facts.codec, hooks->now());
  hooks->changed();
  return answer_of(OWN_STREAMS_OK, answer);
}

static int change_logo(const cJSON *asked, const struct own_streams_hooks *hooks,
  cJSON **answer) {
  const char *id = text_in(asked, "id");
  const cJSON *picture = cJSON_GetObjectItemCaseSensitive(asked, "picture");
  struct own_stream stream;
  if (!cJSON_IsString(picture)) {
    return refuse(400, "Send an id and a picture as base64 text", answer);
  }
  if (!own_streams_find(id, &stream) || stream.trial) {
    return answer_of(OWN_STREAMS_NOT_FOUND, answer);
  }
  const int removing = !picture->valuestring[0];
  if (!removing && hooks->save_logo(id, picture->valuestring)) {
    return refuse(400, "This picture can't be used. Choose a PNG or JPEG file", answer);
  }
  const int64_t now = hooks->now();
  const int64_t version = removing ? 0 : now > stream.logo ? now : stream.logo + 1;
  const enum own_streams_answer outcome = own_streams_note_logo(id, version);
  if (outcome == OWN_STREAMS_OK) {
    if (removing) hooks->remove_logo(id);
    hooks->changed();
  }
  return answer_of(outcome, answer);
}

static cJSON *list_json(void) {
  struct own_stream *list = calloc(OWN_STREAMS_LIMIT, sizeof *list);
  cJSON *json = cJSON_CreateObject();
  cJSON *streams = cJSON_AddArrayToObject(json, "streams");
  const int count = list ? own_streams_copy(list, OWN_STREAMS_LIMIT) : 0;
  for (int i = 0; i < count; i++) {
    if (!list[i].trial) cJSON_AddItemToArray(streams, stream_json(&list[i]));
  }
  free(list);
  cJSON_AddNumberToObject(json, "limit", OWN_STREAMS_LIMIT);
  return json;
}

static cJSON *stream_json(const struct own_stream *stream) {
  static const char *const states[] = {"unchecked", "plays", "silent"};
  cJSON *item = cJSON_CreateObject();
  cJSON_AddStringToObject(item, "id", stream->id);
  cJSON_AddStringToObject(item, "name", stream->name);
  cJSON_AddStringToObject(item, "address", stream->address);
  cJSON_AddBoolToObject(item, "radio", stream->radio);
  cJSON_AddNumberToObject(item, "number", stream->number);
  cJSON_AddStringToObject(item, "state", states[stream->health]);
  cJSON_AddNumberToObject(item, "logo", (double)stream->logo);
  cJSON_AddNumberToObject(item, "checked_at", (double)stream->checked_at);
  cJSON_AddNumberToObject(item, "silent_since", (double)stream->silent_since);
  add_reason(item, stream->refusal, stream->codec);
  cJSON_AddStringToObject(item, "codec", stream->codec);
  return item;
}

static cJSON *facts_json(const struct own_stream_facts *facts) {
  static const char *const kinds[] = {"tv", "radio", ""};
  cJSON *json = cJSON_CreateObject();
  cJSON_AddBoolToObject(json, "plays", facts->plays);
  cJSON_AddStringToObject(json, "kind", kinds[facts->kind]);
  add_reason(json, facts->refusal, facts->codec);
  cJSON_AddStringToObject(json, "codec", facts->codec);
  cJSON_AddStringToObject(json, "station", facts->station);
  return json;
}

static void add_reason(cJSON *json, const char *refusal, const char *codec) {
  char reason[OWN_STREAM_REASON_SIZE] = "";
  if (refusal[0]) own_stream_reason_write(refusal, codec, reason, sizeof reason);
  cJSON_AddStringToObject(json, "refusal", refusal);
  cJSON_AddStringToObject(json, "reason", reason);
  cJSON_AddStringToObject(json, "reason_short",
    refusal[0] ? own_stream_reason_of(refusal)->brief : "");
}

static int refused(char *refusal, cJSON **answer) {
  if (!refusal) return 0;
  *answer = cJSON_Parse(refusal);
  free(refusal);
  return 1;
}

static void wipe_pin(const cJSON *asked) {
  const cJSON *pin = cJSON_GetObjectItemCaseSensitive(asked, "pin");
  if (cJSON_IsString(pin)) memset(pin->valuestring, 0, strlen(pin->valuestring));
}

static int read_wish(const cJSON *item, struct own_stream_wish *wish) {
  const cJSON *radio = cJSON_GetObjectItemCaseSensitive(item, "radio");
  const char *address = text_in(item, "address");
  *wish = (struct own_stream_wish){text_in(item, "name"), address,
    cJSON_IsTrue(radio) && !own_stream_check_saw_video(address)};
  return !cJSON_IsObject(item) || !cJSON_IsBool(radio) || !wish->name[0] || !wish->address[0];
}

static int read_ids(const cJSON *list, char (*ids)[UI_CHANNEL_UUID_SIZE]) {
  int count = cJSON_IsArray(list) ? 0 : -1;
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    if (count == OWN_STREAMS_LIMIT || !cJSON_IsString(item) ||
      !own_stream_id_good(item->valuestring)) return -1;
    snprintf(ids[count++], UI_CHANNEL_UUID_SIZE, "%s", item->valuestring);
  }
  return count;
}

static int answer_of(enum own_streams_answer outcome, cJSON **answer) {
  switch (outcome) {
    case OWN_STREAMS_OK:
      *answer = list_json();
      return STATUS_OK;
    case OWN_STREAMS_FULL: return refuse(409, "The list is full. Delete a stream first", answer);
    case OWN_STREAMS_BAD_ADDRESS:
      return refuse(400, "Use an address on the internet that starts with http:// or https://",
        answer);
    case OWN_STREAMS_LONG_ADDRESS: return refuse(400, "This address is too long", answer);
    case OWN_STREAMS_BAD_NAME: return refuse(400, "Type a name", answer);
    case OWN_STREAMS_KNOWN: return refuse(409, "This stream is already in the list", answer);
    case OWN_STREAMS_NOT_FOUND: return refuse(404, "This stream is no longer in the list", answer);
    case OWN_STREAMS_BAD_ORDER: return refuse(409, "The list changed. Try again", answer);
    default: return refuse(503, "The list could not be saved", answer);
  }
}

static int refuse(int status, const char *problem, cJSON **answer) {
  *answer = cJSON_CreateObject();
  cJSON_AddStringToObject(*answer, "error", problem);
  return status;
}

static const char *text_in(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

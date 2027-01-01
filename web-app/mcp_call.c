#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../freetvboxd/pin_gate.h"
#include "guide_api.h"
#include "http.h"
#include "mcp_call.h"
#include "mcp_text.h"
#include "mcp_time.h"

#define UUID_HEX 32
#define LARGEST_NUMBER 1e15
#define KEY_START "ftb_agent_"
#define KEY_SIZE 80
#define KEY_LETTERS "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-"
#define AGENT_ROUTES "/agent/"
#define CLEAN_BYTES (MCP_DESCRIPTION_CHARACTERS * 4 + 16)
#define MESSAGE_SIZE 512
#define CURSOR_SIZE 32
#define CURSOR_HASH_START 2166136261u
#define CURSOR_HASH_STEP 16777619u

struct refusal {
  const char *code;
  const char *message;
};

static const struct refusal refusals[] = {
  {"kids_menu_open", "The kids menu is open on the TV, so this TV action is refused. Do not try "
    "another action to get round it. Someone at the TV can leave the kids menu with the PIN."},
  {"kids_menu_showing", "The kids menu is open on the TV. Back on the remote leaves it. Play works, "
    "and closes the kids menu. Keys, messages and pictures of the TV do not work until then."},
  {"blocked", "Parental controls block this. Do not look for another way to play it. Someone can "
    "choose it with the remote and type the PIN."},
  {"box_in_standby", "The box is in standby. Ask the person first, then call set_power with state "
    "\"on\"."},
  {"recorder_silent", "The recorder did not answer. Wait 10 seconds and try once more. Then call "
    "box_status."},
  {"box_busy", "The box is busy. Wait 5 seconds and try once more."},
  {"updating", "An update is installing. Try again in 5 minutes."},
  {"clock_not_set", "The box does not have the time yet. Try again in 1 minute."},
  {"channel_unclear", "It is not sure which channel this means. Ask the person, then call again "
    "with the uuid of one of the choices. With more_choices the list is not complete."},
  {"no_channel", "No channel has that name or number. Call whats_on with no channel to list them."},
  {"outside_guide", "The guide covers 24 hours back and up to 9 days ahead."},
  {"programme_moved", "That programme is no longer in the guide at that time. Search for its title "
    "again."},
  {"place_gone", "That USB stick or server is not connected. Call list_own_media with no place."},
  {"private_screen", "The TV shows a page with a PIN, a code, a password or a question, so this is "
    "refused. Tell the person."},
  {"title_unclear", "Nothing is booked, because it is not sure which programme this title means. "
    "Ask the person which of the choices is right, then call again with its programme_id. With "
    "more_choices the list is not complete, so send a longer title or call search_guide. To wait "
    "for exactly this title, use scope \"when_shown\"."},
  {"not_in_guide", "No showing in the guide. Call again with scope \"when_shown\" to record it "
    "when it appears."},
  {"already_aired", "That showing has ended. Call again with the title to book the next one."},
  {"already_started", "That programme has started, so a reminder is too late."},
  {"too_long", "A recording can be 12 hours at most."},
  {"time_passed", "This time has passed. Choose a later time."},
  {"no_such_time", "The clocks change at that time, so the time does not exist or comes twice. "
    "Choose another time."},
  {"clash", "This stops other recordings, listed in choices. Ask the person. Then call again with "
    "accept_skips set to these ids."},
  {"cannot_stop", "Stop it on the TV in Recordings › Scheduled."},
  {"no_booking", "That booking is gone. Call list_bookings."},
  {"not_for_this", "This change is for a series only."},
  {"no_recording", "That recording is gone. Call list_recordings."},
  {"delete_not_allowed", "The owner has not allowed deleting. They can allow it on the TV in "
    MCP_SETTING_PATH "."},
  {"delete_is_final", "Deleted recordings are not kept on this box, so agents cannot delete. The "
    "person can delete it on the TV or in the web app."},
  {"protected", "This recording is protected. The person can unprotect it."},
  {"reminders_full", "The reminder list is full. The person can cancel one on the TV."},
  {"address_refused", "Use an address on the internet that starts with http:// or https://. An "
    "address in the home network is refused."},
  {"no_stream", "That stream is gone. Ask the person for the address, then call add_stream."},
  {"already_added", "This stream is already in the list."},
  {"streams_full", "The list has 100 streams. The person can delete one in the web app."},
  {"game_open", "A game is open on the TV. Ask the person to close it."},
  {"nothing_plays", "Nothing plays on the TV."},
  {"cannot_skip", "Live TV can go back only as far as it is stored, and radio and streams cannot "
    "skip."},
  {"cannot_pause", "This cannot pause now. Radio, streams, and live TV before it is stored cannot "
    "pause."},
  {"no_volume", "The TV did not take the volume key. Some TVs refuse it, or their HDMI "
    "control is off. Ask the person to use the remote of the TV."},
  {"key_refused", "The remote key is refused on this screen. Use another action, or ask the person "
    "to use the remote."},
  {"wrong_key", "This key was removed. The person can make a new one in the web app."},
  {"agents_off", "The MCP server is off. The owner can turn it on on the TV in " MCP_SETTING_PATH
    "."},
};

static const struct api_config *settings;

static int send_to_box(const struct mcp_call *call, const char *method, const char *path,
  const char *body, int seconds, struct upstream_response *response);
static int refuse(struct mcp_call *call, const char *code, const char *message, cJSON *more);
static int add_rows(struct mcp_call *call, const struct mcp_page *page, int from, int limit);
static const char *message_for(const char *code);
static unsigned query_hash(const cJSON *input);
static void add_clean(cJSON *object, const char *name, const char *text, int characters,
  enum mcp_text_lines lines);

void mcp_call_configure(const struct api_config *config) {
  settings = config;
}

const char *mcp_text(const struct mcp_call *call, const char *name) {
  return mcp_string_of(call->input, name);
}

int mcp_whole(const struct mcp_call *call, const char *name, int fallback) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(call->input, name);
  return cJSON_IsNumber(item) ? item->valueint : fallback;
}

int mcp_switch(const struct mcp_call *call, const char *name, int fallback) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(call->input, name);
  return cJSON_IsBool(item) ? cJSON_IsTrue(item) : fallback;
}

int mcp_has(const struct mcp_call *call, const char *name) {
  return cJSON_GetObjectItemCaseSensitive(call->input, name) != NULL;
}

int mcp_refuse(struct mcp_call *call, const char *code) {
  return refuse(call, code, message_for(code), NULL);
}

int mcp_refuse_with(struct mcp_call *call, const char *code, const char *message) {
  return refuse(call, code, message, NULL);
}

int mcp_refuse_field(struct mcp_call *call, const char *field, const char *rule) {
  char message[MESSAGE_SIZE];
  snprintf(message, sizeof message, "%s %s", field, rule);
  return refuse(call, "bad_input", message, NULL);
}

int mcp_refuse_choices(struct mcp_call *call, const char *code, cJSON *choices, int more) {
  refuse(call, code, message_for(code), choices);
  mcp_add_true(call->output, "more_choices", more);
  return 1;
}

int mcp_check_agent(struct mcp_agent *agent) {
  const size_t length = strlen(agent->key);
  const int shaped = !strncmp(agent->key, KEY_START, strlen(KEY_START)) && length < KEY_SIZE &&
    strspn(agent->key, KEY_LETTERS) == length;
  if (!shaped) return 401;
  char body[KEY_SIZE + 16];
  snprintf(body, sizeof body, "{\"key\":\"%s\"}", agent->key);
  struct upstream_response response;
  const int failed = upstream_send(&settings->freetvboxd, "POST", "/agents/check",
    "application/json", body, &response);
  memset(body, 0, sizeof body);
  if (failed) return 503;
  const int status = response.status;
  cJSON *json = cJSON_Parse(response.body);
  upstream_response_free(&response);
  const char *id = mcp_string_of(json, "id");
  const int known = upstream_agent_id_fits(id);
  snprintf(agent->id, sizeof agent->id, "%s", known ? id : "");
  mcp_text_clean(mcp_string_of(json, "name"), 40, MCP_TEXT_ONE_LINE, agent->name,
    sizeof agent->name);
  agent->delete_allowed = mcp_true_of(json, "delete_allowed");
  agent->clock_set = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(json, "clock_set"));
  cJSON_Delete(json);
  return status == 200 && !known ? 503 : status;
}

int mcp_key_refused(struct mcp_call *call) {
  struct mcp_agent now = {.key = call->agent->key};
  const int status = mcp_check_agent(&now);
  if (status != 200) {
    return mcp_refuse(call, status == 401 ? "wrong_key" : status == 409 ? "agents_off"
      : "box_busy");
  }
  *call->agent = now;
  return 0;
}

int mcp_over_limit(struct mcp_call *call, enum mcp_limit limit) {
  const int wait = mcp_limits_take(call->agent->id, limit, pin_gate_now());
  if (!wait) return 0;
  char message[64];
  snprintf(message, sizeof message, "Too many calls. Wait %d seconds.", wait);
  refuse(call, "slow_down", message, NULL);
  cJSON_AddNumberToObject(call->output, "wait_seconds", wait);
  return 1;
}

int mcp_clock_missing(struct mcp_call *call) {
  return call->agent->clock_set ? 0 : mcp_refuse(call, "clock_not_set");
}

int mcp_ask_box(struct mcp_call *call, const char *method, const char *path, cJSON *body,
  int seconds, struct api_answer *answer) {
  if (mcp_try_box(call, method, path, body, seconds, answer) == 200) return 0;
  return mcp_refuse_answer(call, answer);
}

int mcp_try_box(const struct mcp_call *call, const char *method, const char *path, cJSON *body,
  int seconds, struct api_answer *answer) {
  char *text = body ? cJSON_PrintUnformatted(body) : NULL;
  const int unprinted = body && !text;
  cJSON_Delete(body);
  if (unprinted) return api_answer_fail(answer, 503, "Out of memory");
  struct upstream_response response;
  const int failed = send_to_box(call, method, path, text, seconds, &response);
  free(text);
  return api_answer_relay(answer, failed, &response);
}

cJSON *mcp_peek_box(const struct mcp_call *call, const char *path) {
  struct upstream_response response;
  if (send_to_box(call, "GET", path, NULL, MCP_BOX_SECONDS, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json;
}

int mcp_fetch_box(const struct mcp_call *call, const char *path, int seconds,
  struct upstream_response *response) {
  return send_to_box(call, "GET", path, NULL, seconds, response) ? 0 : response->status;
}

int mcp_recorder_answers(void) {
  struct upstream_response response;
  if (upstream_get(&settings->tvheadend, "/api/serverinfo", &response)) return 0;
  const int answers = response.status == 200;
  upstream_response_free(&response);
  return answers;
}

int mcp_ask_guide(struct mcp_call *call, const char *method, const char *path, const char *query,
  cJSON *body, struct api_answer *answer) {
  struct http_request *request = calloc(1, sizeof *request);
  char *text = body ? cJSON_PrintUnformatted(body) : NULL;
  if (request) {
    snprintf(request->method, sizeof request->method, "%s", method);
    snprintf(request->path, sizeof request->path, "%s", path);
    snprintf(request->query, sizeof request->query, "%s", query ? query : "");
    snprintf(request->body, sizeof request->body, "%s", text ? text : "");
    guide_api_answer(request, answer);
  }
  cJSON_Delete(body);
  free(text);
  free(request);
  return mcp_recorder_silent(call, answer);
}

int mcp_recorder_silent(struct mcp_call *call, const struct api_answer *answer) {
  if (answer->status && answer->status != 502 && answer->status != 503) return 0;
  return mcp_refuse(call, "recorder_silent");
}

int mcp_refuse_answer(struct mcp_call *call, const struct api_answer *answer) {
  const char *code = mcp_string_of(answer->json, "code");
  const char *known = message_for(code);
  if (known[0]) return mcp_refuse(call, code);
  if (mcp_true_of(answer->json, "kids_menu")) return mcp_refuse(call, "kids_menu_open");
  if (answer->status >= 500 || !answer->status) return mcp_refuse(call, "box_busy");
  char message[MESSAGE_SIZE];
  mcp_text_clean(mcp_string_of(answer->json, "error"), MCP_TITLE_CHARACTERS, MCP_TEXT_ONE_LINE,
    message, sizeof message);
  return mcp_refuse_with(call, code[0] ? code : "refused",
    message[0] ? message : "The box refused this.");
}

int mcp_add_page(struct mcp_call *call, const struct mcp_page *page) {
  int offset = 0;
  if (mcp_page_start(call, &offset)) return 1;
  const int limit = mcp_whole(call, "limit", page->usual);
  const int at = add_rows(call, page, offset, limit);
  cJSON_AddNumberToObject(call->output, "total", page->count);
  if (at >= page->count) return 0;
  char cursor[CURSOR_SIZE];
  snprintf(cursor, sizeof cursor, "%d-%08x", at, query_hash(call->input));
  cJSON_AddStringToObject(call->output, "next_cursor", cursor);
  return 0;
}

void mcp_add_whole(struct mcp_call *call, const struct mcp_page *page, const char *total) {
  if (add_rows(call, page, 0, page->count) < page->count) {
    cJSON_AddNumberToObject(call->output, total, page->count);
  }
}

void mcp_add_text(cJSON *object, const char *name, const char *text, int characters) {
  add_clean(object, name, text, characters, MCP_TEXT_ONE_LINE);
}

void mcp_add_lines(cJSON *object, const char *name, const char *text, int characters) {
  add_clean(object, name, text, characters, MCP_TEXT_LINES);
}

void mcp_add_time(cJSON *object, const char *name, double seconds) {
  if (seconds <= 0 || seconds > MCP_TIME_LATEST) return;
  cJSON_AddItemToObject(object, name, mcp_time_json((time_t)seconds));
}

void mcp_add_true(cJSON *object, const char *name, int value) {
  if (value) cJSON_AddTrueToObject(object, name);
}

const char *mcp_string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double mcp_number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsNumber(item) && fabs(item->valuedouble) <= LARGEST_NUMBER ? item->valuedouble : 0;
}

int mcp_whole_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsNumber(item) ? item->valueint : 0;
}

int mcp_minutes(double seconds) {
  return (int)(fmax(0, fmin(seconds, MCP_TIME_LATEST)) / 60);
}

time_t mcp_time_of(const cJSON *object, const char *name) {
  const double seconds = mcp_number_of(object, name);
  return seconds > 0 && seconds <= MCP_TIME_LATEST ? (time_t)seconds : 0;
}

int mcp_true_of(const cJSON *object, const char *name) {
  return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(object, name));
}

int mcp_is_uuid(const char *text) {
  return strlen(text) == UUID_HEX && strspn(text, "0123456789abcdef") == UUID_HEX;
}

int mcp_contains(const char *text, const char *wanted) {
  return !wanted[0] || strcasestr(text, wanted) != NULL;
}

double mcp_gigabytes(double bytes) {
  return round(bytes / 1e8) / 10;
}

static int add_rows(struct mcp_call *call, const struct mcp_page *page, int from, int limit) {
  cJSON *list = cJSON_AddArrayToObject(call->output, page->name);
  size_t used = 0;
  int at = from;
  for (; at < page->count && at - from < limit; at++) {
    cJSON *item = page->build(page->context, at);
    char *text = cJSON_PrintUnformatted(item);
    used += text ? strlen(text) + 1 : 0;
    free(text);
    if (used > page->bytes && at > from) {
      cJSON_Delete(item);
      break;
    }
    cJSON_AddItemToArray(list, item);
  }
  return at;
}

static int send_to_box(const struct mcp_call *call, const char *method, const char *path,
  const char *body, int seconds, struct upstream_response *response) {
  const struct upstream box = {settings->freetvboxd.port, seconds};
  const int names_agent = !strncmp(path, AGENT_ROUTES, strlen(AGENT_ROUTES));
  return upstream_send_as(&box, names_agent ? call->agent->id : NULL, method, path,
    body ? "application/json" : NULL, body, response);
}

static int refuse(struct mcp_call *call, const char *code, const char *message, cJSON *more) {
  cJSON_Delete(call->output);
  call->output = cJSON_CreateObject();
  snprintf(call->code, sizeof call->code, "%s", code);
  cJSON_AddStringToObject(call->output, "code", code);
  cJSON_AddStringToObject(call->output, "message", message);
  if (more) cJSON_AddItemToObject(call->output, "choices", more);
  return 1;
}

static const char *message_for(const char *code) {
  for (size_t i = 0; i < sizeof refusals / sizeof refusals[0]; i++) {
    if (!strcmp(refusals[i].code, code)) return refusals[i].message;
  }
  return "";
}

int mcp_page_start(struct mcp_call *call, int *offset) {
  const char *cursor = mcp_text(call, "cursor");
  if (!cursor[0]) return 0;
  const size_t digits = strspn(cursor, "0123456789");
  char wanted[CURSOR_SIZE];
  snprintf(wanted, sizeof wanted, "-%08x", query_hash(call->input));
  if (!digits || digits > 6 || strcmp(cursor + digits, wanted)) {
    return mcp_refuse_field(call, "cursor",
      "must be next_cursor of the last answer, sent with the same other fields.");
  }
  *offset = atoi(cursor);
  return 0;
}

static unsigned query_hash(const cJSON *input) {
  unsigned hash = CURSOR_HASH_START;
  const cJSON *item;
  cJSON_ArrayForEach(item, input) {
    if (!strcmp(item->string, "cursor") || !strcmp(item->string, "limit")) continue;
    char *value = cJSON_PrintUnformatted(item);
    unsigned field = CURSOR_HASH_START;
    for (const char *at = item->string; *at; at++) {
      field = (field ^ (unsigned char)*at) * CURSOR_HASH_STEP;
    }
    for (const char *at = value ? value : ""; *at; at++) {
      field = (field ^ (unsigned char)*at) * CURSOR_HASH_STEP;
    }
    free(value);
    hash += field;
  }
  return hash;
}

static void add_clean(cJSON *object, const char *name, const char *text, int characters,
  enum mcp_text_lines lines) {
  if (!text[0]) return;
  const size_t needed = strlen(text) * 3 + 16;
  const size_t size = needed < CLEAN_BYTES ? needed : CLEAN_BYTES;
  char *clean = malloc(size);
  if (!clean) return;
  mcp_text_clean(text, characters, lines, clean, size);
  if (clean[0]) cJSON_AddStringToObject(object, name, clean);
  free(clean);
}

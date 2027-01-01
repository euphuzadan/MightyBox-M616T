#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "agents_api.h"
#include "api.h"
#include "api_answer.h"
#include "backup_api.h"
#include "control_api.h"
#include "finished.h"
#include "games_api.h"
#include "guide_api.h"
#include "http.h"
#include "mcp.h"
#include "media.h"
#include "pairing.h"
#include "recordings_api.h"
#include "settings_lock_api.h"
#include "settings_unlocks.h"
#include "tuner_sharing.h"

#define API_PREFIX "/api/v1/"
#define UUID_HEX 32
#define DEVELOPER_ID_HEX 16
#define FREETVBOXD_DEVELOPER_KEYS "/developer/keys"
#define FREETVBOXD_UPDATE_CHECK "/update/check"
#define FREETVBOXD_UPDATE_REVERT "/update/revert"
#define FREETVBOXD_UPDATE_INSTALL "/update/install"
#define FREETVBOXD_TEXT "/text"
#define RESTORE_SUFFIX "/restore"
#define FREETVBOXD_RECORDINGS "/recordings/"
#define NEXT_AIRING_SUFFIX "/next-airing"
#define FREETVBOXD_APP_LOGIN "/tvheadend-login"
#define COOKIE_MAX_AGE_SECONDS 34560000
#define HOSTNAME_LIMIT 253
#define HOST_LABEL_LIMIT 63
#define IPV6_TEXT_LIMIT 39
#define PAGE_SECURITY_HEADERS \
  "Content-Security-Policy: default-src 'self'; img-src 'self' blob: data:; " \
  "style-src 'self'; script-src 'self'; font-src 'self'; connect-src 'self'; " \
  "base-uri 'none'; form-action 'self'; frame-ancestors 'none'\r\n" \
  "Cache-Control: no-cache\r\n"

#define KEY_NAME_BYTES 32
#define FONT_CACHE_HEADER "Cache-Control: max-age=31536000, immutable\r\n"

struct key_route {
  const char *name;
  const char *freetvboxd_path;
};

static const struct key_route key_routes[] = {
  {"up", "/key/0xc200"}, {"down", "/key/0xc400"}, {"left", "/key/0xc100"},
  {"right", "/key/0xc300"}, {"ok", "/key/0x1004"}, {"back", "/key/0xd500"},
  {"menu", "/key/0xd900"}, {"exit", "/key/0xcb00"}, {"guide", "/key/0xe0"},
  {"info", "/key/0xd1"}, {"chup", "/key/0xde00"}, {"chdown", "/key/0xdb00"},
  {"playpause", "/key/0xda00"}, {"stop", "/key/0xcd00"}, {"rewind", "/key/0xdd00"},
  {"fastforward", "/key/0xcc00"}, {"record", "/key/0xd2"}, {"red", "/key/0xce00"},
  {"green", "/key/0xc900"}, {"yellow", "/key/0xc700"}, {"blue", "/key/0xc800"},
  {"0", "/key/0x0b30"}, {"1", "/key/0x0231"}, {"2", "/key/0x0332"}, {"3", "/key/0x0433"},
  {"4", "/key/0x0534"}, {"5", "/key/0x0635"}, {"6", "/key/0x0736"}, {"7", "/key/0x0837"},
  {"8", "/key/0x0938"}, {"9", "/key/0x0a39"}, {"volup", "/key/volup"},
  {"voldown", "/key/voldown"}, {"mute", "/key/mute"}, {"power", "/key/0x5d"},
  {"text", "/key/0xe6"}, {"clear", "/key/0xcf00"}, {"forward", "/key/0xcc00"},
  {"mic", "/key/0xe900"}, {"netflix", "/key/0xa0"}, {"apps", "/key/0xe700"},
  {"numbers", "/key/0x1003"},
};
#define KEY_ROUTE_COUNT (sizeof key_routes / sizeof key_routes[0])

struct settings_route {
  const char *method;
  const char *path;
};

static const struct settings_route settings_routes[] = {
  {"PATCH", "settings"}, {"POST", "restart"}, {"POST", "update/install"},
  {"POST", "update/revert"}, {"POST", "pair/invite"}, {"POST", "tvheadend-login"},
  {"DELETE", "tvheadend-login"}, {"POST", "tvheadend-login/reset"}, {"POST", "developer/keys"},
  {"DELETE", "developer/keys/"}, {"POST", "agents"}, {"DELETE", "agents/"}, {"POST", "streams/"},
  {"PUT", "games/files/"}, {"DELETE", "games/files/"}, {"DELETE", "recordings/deleted/"},
};
#define SETTINGS_ROUTE_COUNT (sizeof settings_routes / sizeof settings_routes[0])

static struct api_config settings;

static int handle_asset(int client, const struct http_request *request);
static int etag_matches(const char *if_none_match, const char *etag);
static int handle_api(int client, const struct http_request *request);
static int handle_authorised(int client, const struct http_request *request, const char *token,
  int by_cookie);
static int route_control(int client, const struct http_request *request);
static int route_settings_lock(int client, const struct http_request *request, const char *token);
static int needs_settings_pin(const struct http_request *request);
static int reply_missing_app_header(int client);
static int start_pairing(int client);
static int redeem_pin(int client, const struct http_request *request);
static int invite_device(int client, const struct http_request *request);
static void hide_tv_pin(void);
static int reply_status(int client, const char *refresh_cookie);
static int delete_recording(int client, const struct http_request *request, const char *token,
  const char *rest);
static int deletes_for_good(int *known);
static int restore_recording(int client, const char *rest);
static int send_key(int client, const char *path);
static int key_press_known(const char *press);
static int reply_key_answer(int client);
static int reply_screen(int client);
static int forget_device(int client, const char *token);
static int reply_developer(int client);
static int add_developer_key(int client, const struct http_request *request);
static int remove_developer_key(int client, const char *id);
static int check_updates(int client);
static int revert_update(int client);
static int install_update(int client);
static int reply_text_field(int client);
static int route_app_login(int client, const struct http_request *request, const char *token);
static int send_text(int client, const struct http_request *request);
static cJSON *upstream_json(const struct upstream *target, const char *path);
static int reply_recording_locked(int client, const char *rest);
static int is_next_airing(const char *rest);
static int relay_next_airing(int client, const char *method, const char *rest);
static int reply_cjson(int client, int status, const char *extra_headers, cJSON *json);
static void cookie_header(const char *token, char *out, size_t size);
static int is(const struct http_request *request, const char *method, const char *path);
static const char *string_of(const cJSON *object, const char *name);
static int valid_uuid(const char *text);
static int raw_key_code(const char *text);
static int valid_developer_id(const char *text);
static int valid_host(const char *host);
static int valid_hostname(const char *name, size_t length);
static int valid_ipv6(const char *text, size_t length);
static int valid_port(const char *text);

void api_configure(const struct api_config *config) {
  settings = *config;
  control_api_configure(&settings);
  settings_lock_api_configure(&settings);
  agents_api_configure(&settings);
  guide_api_configure(&settings);
  finished_configure(&settings);
  recordings_api_configure(&settings);
  media_configure(&settings);
  mcp_configure(&settings);
  tuner_sharing_configure(&settings);
}

int api_handle(int client) {
  struct http_request *request = malloc(sizeof *request);
  if (!request) return -1;
  const int read_status = http_read_request(client, request);
  int status = read_status;
  if (read_status > 0) {
    http_reply_error(client, read_status, read_status == 413 ? "Request too large" : "Bad request");
  }
  else if (read_status == 0 && !strncmp(request->path, "/media/", 7)) {
    status = media_route(client, request);
  }
  else if (read_status == 0 && !strncmp(request->path, "/api/", 5)) {
    status = handle_api(client, request);
  }
  else if (read_status == 0) {
    status = mcp_route(client, request);
    if (!status) status = tuner_sharing_route(client, request);
    if (!status) status = handle_asset(client, request);
  }
  const int polled = status == 200 && is(request, "GET", API_PREFIX "text");
  if (status >= 0 && !polled) printf("WEB %s %s %d\n", request->method, request->path, status);
  memset(request->body, 0, request->body_size);
  free(request);
  return status;
}

static int handle_asset(int client, const struct http_request *request) {
  if (strcmp(request->method, "GET")) {
    http_reply_error(client, 405, "GET only");
    return 405;
  }
  for (unsigned long i = 0; i < web_asset_count; i++) {
    const struct web_asset *asset = &web_assets[i];
    if (strcmp(asset->path, request->path)) continue;
    const int font = !strncmp(asset->path, "/fonts/", 7);
    const int gzip = request->accepts_gzip && asset->gzip_size;
    char headers[768];
    const int length = snprintf(headers, sizeof headers, "%sETag: %s\r\nVary: Accept-Encoding\r\n",
      font ? FONT_CACHE_HEADER : PAGE_SECURITY_HEADERS, asset->etag);
    if (etag_matches(request->if_none_match, asset->etag)) {
      http_reply_not_modified(client, headers);
      return 304;
    }
    if (gzip && length > 0 && (size_t)length < sizeof headers) {
      snprintf(headers + length, sizeof headers - (size_t)length, "Content-Encoding: gzip\r\n");
    }
    http_reply(client, 200, asset->type, headers, gzip ? asset->gzip_data : asset->data,
      gzip ? asset->gzip_size : asset->size);
    return 200;
  }
  http_reply_error(client, 404, "Not found");
  return 404;
}

static int etag_matches(const char *if_none_match, const char *etag) {
  return if_none_match[0] && (!strcmp(if_none_match, "*") || strstr(if_none_match, etag));
}

static int handle_api(int client, const struct http_request *request) {
  const int pairing = is(request, "POST", API_PREFIX "pair/start") ||
    is(request, "POST", API_PREFIX "pair");
  if (pairing && !request->has_app_header) return reply_missing_app_header(client);
  if (is(request, "POST", API_PREFIX "pair/start")) return start_pairing(client);
  if (is(request, "POST", API_PREFIX "pair")) return redeem_pin(client, request);
  const int by_cookie = !request->bearer_token[0];
  const char *token = by_cookie ? request->cookie_token : request->bearer_token;
  if (!pairing_token_valid(token)) {
    http_reply_error(client, 401, "Pair this device first");
    return 401;
  }
  if (by_cookie && strcmp(request->method, "GET") && !request->has_app_header) {
    return reply_missing_app_header(client);
  }
  return handle_authorised(client, request, token, by_cookie);
}

static int reply_missing_app_header(int client) {
  http_reply_error(client, 403, "Missing X-Freetvbox header");
  return 403;
}

static int handle_authorised(int client, const struct http_request *request, const char *token,
  int by_cookie) {
  const char *recordings = API_PREFIX "recordings/";
  const char *keys = API_PREFIX "keys/";
  const char *developer_keys = API_PREFIX "developer/keys/";
  const char *agents = API_PREFIX "agents/";
  const char *refresh_cookie = by_cookie ? token : NULL;
  if (needs_settings_pin(request)) {
    const int refused = settings_lock_api_refuses(client, request, token);
    if (refused) return refused;
  }
  if (is(request, "GET", API_PREFIX "status")) return reply_status(client, refresh_cookie);
  struct api_answer answer = {0, NULL};
  if (is(request, "GET", API_PREFIX "recordings")) {
    recordings_api_list(&answer, 0);
    return api_answer_send(client, &answer);
  }
  if (is(request, "GET", API_PREFIX "recordings/deleted")) {
    recordings_api_list(&answer, 1);
    return api_answer_send(client, &answer);
  }
  if (is(request, "GET", API_PREFIX "media")) return media_reply_links(client, request);
  if (is(request, "GET", API_PREFIX "keys/answer")) return reply_key_answer(client);
  if (is(request, "GET", API_PREFIX "screen.bmp")) return reply_screen(client);
  if (is(request, "POST", API_PREFIX "forget")) return forget_device(client, token);
  if (is(request, "POST", API_PREFIX "pair/invite")) return invite_device(client, request);
  if (is(request, "GET", API_PREFIX "developer")) return reply_developer(client);
  if (is(request, "POST", API_PREFIX "developer/keys")) return add_developer_key(client, request);
  if (is(request, "GET", API_PREFIX "agents")) return agents_api_list(client);
  if (is(request, "POST", API_PREFIX "agents")) return agents_api_add(client, request);
  if (!strcmp(request->method, "DELETE") && !strncmp(request->path, agents, strlen(agents))) {
    return agents_api_remove(client, request->path + strlen(agents));
  }
  if (is(request, "POST", API_PREFIX "update/check")) return check_updates(client);
  if (is(request, "POST", API_PREFIX "update/revert")) return revert_update(client);
  if (is(request, "POST", API_PREFIX "update/install")) return install_update(client);
  if (!strncmp(request->path, API_PREFIX "tvheadend-login", strlen(API_PREFIX "tvheadend-login"))) {
    return route_app_login(client, request, token);
  }
  if (is(request, "GET", API_PREFIX "text")) return reply_text_field(client);
  if (is(request, "POST", API_PREFIX "text")) return send_text(client, request);
  const int lock_status = route_settings_lock(client, request, token);
  if (lock_status) return lock_status;
  const int control_status = route_control(client, request);
  if (control_status) return control_status;
  if (!strcmp(request->method, "DELETE") &&
    !strncmp(request->path, developer_keys, strlen(developer_keys))) {
    return remove_developer_key(client, request->path + strlen(developer_keys));
  }
  const int under_recordings = !strncmp(request->path, recordings, strlen(recordings));
  const int reads_or_posts = !strcmp(request->method, "GET") || !strcmp(request->method, "POST");
  if (under_recordings && reads_or_posts && is_next_airing(request->path + strlen(recordings))) {
    return relay_next_airing(client, request->method, request->path + strlen(recordings));
  }
  if (!strcmp(request->method, "GET") && under_recordings) {
    return reply_recording_locked(client, request->path + strlen(recordings));
  }
  if (!strcmp(request->method, "DELETE") && under_recordings) {
    return delete_recording(client, request, token, request->path + strlen(recordings));
  }
  if (!strcmp(request->method, "POST") && under_recordings) {
    return restore_recording(client, request->path + strlen(recordings));
  }
  if (!strcmp(request->method, "PATCH") && under_recordings) {
    recordings_api_protect(&answer, request->path + strlen(recordings), request->body);
    return api_answer_send(client, &answer);
  }
  if (!strcmp(request->method, "POST") && !strncmp(request->path, keys, strlen(keys))) {
    return send_key(client, request->path + strlen(keys));
  }
  const struct games_api_config games = {settings.games_dir, settings.disk_path};
  const int games_status = games_api_route(client, request, &games);
  if (games_status) return games_status;
  const int backup_status = backup_api_route(client, request, &settings);
  if (backup_status) return backup_status;
  const int guide_status = guide_api_route(client, request);
  if (guide_status) return guide_status;
  http_reply_error(client, 404, "Unknown API route");
  return 404;
}

static int route_control(int client, const struct http_request *request) {
  const char *reminders = API_PREFIX "reminders/";
  if (is(request, "GET", API_PREFIX "power")) return control_api_power(client);
  if (is(request, "POST", API_PREFIX "power")) return control_api_set_power(client, request);
  if (is(request, "GET", API_PREFIX "settings")) return control_api_settings(client);
  if (is(request, "PATCH", API_PREFIX "settings")) {
    return control_api_change_settings(client, request);
  }
  if (is(request, "POST", API_PREFIX "restart")) return control_api_restart(client);
  if (is(request, "POST", API_PREFIX "guide/update")) return control_api_update_guide(client);
  if (is(request, "GET", API_PREFIX "channels/scan")) return control_api_channel_scan(client);
  if (is(request, "GET", API_PREFIX "signal")) return control_api_signal(client);
  if (is(request, "POST", API_PREFIX "status/check")) return control_api_check_status(client);
  if (is(request, "GET", API_PREFIX "internet-speed")) {
    return control_api_internet_speed(client, request);
  }
  if (is(request, "POST", API_PREFIX "internet-speed")) {
    return control_api_internet_speed(client, request);
  }
  if (is(request, "GET", API_PREFIX "sleep-timer")) return control_api_sleep_timer(client, request);
  if (is(request, "POST", API_PREFIX "sleep-timer")) {
    return control_api_sleep_timer(client, request);
  }
  if (is(request, "DELETE", API_PREFIX "sleep-timer")) {
    return control_api_sleep_timer(client, request);
  }
  if (is(request, "GET", API_PREFIX "scheduled/by-time")) {
    return control_api_record_by_time(client, request);
  }
  if (is(request, "POST", API_PREFIX "scheduled/by-time")) {
    return control_api_record_by_time(client, request);
  }
  if (is(request, "POST", API_PREFIX "scheduled/by-time/check")) {
    return control_api_check_by_time(client, request);
  }
  if (is(request, "GET", API_PREFIX "reminders")) return control_api_reminders(client);
  if (is(request, "POST", API_PREFIX "reminders")) return control_api_add_reminder(client, request);
  if (!strcmp(request->method, "DELETE") && !strncmp(request->path, reminders, strlen(reminders))) {
    return control_api_remove_reminder(client, request->path + strlen(reminders));
  }
  if (is(request, "GET", API_PREFIX "favourites")) return control_api_favourites(client, request);
  if (is(request, "PUT", API_PREFIX "favourites")) return control_api_favourites(client, request);
  const char *streams = API_PREFIX "streams";
  const char *stream_route = request->path + strlen(streams);
  if (!strncmp(request->path, streams, strlen(streams)) && strchr("/", *stream_route)) {
    return control_api_streams(client, request, stream_route);
  }
  if (is(request, "GET", API_PREFIX "audio")) return control_api_audio(client);
  if (is(request, "POST", API_PREFIX "audio")) return control_api_choose_audio(client, request);
  if (is(request, "POST", API_PREFIX "watch")) return control_api_watch(client, request);
  if (is(request, "GET", API_PREFIX "parental")) return control_api_parental(client);
  if (is(request, "PATCH", API_PREFIX "parental")) {
    return control_api_change_parental(client, request);
  }
  if (is(request, "GET", API_PREFIX "kids-menu")) return control_api_kids_menu(client, request);
  if (is(request, "PATCH", API_PREFIX "kids-menu")) return control_api_kids_menu(client, request);
  if (is(request, "POST", API_PREFIX "kids-menu/open")) {
    return control_api_kids_menu_action(client, request, "open");
  }
  if (is(request, "POST", API_PREFIX "kids-menu/leave")) {
    return control_api_kids_menu_action(client, request, "leave");
  }
  if (is(request, "POST", API_PREFIX "kids-menu/extra-time")) {
    return control_api_kids_menu_action(client, request, "extra-time");
  }
  return 0;
}

static int route_settings_lock(int client, const struct http_request *request, const char *token) {
  if (is(request, "GET", API_PREFIX "settings-lock")) {
    return settings_lock_api_state(client, request, token);
  }
  if (is(request, "PUT", API_PREFIX "settings-lock")) {
    return settings_lock_api_set(client, request, token);
  }
  if (is(request, "DELETE", API_PREFIX "settings-lock")) {
    return settings_lock_api_clear(client, request, token);
  }
  if (is(request, "POST", API_PREFIX "settings-lock/unlock")) {
    return settings_lock_api_unlock(client, request, token);
  }
  if (is(request, "POST", API_PREFIX "settings-lock/relock")) {
    return settings_lock_api_relock(client, request, token);
  }
  return 0;
}

static int needs_settings_pin(const struct http_request *request) {
  const char *path = request->path + strlen(API_PREFIX);
  if (strncmp(request->path, API_PREFIX, strlen(API_PREFIX))) return 0;
  for (size_t i = 0; i < SETTINGS_ROUTE_COUNT; i++) {
    const struct settings_route *route = &settings_routes[i];
    const size_t length = strlen(route->path);
    const int under = route->path[length - 1] == '/' && !strncmp(path, route->path, length);
    if (strcmp(request->method, route->method)) continue;
    if (under || !strcmp(path, route->path)) return 1;
  }
  return 0;
}

static int start_pairing(int client) {
  char pin[PAIRING_PIN_DIGITS + 1];
  const enum pairing_result result = pairing_start(pin);
  if (result == PAIRING_TOO_SOON) {
    http_reply_error(client, 429, "A code is already on the TV");
    return 429;
  }
  if (result == PAIRING_LOCKED) {
    http_reply_error(client, 429, "Too many wrong codes. Try again in a few minutes");
    return 429;
  }
  if (result != PAIRING_OK) {
    http_reply_error(client, 503, "Could not make a code");
    return 503;
  }
  char path[64];
  snprintf(path, sizeof path, "/pair/show?pin=%s", pin);
  struct upstream_response shown;
  const int failed = upstream_get(&settings.freetvboxd, path, &shown) || shown.status != 200;
  upstream_response_free(&shown);
  if (failed) {
    http_reply_error(client, 503, "Could not show the code on the TV");
    return 503;
  }
  char json[64];
  snprintf(json, sizeof json, "{\"expires_in\":%d}\n", PAIRING_PIN_SECONDS);
  http_reply_json(client, 202, json);
  return 202;
}

static int redeem_pin(int client, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  char token[PAIRING_TOKEN_HEX + 1];
  int retry_after = 0;
  const enum pairing_result result = pairing_redeem(string_of(body, "pin"),
    string_of(body, "name"), token, &retry_after);
  cJSON_Delete(body);
  if (result == PAIRING_LOCKED || (result == PAIRING_WRONG_PIN && retry_after)) {
    char header[64];
    snprintf(header, sizeof header, "Retry-After: %d\r\n", retry_after);
    http_reply_json_with(client, 429, header,
      "{\"error\":\"Too many wrong codes. Try again in a few minutes\"}\n");
    return 429;
  }
  if (result == PAIRING_WRONG_PIN) {
    http_reply_error(client, 401, "That code is not right");
    return 401;
  }
  if (result == PAIRING_NO_PIN) {
    http_reply_error(client, 409,
      "No code is waiting. Show a code on the TV, or get a new code from a paired device");
    return 409;
  }
  if (result != PAIRING_OK) {
    http_reply_error(client, 503, "Could not save the pairing");
    return 503;
  }
  hide_tv_pin();
  char header[256];
  cookie_header(token, header, sizeof header);
  char json[128];
  snprintf(json, sizeof json, "{\"token\":\"%s\"}\n", token);
  http_reply_json_with(client, 200, header, json);
  return 200;
}

static int invite_device(int client, const struct http_request *request) {
  char pin[PAIRING_PIN_DIGITS + 1];
  int replaced_tv_pin = 0;
  const enum pairing_result result = pairing_invite(pin, &replaced_tv_pin);
  if (result == PAIRING_LOCKED) {
    http_reply_error(client, 429, "Too many wrong codes. Try again in a few minutes");
    return 429;
  }
  if (result != PAIRING_OK) {
    http_reply_error(client, 503, "Could not make a code");
    return 503;
  }
  if (replaced_tv_pin) hide_tv_pin();
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "code", pin);
  cJSON_AddNumberToObject(root, "expires_in", PAIRING_PIN_SECONDS);
  if (valid_host(request->host)) {
    char link[sizeof request->host + 32];
    snprintf(link, sizeof link, "http://%s/#pair=%s", request->host, pin);
    cJSON_AddStringToObject(root, "link", link);
  }
  return reply_cjson(client, 200, "Cache-Control: no-store\r\n", root);
}

static void hide_tv_pin(void) {
  struct upstream_response hidden;
  if (!upstream_get(&settings.freetvboxd, "/pair/hide", &hidden)) upstream_response_free(&hidden);
}

static int reply_status(int client, const char *refresh_cookie) {
  cJSON *root = cJSON_CreateObject();
  cJSON_AddItemToObject(root, "freetvboxd", upstream_json(&settings.freetvboxd, "/status"));
  cJSON_AddItemToObject(root, "network", upstream_json(&settings.freetvboxd, "/network"));
  cJSON_AddItemToObject(root, "tvheadend", upstream_json(&settings.tvheadend, "/api/serverinfo"));
  cJSON_AddItemToObject(root, "disk", api_disk_json());
  char header[256] = "";
  if (refresh_cookie) cookie_header(refresh_cookie, header, sizeof header);
  return reply_cjson(client, 200, header, root);
}

static int delete_recording(int client, const struct http_request *request, const char *token,
  const char *rest) {
  const char *deleted = "deleted/";
  const int now = !strncmp(rest, deleted, strlen(deleted));
  if (!now && !settings_lock_api_open(request, token)) {
    int known = 0;
    const int for_good = deletes_for_good(&known);
    if (!known) {
      http_reply_error(client, 502, "No response from the box");
      return 502;
    }
    const int refused = for_good ? settings_lock_api_refuses(client, request, token) : 0;
    if (refused) return refused;
  }
  struct api_answer answer = {0, NULL};
  if (now) recordings_api_delete_now(&answer, rest + strlen(deleted));
  else recordings_api_move_to_deleted(&answer, rest);
  return api_answer_send(client, &answer);
}

static int deletes_for_good(int *known) {
  cJSON *values = upstream_json(&settings.freetvboxd, "/settings");
  const cJSON *keeps = cJSON_GetObjectItem(values, "keep_deleted_recordings");
  *known = cJSON_IsBool(keeps);
  const int for_good = cJSON_IsFalse(keeps);
  cJSON_Delete(values);
  return for_good;
}

static int restore_recording(int client, const char *rest) {
  char uuid[UUID_HEX + 1];
  snprintf(uuid, sizeof uuid, "%s", rest);
  if (!valid_uuid(uuid) || strcmp(rest + UUID_HEX, RESTORE_SUFFIX)) {
    http_reply_error(client, 404, "Unknown API route");
    return 404;
  }
  struct api_answer answer = {0, NULL};
  recordings_api_restore(&answer, uuid);
  return api_answer_send(client, &answer);
}

static int is_next_airing(const char *rest) {
  char uuid[UUID_HEX + 1];
  snprintf(uuid, sizeof uuid, "%s", rest);
  return valid_uuid(uuid) && !strcmp(rest + UUID_HEX, NEXT_AIRING_SUFFIX);
}

static int relay_next_airing(int client, const char *method, const char *rest) {
  char path[96];
  snprintf(path, sizeof path, "%s%s", FREETVBOXD_RECORDINGS, rest);
  struct upstream_response response;
  const int failed = upstream_send(&settings.freetvboxd, method, path, NULL, NULL, &response);
  return api_relay_json(client, failed, &response);
}

static int reply_recording_locked(int client, const char *rest) {
  char uuid[UUID_HEX + 1];
  snprintf(uuid, sizeof uuid, "%s", rest);
  if (!valid_uuid(uuid) || strcmp(rest + UUID_HEX, "/locked")) {
    http_reply_error(client, 404, "Unknown API route");
    return 404;
  }
  return control_api_recording_locked(client, uuid);
}

static int send_key(int client, const char *path) {
  char name[KEY_NAME_BYTES];
  snprintf(name, sizeof name, "%.*s", (int)strcspn(path, "/"), path);
  const char *press = strchr(path, '/');
  if (!key_press_known(press)) {
    http_reply_error(client, 404, "Unknown key");
    return 404;
  }
  char freetvboxd_path[KEY_NAME_BYTES + 32] = "";
  for (size_t i = 0; i < KEY_ROUTE_COUNT; i++) {
    if (!strcmp(key_routes[i].name, name)) {
      snprintf(freetvboxd_path, sizeof freetvboxd_path, "%s", key_routes[i].freetvboxd_path);
    }
  }
  if (!freetvboxd_path[0] && raw_key_code(name)) {
    snprintf(freetvboxd_path, sizeof freetvboxd_path, "/key/%s", name);
  }
  if (!freetvboxd_path[0]) {
    http_reply_error(client, 404, "Unknown key");
    return 404;
  }
  if (press) {
    const size_t used = strlen(freetvboxd_path);
    snprintf(freetvboxd_path + used, sizeof freetvboxd_path - used, "%s", press);
  }
  struct upstream_response sent;
  if (upstream_get(&settings.freetvboxd, freetvboxd_path, &sent)) {
    http_reply_error(client, 502, "No response from the box");
    return 502;
  }
  const int status = sent.status;
  upstream_response_free(&sent);
  if (status == 409) {
    http_reply_error(client, 409, "No TV screen on this box");
    return 409;
  }
  if (status == 404) {
    http_reply_error(client, 404, "That key is not set up on this box");
    return 404;
  }
  if (status == 503) {
    http_reply_error(client, 503, "The TV did not take the volume key");
    return 503;
  }
  if (status != 200) {
    http_reply_error(client, 502, "The box sent an unexpected reply");
    return 502;
  }
  char json[64];
  snprintf(json, sizeof json, "{\"sent\":\"%s\"}\n", name);
  http_reply_json(client, 200, json);
  return 200;
}

static int key_press_known(const char *press) {
  return !press || !strcmp(press, "/tap") || !strcmp(press, "/held");
}

static int reply_key_answer(int client) {
  if (upstream_relay(&settings.freetvboxd, "/key/answer", client)) {
    http_reply_error(client, 502, "No response from the box");
    return 502;
  }
  return 200;
}

static int reply_screen(int client) {
  if (upstream_relay(&settings.freetvboxd_screen, "/screenshot.bmp?shared", client)) {
    http_reply_error(client, 502, "No response from the box");
    return 502;
  }
  return 200;
}

static int forget_device(int client, const char *token) {
  if (pairing_forget(token)) {
    http_reply_error(client, 503, "Could not forget this device");
    return 503;
  }
  settings_unlocks_drop_device(token);
  http_reply_json_with(client, 200,
    "Set-Cookie: ftb_token=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict\r\n",
    "{\"forgotten\":true}\n");
  return 200;
}

static int reply_developer(int client) {
  struct upstream_response response;
  const int failed = upstream_get(&settings.freetvboxd, "/developer", &response);
  return api_relay_json(client, failed, &response);
}

static int add_developer_key(int client, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  cJSON *forwarded = cJSON_CreateObject();
  cJSON_AddStringToObject(forwarded, "key", string_of(body, "key"));
  cJSON_AddStringToObject(forwarded, "name", string_of(body, "name"));
  cJSON_Delete(body);
  char *text = cJSON_PrintUnformatted(forwarded);
  cJSON_Delete(forwarded);
  if (!text) {
    http_reply_error(client, 503, "Out of memory");
    return 503;
  }
  struct upstream_response response;
  const int failed = upstream_send(&settings.freetvboxd, "POST", FREETVBOXD_DEVELOPER_KEYS,
    "application/json", text, &response);
  free(text);
  return api_relay_json(client, failed, &response);
}

static int remove_developer_key(int client, const char *id) {
  if (!valid_developer_id(id)) {
    http_reply_error(client, 404, "No developer key with that id");
    return 404;
  }
  char path[64];
  snprintf(path, sizeof path, "%s/%s", FREETVBOXD_DEVELOPER_KEYS, id);
  struct upstream_response response;
  const int failed = upstream_send(&settings.freetvboxd, "DELETE", path, NULL, NULL, &response);
  return api_relay_json(client, failed, &response);
}

static int check_updates(int client) {
  struct upstream_response response;
  const int failed = upstream_get(&settings.freetvboxd, FREETVBOXD_UPDATE_CHECK, &response);
  return api_relay_json(client, failed, &response);
}

static int revert_update(int client) {
  struct upstream_response response;
  const int failed = upstream_get(&settings.freetvboxd, FREETVBOXD_UPDATE_REVERT, &response);
  return api_relay_json(client, failed, &response);
}

static int install_update(int client) {
  struct upstream_response response;
  const int failed = upstream_get(&settings.freetvboxd, FREETVBOXD_UPDATE_INSTALL, &response);
  return api_relay_json(client, failed, &response);
}

static int route_app_login(int client, const struct http_request *request, const char *token) {
  const int on_login = !strcmp(request->path, API_PREFIX "tvheadend-login");
  const int on_reset = !strcmp(request->path, API_PREFIX "tvheadend-login/reset");
  const int known = (on_login && (!strcmp(request->method, "GET") ||
    !strcmp(request->method, "POST") || !strcmp(request->method, "DELETE"))) ||
    (on_reset && !strcmp(request->method, "POST"));
  if (!known) {
    http_reply_error(client, 404, "Unknown API route");
    return 404;
  }
  struct upstream_response response;
  const int failed = upstream_send(&settings.freetvboxd_control, request->method,
    on_reset ? FREETVBOXD_APP_LOGIN "/reset" : FREETVBOXD_APP_LOGIN, NULL, NULL, &response);
  if (failed) {
    http_reply_error(client, 502, "No response from the box");
    return 502;
  }
  const int status = response.status;
  cJSON *json = cJSON_Parse(response.body);
  if (response.body) memset(response.body, 0, response.size);
  upstream_response_free(&response);
  if (!cJSON_IsObject(json)) {
    cJSON_Delete(json);
    http_reply_error(client, 502, "The box sent an unexpected reply");
    return 502;
  }
  if (!strcmp(request->method, "GET") && !settings_lock_api_open(request, token)) {
    cJSON *password = cJSON_GetObjectItem(json, "password");
    if (cJSON_IsString(password)) memset(password->valuestring, 0, strlen(password->valuestring));
    cJSON_DeleteItemFromObject(json, "password");
  }
  return reply_cjson(client, status, NULL, json);
}

static int reply_text_field(int client) {
  struct upstream_response response;
  const int failed = upstream_get(&settings.freetvboxd, FREETVBOXD_TEXT, &response);
  return api_relay_json(client, failed, &response);
}

static int send_text(int client, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  const cJSON *id = cJSON_GetObjectItem(body, "id");
  const cJSON *text = cJSON_GetObjectItem(body, "text");
  const cJSON *submit = cJSON_GetObjectItem(body, "submit");
  const int submit_only = !text && cJSON_IsTrue(submit);
  const int valid_text = cJSON_IsString(text) || submit_only;
  if (!cJSON_IsNumber(id) || !valid_text || (submit && !cJSON_IsBool(submit))) {
    cJSON_Delete(body);
    http_reply_error(client, 400, "Send an id and text");
    return 400;
  }
  cJSON *forwarded = cJSON_CreateObject();
  cJSON_AddNumberToObject(forwarded, "id", id->valuedouble);
  if (text) cJSON_AddStringToObject(forwarded, "text", text->valuestring);
  cJSON_AddBoolToObject(forwarded, "submit", cJSON_IsTrue(submit));
  if (text) memset(text->valuestring, 0, strlen(text->valuestring));
  cJSON_Delete(body);
  char *encoded = cJSON_PrintUnformatted(forwarded);
  cJSON_Delete(forwarded);
  if (!encoded) {
    http_reply_error(client, 503, "Out of memory");
    return 503;
  }
  struct upstream_response response;
  const int failed = upstream_send(&settings.freetvboxd, "POST", FREETVBOXD_TEXT,
    "application/json", encoded, &response);
  memset(encoded, 0, strlen(encoded));
  free(encoded);
  return api_relay_json(client, failed, &response);
}

int api_relay_json(int client, int failed, struct upstream_response *response) {
  struct api_answer answer = {0, NULL};
  api_answer_relay(&answer, failed, response);
  return api_answer_send(client, &answer);
}

static cJSON *upstream_json(const struct upstream *target, const char *path) {
  struct upstream_response response;
  if (upstream_get(target, path, &response)) return cJSON_CreateNull();
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json ? json : cJSON_CreateNull();
}

cJSON *api_disk_json(void) {
  struct statvfs disk;
  if (statvfs(settings.disk_path, &disk)) return cJSON_CreateNull();
  cJSON *json = cJSON_CreateObject();
  const double block = (double)disk.f_frsize;
  cJSON_AddNumberToObject(json, "free_bytes", (double)disk.f_bavail * block);
  cJSON_AddNumberToObject(json, "total_bytes", (double)disk.f_blocks * block);
  return json;
}

static int reply_cjson(int client, int status, const char *extra_headers, cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text) {
    http_reply_error(client, 503, "Out of memory");
    return 503;
  }
  http_reply_json_with(client, status, extra_headers, text);
  free(text);
  return status;
}

static void cookie_header(const char *token, char *out, size_t size) {
  snprintf(out, size, "Set-Cookie: ftb_token=%s; Path=/; Max-Age=%d; HttpOnly; SameSite=Strict\r\n",
    token, COOKIE_MAX_AGE_SECONDS);
}

static int is(const struct http_request *request, const char *method, const char *path) {
  return !strcmp(request->method, method) && !strcmp(request->path, path);
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int valid_uuid(const char *text) {
  return strlen(text) == UUID_HEX && strspn(text, "0123456789abcdef") == UUID_HEX;
}

static int raw_key_code(const char *text) {
  const size_t length = strlen(text);
  return length >= 3 && length <= 10 && !strncmp(text, "0x", 2) &&
    strspn(text + 2, "0123456789abcdef") == length - 2;
}

static int valid_developer_id(const char *text) {
  return strlen(text) == DEVELOPER_ID_HEX && strspn(text, "0123456789abcdef") == DEVELOPER_ID_HEX;
}

static int valid_host(const char *host) {
  const int bracketed = host[0] == '[';
  const char *end = bracketed ? strchr(host, ']') : host + strcspn(host, ":");
  if (!end) return 0;
  const int name_ok = bracketed
    ? valid_ipv6(host + 1, (size_t)(end - host - 1))
    : valid_hostname(host, (size_t)(end - host));
  const char *after = bracketed ? end + 1 : end;
  return name_ok && (!*after || (*after == ':' && valid_port(after + 1)));
}

static int valid_hostname(const char *name, size_t length) {
  if (!length || length > HOSTNAME_LIMIT) return 0;
  size_t label = 0;
  for (size_t i = 0; i <= length; i++) {
    const int label_ends = i == length || name[i] == '.';
    if (label_ends && (!label || label > HOST_LABEL_LIMIT || name[i - 1] == '-')) return 0;
    if (label_ends) label = 0;
    else if (!isalnum((unsigned char)name[i]) && (name[i] != '-' || !label)) return 0;
    else label++;
  }
  return 1;
}

static int valid_ipv6(const char *text, size_t length) {
  size_t colons = 0;
  for (size_t i = 0; i < length; i++) {
    if (text[i] == ':') colons++;
    else if (!isxdigit((unsigned char)text[i])) return 0;
  }
  return length >= 2 && length <= IPV6_TEXT_LIMIT && colons >= 2;
}

static int valid_port(const char *text) {
  const size_t length = strlen(text);
  return length >= 1 && length <= 5 && strspn(text, "0123456789") == length &&
    atol(text) >= 1 && atol(text) <= 65535;
}

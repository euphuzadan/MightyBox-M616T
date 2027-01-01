#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../freetvboxd/folder_reader.h"
#include "backup_api.h"
#include "backup_format.h"
#include "booking_turn.h"

#define BACKUP_PATH "/api/v1/backup"
#define LAST_BACKUP_PATH BACKUP_PATH "/last"
#define RESTORE_PATH HTTP_BACKUP_RESTORE_PATH
#define CHANNELS_PATH "/api/channel/grid?limit=2000"
#define RULES_PATH "/api/dvr/autorec/grid?limit=1000"
#define CONFIGS_PATH "/api/dvr/config/grid?limit=100"
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"
#define CREATE_RULE_PATH "/api/dvr/autorec/create"
#define SAVE_PATH "/api/idnode/save"
#define DELETE_PATH "/api/idnode/delete"
#define LAST_BACKUP_FILE "last-backup"
#define STAGING ".kept-restore"
#define READY_FILE "ready"
#define PIN_CHECK_PATH "/settings-lock/check"
#define REQUEST_BYTES_LIMIT (BACKUP_BYTES_LIMIT + 64)
#define FOLDER_DEPTH_LIMIT 4
#define DISCARD_LIMIT (4 * 1024 * 1024)
#define SMALL_FILE_LIMIT (192 * 1024)
#define PATH_LIMIT 512
#define PROBLEM_LIMIT 200
#define RULES_LIMIT 200

struct box_state {
  cJSON *channels_grid;
  cJSON *rules_grid;
  char config_uuid[40];
};

struct restored_series {
  struct backup_rule_link *links;
  int count;
  cJSON *left_out;
  cJSON *switched_off;
  cJSON *kept;
};

struct staged_file {
  const char *name;
  char *text;
};

static const struct api_config *settings;
static pthread_mutex_t restore_lock = PTHREAD_MUTEX_INITIALIZER;

static int send_backup(int client);
static int send_last_backup(int client);
static int restore(int client, const struct http_request *request);
static char *receive_body(int client, const struct http_request *request);
static void discard_body(int client, const struct http_request *request);
static int pin_refused(int client, const char *pin);
static int restore_backup(int client, const cJSON *backup);
static int restore_on_box(int client, const cJSON *backup, const struct box_state *box,
  struct restored_series *series);
static int read_box(struct box_state *box);
static void free_box(struct box_state *box);
static int recording_now(void);
static int restore_rules(const cJSON *backup, const struct box_state *box,
  struct restored_series *series);
static void list_left_out(const cJSON *backup, struct restored_series *series);
static void remember_name(cJSON *list, const char *name);
static const cJSON *same_rule(const cJSON *rules, const cJSON *conf);
static int save_rule(const cJSON *existing, cJSON *conf, char *uuid, size_t size);
static void remove_other_rules(const cJSON *backup, const struct box_state *box,
  struct restored_series *series);
static int left_out_of(const cJSON *backup, const char *uuid);
static int linked(const struct restored_series *series, const char *uuid);
static int stage(const cJSON *backup, const struct box_state *box,
  const struct restored_series *series);
static int stage_files(const struct staged_file *files, int count);
static int empty_staging(void);
static int write_staged(const char *name, const char *text);
static int sync_folder(const char *path);
static int empty_folder(const char *path, int depth);
static int restart_box(int client, struct restored_series *series);
static int box_file_reads(const char *name);
static char *read_box_file(const char *name);
static void read_version(char *out, size_t size);
static cJSON *tvheadend_json(const char *path);
static cJSON *post_json(const char *path, const char *field, const cJSON *json);
static void encode(const char *text, char *out);
static const cJSON *entries_of(const cJSON *grid);
static const char *string_of(const cJSON *object, const char *name);
static void box_path(const char *name, char *out, size_t size);
static void last_backup_path(char *out, size_t size);
static int reply_json(int client, cJSON *json);
static int fail(int client, int status, const char *message);

int backup_api_route(int client, const struct http_request *request,
  const struct api_config *config) {
  settings = config;
  const int get = !strcmp(request->method, "GET");
  if (get && !strcmp(request->path, BACKUP_PATH)) return send_backup(client);
  if (get && !strcmp(request->path, LAST_BACKUP_PATH)) return send_last_backup(client);
  if (!strcmp(request->method, "POST") && !strcmp(request->path, RESTORE_PATH)) {
    return restore(client, request);
  }
  return 0;
}

static int send_backup(int client) {
  struct box_state box;
  static const char *const names[] = {"settings.conf", "favourites.txt", "hidden-channels.txt",
    "recording-priority.txt", "remote-keys.txt", "remote-buttons", "streams.json"};
  char *files[sizeof names / sizeof names[0]];
  int unread = 0;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    files[i] = read_box_file(names[i]);
    unread |= !files[i] || !box_file_reads(names[i]);
  }
  unread |= read_box(&box);
  char version[32];
  read_version(version, sizeof version);
  const time_t now = time(NULL);
  const struct backup_sources sources = {files[0], files[1], files[2], files[3], files[4],
    files[5], files[6], entries_of(box.channels_grid), entries_of(box.rules_grid),
    version, (double)now};
  cJSON *backup = unread ? NULL : backup_build(&sources);
  char *text = backup ? cJSON_Print(backup) : NULL;
  cJSON_Delete(backup);
  free_box(&box);
  for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) free(files[i]);
  if (!text) return fail(client, 502, "The backup could not be made. Try again");
  struct tm local;
  localtime_r(&now, &local);
  char header[128];
  strftime(header, sizeof header, "Cache-Control: no-store\r\nContent-Disposition: attachment; "
    "filename=\"freetvbox-backup-%Y-%m-%d.json\"\r\n", &local);
  http_reply(client, 200, "application/json; charset=utf-8", header, text, strlen(text));
  free(text);
  char path[PATH_LIMIT];
  last_backup_path(path, sizeof path);
  FILE *file = fopen(path, "w");
  if (file) {
    fprintf(file, "%lld\n", (long long)now);
    fclose(file);
  }
  return 200;
}

static int send_last_backup(int client) {
  char path[PATH_LIMIT];
  last_backup_path(path, sizeof path);
  long long saved_at = 0;
  FILE *file = fopen(path, "r");
  if (file && fscanf(file, "%lld", &saved_at) != 1) saved_at = 0;
  if (file) fclose(file);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddNumberToObject(json, "saved_at", saved_at > 0 ? (double)saved_at : 0);
  return reply_json(client, json);
}

static int restore(int client, const struct http_request *request) {
  if (request->content_length <= 0) return fail(client, 400, "The file is empty");
  if (request->content_length > REQUEST_BYTES_LIMIT) {
    discard_body(client, request);
    return fail(client, 413, backup_problem(BACKUP_NOT_A_BACKUP));
  }
  char *text = receive_body(client, request);
  if (!text) return fail(client, 400, "The upload stopped part way");
  cJSON *backup = NULL;
  char pin[BACKUP_PIN_TEXT];
  const enum backup_verdict verdict = backup_request_read(text,
    (size_t)request->content_length, pin, &backup);
  memset(text, 0, (size_t)request->content_length);
  free(text);
  if (verdict != BACKUP_GOOD) {
    memset(pin, 0, sizeof pin);
    return fail(client, 400, backup_problem(verdict));
  }
  const int refused = pin_refused(client, pin);
  memset(pin, 0, sizeof pin);
  if (refused) {
    cJSON_Delete(backup);
    return refused;
  }
  if (pthread_mutex_trylock(&restore_lock)) {
    cJSON_Delete(backup);
    return fail(client, 409, "A restore is already running");
  }
  const int status = restore_backup(client, backup);
  pthread_mutex_unlock(&restore_lock);
  cJSON_Delete(backup);
  return status;
}

static int pin_refused(int client, const char *pin) {
  char body[32] = "{}";
  if (*pin) snprintf(body, sizeof body, "{\"old_pin\":\"%s\"}", pin);
  struct upstream_response response;
  const int unanswered = upstream_send(&settings->freetvboxd_control, "POST", PIN_CHECK_PATH,
    "application/json", body, &response);
  memset(body, 0, sizeof body);
  if (!unanswered && response.status == 200) {
    upstream_response_free(&response);
    return 0;
  }
  return api_relay_json(client, unanswered, &response);
}

static char *receive_body(int client, const struct http_request *request) {
  const size_t size = (size_t)request->content_length;
  char *text = calloc(1, size + 1);
  if (!text) return NULL;
  size_t have = request->body_size;
  memcpy(text, request->body, have);
  while (have < size) {
    const ssize_t got = recv(client, text + have, size - have, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) {
      free(text);
      return NULL;
    }
    have += (size_t)got;
  }
  return text;
}

static void discard_body(int client, const struct http_request *request) {
  char scratch[4096];
  long left = request->content_length - (long)request->body_size;
  if (left > DISCARD_LIMIT) return;
  while (left > 0) {
    const ssize_t got = recv(client, scratch, sizeof scratch, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return;
    left -= got;
  }
}

static int restore_backup(int client, const cJSON *backup) {
  const int busy = recording_now();
  if (busy < 0) return fail(client, 502, "No response from the TV service");
  if (busy) return fail(client, 409, "Freetvbox can't restart during a recording");
  if (!booking_turn_take()) return fail(client, 502, "The restore did not finish. Try again");
  struct box_state box;
  if (read_box(&box)) {
    booking_turn_give();
    free_box(&box);
    return fail(client, 502, "No response from the TV service");
  }
  struct restored_series series = {calloc(RULES_LIMIT, sizeof *series.links), 0,
    cJSON_CreateArray(), cJSON_CreateArray(), cJSON_CreateArray()};
  const int status = restore_on_box(client, backup, &box, &series);
  booking_turn_give();
  free(series.links);
  cJSON_Delete(series.left_out);
  cJSON_Delete(series.switched_off);
  cJSON_Delete(series.kept);
  free_box(&box);
  return status;
}

static int restore_on_box(int client, const cJSON *backup, const struct box_state *box,
  struct restored_series *series) {
  list_left_out(backup, series);
  if (!box_file_reads("settings.conf") || !series->links || restore_rules(backup, box, series) || stage(backup, box, series)) {
    empty_staging();
    return fail(client, 502, "The restore did not finish. Try again");
  }
  remove_other_rules(backup, box, series);
  printf("WEB BACKUP RESTORED SERIES=%d LEFT_OUT=%d KEPT=%d\n", series->count,
    cJSON_GetArraySize(series->left_out), cJSON_GetArraySize(series->kept));
  return restart_box(client, series);
}

static int read_box(struct box_state *box) {
  memset(box, 0, sizeof *box);
  box->channels_grid = tvheadend_json(CHANNELS_PATH);
  box->rules_grid = tvheadend_json(RULES_PATH);
  cJSON *configs = tvheadend_json(CONFIGS_PATH);
  const cJSON *config;
  cJSON_ArrayForEach(config, entries_of(configs)) {
    const int is_default = !string_of(config, "name")[0];
    if (!box->config_uuid[0] || is_default) {
      snprintf(box->config_uuid, sizeof box->config_uuid, "%s", string_of(config, "uuid"));
    }
    if (is_default) break;
  }
  cJSON_Delete(configs);
  return !entries_of(box->channels_grid) || !entries_of(box->rules_grid) || !box->config_uuid[0];
}

static void free_box(struct box_state *box) {
  cJSON_Delete(box->channels_grid);
  cJSON_Delete(box->rules_grid);
}

static int recording_now(void) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  if (!entries_of(upcoming)) {
    cJSON_Delete(upcoming);
    return -1;
  }
  int busy = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries_of(upcoming)) {
    busy |= !strncmp(string_of(entry, "sched_status"), "recording", 9);
  }
  cJSON_Delete(upcoming);
  return busy;
}

static void list_left_out(const cJSON *backup, struct restored_series *series) {
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItemCaseSensitive(backup, "series_left_out")) {
    remember_name(series->left_out, string_of(rule, "name"));
  }
}

static void remember_name(cJSON *list, const char *name) {
  cJSON_AddItemToArray(list, cJSON_CreateString(*name ? name : "Untitled"));
}

static int restore_rules(const cJSON *backup, const struct box_state *box,
  struct restored_series *series) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(backup, "series")) {
    const cJSON *channel = cJSON_GetObjectItemCaseSensitive(entry, "channel");
    const cJSON *match = channel
      ? backup_channel_match(channel, entries_of(box->channels_grid)) : NULL;
    const cJSON *rule = cJSON_GetObjectItemCaseSensitive(entry, "rule");
    if (channel && !match) {
      remember_name(series->left_out, string_of(rule, "name"));
      continue;
    }
    cJSON *conf = backup_rule_conf(entry, match ? string_of(match, "uuid") : "",
      box->config_uuid);
    const cJSON *existing = same_rule(entries_of(box->rules_grid), conf);
    if (!backup_title_written_by_box(string_of(conf, "title"))) {
      cJSON_DeleteItemFromObjectCaseSensitive(conf, "enabled");
      if (!existing) {
        cJSON_AddBoolToObject(conf, "enabled", 0);
        remember_name(series->switched_off, string_of(rule, "name"));
      }
    }
    struct backup_rule_link *link = &series->links[series->count];
    link->id = string_of(entry, "id");
    const int failed = save_rule(existing, conf, link->uuid, sizeof link->uuid);
    cJSON_Delete(conf);
    if (failed) return 1;
    series->count++;
  }
  return 0;
}

static const cJSON *same_rule(const cJSON *rules, const cJSON *conf) {
  const cJSON *rule;
  cJSON_ArrayForEach(rule, rules) {
    if (!strcmp(string_of(rule, "title"), string_of(conf, "title")) &&
      !strcmp(string_of(rule, "channel"), string_of(conf, "channel")) &&
      !strcmp(string_of(rule, "name"), string_of(conf, "name"))) return rule;
  }
  return NULL;
}

static int save_rule(const cJSON *existing, cJSON *conf, char *uuid, size_t size) {
  if (existing) {
    snprintf(uuid, size, "%s", string_of(existing, "uuid"));
    cJSON_AddStringToObject(conf, "uuid", uuid);
    cJSON *saved = post_json(SAVE_PATH, "node", conf);
    cJSON_Delete(saved);
    return !saved;
  }
  cJSON *created = post_json(CREATE_RULE_PATH, "conf", conf);
  const cJSON *made = cJSON_GetObjectItemCaseSensitive(created, "uuid");
  if (cJSON_IsArray(made)) made = cJSON_GetArrayItem(made, 0);
  snprintf(uuid, size, "%s", cJSON_IsString(made) ? made->valuestring : "");
  cJSON_Delete(created);
  return !uuid[0];
}

static void remove_other_rules(const cJSON *backup, const struct box_state *box,
  struct restored_series *series) {
  const cJSON *rule;
  cJSON_ArrayForEach(rule, entries_of(box->rules_grid)) {
    const char *uuid = string_of(rule, "uuid");
    if (!*uuid || linked(series, uuid)) continue;
    const int removable = !left_out_of(backup, uuid) &&
      backup_can_hold_rule(rule, entries_of(box->channels_grid));
    char form[64];
    snprintf(form, sizeof form, "uuid=%s", uuid);
    struct upstream_response response;
    const int unanswered = !removable ||
      upstream_post_form(&settings->tvheadend, DELETE_PATH, form, &response);
    if (unanswered || response.status != 200) remember_name(series->kept, string_of(rule, "name"));
    if (!unanswered) upstream_response_free(&response);
  }
}

static int left_out_of(const cJSON *backup, const char *uuid) {
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItemCaseSensitive(backup, "series_left_out")) {
    if (!strcmp(string_of(rule, "id"), uuid)) return 1;
  }
  return 0;
}

static int linked(const struct restored_series *series, const char *uuid) {
  for (int i = 0; i < series->count; i++) {
    if (!strcmp(series->links[i].uuid, uuid)) return 1;
  }
  return 0;
}

static int stage(const cJSON *backup, const struct box_state *box,
  const struct restored_series *series) {
  char *current = read_box_file("settings.conf");
  struct staged_file files[] = {
    {"settings.conf", backup_settings_text(backup, current ? current : "")},
    {"favourites.txt", backup_channels_text(backup, "favourites")},
    {"hidden-channels.txt", backup_channels_text(backup, "hidden_channels")},
    {"recording-priority.txt", backup_priority_text(backup, series->links, series->count)},
    {"remote-keys.txt", backup_remote_keys_text(backup)},
    {"remote-buttons", backup_remote_buttons_text(backup, entries_of(box->channels_grid))},
    {"streams.json", cJSON_HasObjectItem(backup, "streams") ? backup_streams_text(backup) : NULL},
  };
  free(current);
  const int file_count = (int)(sizeof files / sizeof files[0]);
  const int keys_lost = cJSON_HasObjectItem(backup, "remote_keys") && !files[4].text;
  const int buttons_lost = cJSON_HasObjectItem(backup, "remote_buttons") && !files[5].text;
  const int streams_lost = cJSON_HasObjectItem(backup, "streams") && !files[6].text;
  const int failed = !files[0].text || !files[1].text || !files[2].text || !files[3].text ||
    keys_lost || buttons_lost || streams_lost || stage_files(files, file_count);
  for (int i = 0; i < file_count; i++) free(files[i].text);
  return failed;
}

static int stage_files(const struct staged_file *files, int count) {
  char folder[PATH_LIMIT];
  box_path(STAGING, folder, sizeof folder);
  if (empty_staging() || mkdir(folder, 0700)) return 1;
  for (int i = 0; i < count; i++) {
    if (files[i].text && write_staged(files[i].name, files[i].text)) return 1;
  }
  return sync_folder(folder) || write_staged(READY_FILE, "ready\n") || sync_folder(folder);
}

static int empty_staging(void) {
  char path[PATH_LIMIT];
  box_path(STAGING "/" READY_FILE, path, sizeof path);
  if (unlink(path) && errno != ENOENT && errno != ENOTDIR) return 1;
  box_path(STAGING, path, sizeof path);
  if (!unlink(path) || errno == ENOENT) return 0;
  return empty_folder(path, 0) || rmdir(path);
}

static int empty_folder(const char *path, int depth) {
  const int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  struct folder_reader *folder = fd >= 0 && depth < FOLDER_DEPTH_LIMIT
    ? folder_open_descriptor(fd)
    : NULL;
  if (!folder && fd >= 0) close(fd);
  if (!folder) return 1;
  struct folder_entry entry;
  int failed = 0;
  int found;
  while ((found = folder_next(folder, &entry)) > 0) {
    if (!strcmp(entry.name, ".") || !strcmp(entry.name, "..")) continue;
    char child[PATH_LIMIT * 2];
    snprintf(child, sizeof child, "%s/%s", path, entry.name);
    if (!unlink(child)) continue;
    failed |= empty_folder(child, depth + 1) || rmdir(child);
  }
  folder_close(folder);
  return failed || found < 0;
}

static int write_staged(const char *name, const char *text) {
  char relative[128];
  char path[PATH_LIMIT];
  snprintf(relative, sizeof relative, "%s/%s", STAGING, name);
  box_path(relative, path, sizeof path);
  const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
  if (fd < 0) return 1;
  const size_t size = strlen(text);
  size_t written = 0;
  while (written < size) {
    const ssize_t step = write(fd, text + written, size - written);
    if (step < 0 && errno == EINTR) continue;
    if (step <= 0) break;
    written += (size_t)step;
  }
  const int synced = !fsync(fd);
  return close(fd) || !synced || written != size;
}

static int sync_folder(const char *path) {
  const int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd < 0) return 1;
  const int failed = fsync(fd);
  close(fd);
  return failed != 0;
}

static int restart_box(int client, struct restored_series *series) {
  struct upstream_response response;
  const int unanswered = upstream_get(&settings->freetvboxd_control, "/restart", &response);
  const int restarting = !unanswered && response.status == 200;
  if (!unanswered) upstream_response_free(&response);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddBoolToObject(json, "restored", 1);
  cJSON_AddBoolToObject(json, "restarting", restarting);
  cJSON_AddItemToObject(json, "series_left_out", series->left_out);
  cJSON_AddItemToObject(json, "series_switched_off", series->switched_off);
  cJSON_AddItemToObject(json, "series_kept", series->kept);
  series->left_out = series->switched_off = series->kept = NULL;
  return reply_json(client, json);
}

static int box_file_reads(const char *name) {
  char path[PATH_LIMIT];
  char part[512];
  box_path(name, path, sizeof path);
  FILE *file = fopen(path, "r");
  if (!file) return errno == ENOENT;
  while (fread(part, 1, sizeof part, file) == sizeof part) continue;
  const int reads = !ferror(file);
  fclose(file);
  return reads;
}

static char *read_box_file(const char *name) {
  char path[PATH_LIMIT];
  box_path(name, path, sizeof path);
  FILE *file = fopen(path, "r");
  char *text = calloc(1, SMALL_FILE_LIMIT + 1);
  if (file && text) text[fread(text, 1, SMALL_FILE_LIMIT, file)] = 0;
  if (file) fclose(file);
  return text;
}

static void read_version(char *out, size_t size) {
  struct upstream_response response;
  snprintf(out, size, "unknown");
  if (upstream_get(&settings->freetvboxd, "/status", &response)) return;
  cJSON *status = cJSON_Parse(response.body);
  const char *version = string_of(status, "version");
  if (*version) snprintf(out, size, "%s", version);
  cJSON_Delete(status);
  upstream_response_free(&response);
}

static cJSON *tvheadend_json(const char *path) {
  struct upstream_response response;
  if (upstream_get(&settings->tvheadend, path, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json;
}

static cJSON *post_json(const char *path, const char *field, const cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  const size_t prefix = strlen(field) + 1;
  char *form = text ? malloc(prefix + strlen(text) * 3 + 1) : NULL;
  cJSON *reply = NULL;
  if (form) {
    snprintf(form, prefix + 1, "%s=", field);
    encode(text, form + prefix);
    struct upstream_response response;
    if (!upstream_post_form(&settings->tvheadend, path, form, &response)) {
      if (response.status == 200) reply = cJSON_Parse(response.body);
      if (response.status == 200 && !reply) reply = cJSON_CreateObject();
      upstream_response_free(&response);
    }
  }
  free(form);
  free(text);
  return reply;
}

static void encode(const char *text, char *out) {
  static const char hex[] = "0123456789ABCDEF";
  for (const unsigned char *at = (const unsigned char *)text; *at; at++) {
    *out++ = '%';
    *out++ = hex[*at >> 4];
    *out++ = hex[*at & 15];
  }
  *out = 0;
}

static const cJSON *entries_of(const cJSON *grid) {
  const cJSON *entries = cJSON_GetObjectItemCaseSensitive(grid, "entries");
  return cJSON_IsArray(entries) ? entries : NULL;
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static void box_path(const char *name, char *out, size_t size) {
  snprintf(out, size, "%s/%s", settings->box_dir, name);
}

static void last_backup_path(char *out, size_t size) {
  snprintf(out, size, "%s/%s", settings->data_dir, LAST_BACKUP_FILE);
}

static int reply_json(int client, cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text) return fail(client, 503, "Out of memory");
  http_reply_json(client, 200, text);
  free(text);
  return 200;
}

static int fail(int client, int status, const char *message) {
  http_reply_error(client, status, message);
  return status;
}

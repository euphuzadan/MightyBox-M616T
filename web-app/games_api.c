#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "../freetvboxd/folder_reader.h"
#include "../freetvboxd/game_files.h"
#include "../freetvboxd/game_times.h"
#include "games_api.h"
#include "http.h"

#define GAMES_ROUTE "/api/v1/games"
#define FREE_SPACE_FLOOR_BYTES (2LL * 1024 * 1024 * 1024)
#define GAMES_LIST_LIMIT 64
#define CHUNK_BYTES 16384
#define TEMPORARY_PREFIX ".upload-"
#define FOLDER_UNREAD "The games folder can't be read"

struct upload {
  int client;
  const struct http_request *request;
  int fd;
  char temporary[GAME_PATH_LIMIT + 32];
  uint8_t header[GAME_HEADER_BYTES];
  size_t header_size;
  long written;
};

static int reply_list(int client, const struct games_api_config *config);
static int receive_file(int client, const struct http_request *request,
  const struct games_api_config *config, const char *encoded);
static int remove_file(int client, const struct games_api_config *config, const char *encoded);
static int decode_name(const char *encoded, char *out, size_t size);
static int hex_value(int c);
static int copy_body(struct upload *upload);
static int keep_bytes(struct upload *upload, const char *data, size_t size);
static int enough_space(const struct games_api_config *config, long incoming);
static int refuse(int client, int status, const char *message, const char *temporary);
static cJSON *file_json(const char *folder, const char *file_name);
static int ensure_folder(const char *folder);
static void saves_folder(const char *games_dir, char *out, size_t size);
static int reply_json(int client, int status, cJSON *json);

void games_api_remove_stopped_uploads(const char *games_dir) {
  struct folder_reader *directory = folder_open(games_dir);
  if (!directory) return;
  struct folder_entry entry;
  while (folder_next(directory, &entry) > 0) {
    if (strncmp(entry.name, TEMPORARY_PREFIX, strlen(TEMPORARY_PREFIX))) continue;
    unlinkat(folder_descriptor(directory), entry.name, 0);
  }
  folder_close(directory);
}

int games_api_route(int client, const struct http_request *request,
  const struct games_api_config *config) {
  const char *files = GAMES_ROUTE "/files/";
  const size_t files_length = strlen(files);
  if (!strcmp(request->path, GAMES_ROUTE) && !strcmp(request->method, "GET")) {
    return reply_list(client, config);
  }
  if (strncmp(request->path, files, files_length)) return 0;
  const char *encoded = request->path + files_length;
  if (!strcmp(request->method, "PUT")) return receive_file(client, request, config, encoded);
  if (!strcmp(request->method, "DELETE")) return remove_file(client, config, encoded);
  http_reply_error(client, 405, "Use PUT or DELETE");
  return 405;
}

static int reply_list(int client, const struct games_api_config *config) {
  ensure_folder(config->games_dir);
  cJSON *root = cJSON_CreateObject();
  cJSON *list = cJSON_AddArrayToObject(root, "files");
  struct folder_reader *directory = folder_open(config->games_dir);
  int count = 0;
  int found = 0;
  struct folder_entry entry;
  while (directory && count < GAMES_LIST_LIMIT && (found = folder_next(directory, &entry)) > 0) {
    if (!game_file_name_allowed(entry.name)) continue;
    if (game_file_is_cue_track(config->games_dir, entry.name)) continue;
    cJSON *item = file_json(config->games_dir, entry.name);
    if (!item) continue;
    cJSON_AddItemToArray(list, item);
    count++;
  }
  if (directory) folder_close(directory);
  if (found < 0) {
    cJSON_Delete(root);
    return refuse(client, 500, FOLDER_UNREAD, NULL);
  }
  struct statvfs disk;
  const int known = !statvfs(config->disk_path, &disk);
  cJSON_AddNumberToObject(root, "free_bytes", known ? (double)disk.f_bavail * disk.f_frsize : 0);
  return reply_json(client, 200, root);
}

static int receive_file(int client, const struct http_request *request,
  const struct games_api_config *config, const char *encoded) {
  char name[GAME_NAME_LIMIT];
  if (decode_name(encoded, name, sizeof name) || !game_file_name_allowed(name)) {
    return refuse(client, 400, "Use a game file type from the list, with a plain name", NULL);
  }
  if (request->content_length <= 0) return refuse(client, 411, "The file is empty", NULL);
  if (request->content_length > game_file_bytes_limit(name)) {
    return refuse(client, 413, "This file is too big for its console", NULL);
  }
  if (ensure_folder(config->games_dir)) return refuse(client, 500, "No games folder", NULL);
  if (!enough_space(config, request->content_length)) {
    return refuse(client, 507, "Not enough free space. Some space must stay free for recordings", NULL);
  }
  struct upload upload = {.client = client, .request = request};
  snprintf(upload.temporary, sizeof upload.temporary, "%s/%sXXXXXX", config->games_dir,
    TEMPORARY_PREFIX);
  upload.fd = mkstemp(upload.temporary);
  if (upload.fd < 0) return refuse(client, 500, "Cannot write the file", NULL);
  fchmod(upload.fd, 0644);
  const int copied = copy_body(&upload) || fsync(upload.fd);
  const int closed = close(upload.fd);
  if (copied || closed) return refuse(client, 400, "The upload stopped part way", upload.temporary);
  const enum game_system system = game_file_system(name, upload.header, upload.header_size);
  if (system == GAME_SYSTEM_NONE || upload.written > game_system_info(system)->bytes_limit) {
    return refuse(client, 415, "This is not a game file for a supported console",
      upload.temporary);
  }
  char target[GAME_PATH_LIMIT];
  snprintf(target, sizeof target, "%s/%s", config->games_dir, name);
  if (rename(upload.temporary, target)) {
    return refuse(client, 500, "Cannot save the file", upload.temporary);
  }
  cJSON *item = file_json(config->games_dir, name);
  return reply_json(client, 201, item ? item : cJSON_CreateObject());
}

static int remove_file(int client, const struct games_api_config *config, const char *encoded) {
  char name[GAME_NAME_LIMIT];
  if (decode_name(encoded, name, sizeof name) || !game_file_name_allowed(name)) {
    return refuse(client, 400, "Not a game file name", NULL);
  }
  char saves[GAME_PATH_LIMIT];
  saves_folder(config->games_dir, saves, sizeof saves);
  const int deleted = game_file_delete(config->games_dir, saves, name);
  if (deleted < 0) return refuse(client, 400, "Not a game file name", NULL);
  if (deleted == GAME_FILE_FOLDER_UNREAD) return refuse(client, 500, FOLDER_UNREAD, NULL);
  if (deleted) return refuse(client, 404, "No game file with that name", NULL);
  http_reply(client, 204, "text/plain", NULL, NULL, 0);
  return 204;
}

static int decode_name(const char *encoded, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = encoded; *at; at++) {
    int c = (unsigned char)*at;
    if (c == '%') {
      const int high = hex_value(at[1]);
      const int low = high < 0 ? -1 : hex_value(at[2]);
      if (low < 0) return 1;
      c = high * 16 + low;
      at += 2;
    }
    if (c == '/' || c == 0 || used + 1 >= size) return 1;
    out[used++] = (char)c;
  }
  out[used] = 0;
  return used == 0;
}

static int hex_value(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  c = tolower(c);
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

static int copy_body(struct upload *upload) {
  const long total = upload->request->content_length;
  if (keep_bytes(upload, upload->request->body, upload->request->body_size)) return 1;
  char chunk[CHUNK_BYTES];
  while (upload->written < total) {
    const long left = total - upload->written;
    const size_t wanted = left < CHUNK_BYTES ? (size_t)left : CHUNK_BYTES;
    const ssize_t got = recv(upload->client, chunk, wanted, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return 1;
    if (keep_bytes(upload, chunk, (size_t)got)) return 1;
  }
  return 0;
}

static int keep_bytes(struct upload *upload, const char *data, size_t size) {
  if (!size) return 0;
  if (upload->written + (long)size > upload->request->content_length) return 1;
  if (upload->header_size < GAME_HEADER_BYTES) {
    const size_t room = GAME_HEADER_BYTES - upload->header_size;
    const size_t taken = size < room ? size : room;
    memcpy(upload->header + upload->header_size, data, taken);
    upload->header_size += taken;
  }
  size_t done = 0;
  while (done < size) {
    const ssize_t wrote = write(upload->fd, data + done, size - done);
    if (wrote < 0 && errno == EINTR) continue;
    if (wrote <= 0) return 1;
    done += (size_t)wrote;
  }
  upload->written += (long)size;
  return 0;
}

static int enough_space(const struct games_api_config *config, long incoming) {
  struct statvfs disk;
  if (statvfs(config->disk_path, &disk)) return 0;
  const long long free_bytes = (long long)disk.f_bavail * (long long)disk.f_frsize;
  return free_bytes - incoming >= FREE_SPACE_FLOOR_BYTES;
}

static int refuse(int client, int status, const char *message, const char *temporary) {
  if (temporary) unlink(temporary);
  http_reply_error(client, status, message);
  return status;
}

static cJSON *file_json(const char *folder, const char *file_name) {
  char path[GAME_PATH_LIMIT];
  snprintf(path, sizeof path, "%s/%s", folder, file_name);
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  uint8_t header[GAME_HEADER_BYTES];
  const size_t size = fread(header, 1, sizeof header, file);
  fseek(file, 0, SEEK_END);
  const long bytes = ftell(file);
  fclose(file);
  const enum game_system system = game_file_system(file_name, header, size);
  if (system == GAME_SYSTEM_NONE) return NULL;
  char name[GAME_NAME_LIMIT];
  game_file_display_name(file_name, name, sizeof name);
  cJSON *item = cJSON_CreateObject();
  cJSON_AddStringToObject(item, "file", file_name);
  cJSON_AddStringToObject(item, "name", name);
  cJSON_AddStringToObject(item, "system", game_system_info(system)->name);
  cJSON_AddNumberToObject(item, "bytes", (double)bytes);
  cJSON_AddNumberToObject(item, "added", (double)game_added_time(path));
  char saves[GAME_PATH_LIMIT];
  saves_folder(folder, saves, sizeof saves);
  cJSON_AddNumberToObject(item, "last_played", (double)game_last_played_time(path, saves));
  return item;
}

static int ensure_folder(const char *folder) {
  char path[GAME_PATH_LIMIT];
  snprintf(path, sizeof path, "%s", folder);
  for (char *at = path + 1; *at; at++) {
    if (*at != '/') continue;
    *at = 0;
    mkdir(path, 0755);
    *at = '/';
  }
  return mkdir(path, 0755) && errno != EEXIST;
}

static int reply_json(int client, int status, cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text) {
    http_reply_error(client, 503, "Out of memory");
    return 503;
  }
  http_reply_json(client, status, text);
  free(text);
  return status;
}

static void saves_folder(const char *games_dir, char *out, size_t size) {
  snprintf(out, size, "%s", games_dir);
  char *slash = strrchr(out, '/');
  if (slash) snprintf(slash, size - (size_t)(slash - out), "/saves");
}

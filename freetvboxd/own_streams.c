#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "durable_file.h"
#include "own_streams.h"

#define FILE_LIMIT (512 * 1024)
#define PATH_SIZE 200
#define RANDOM_BYTES (OWN_STREAM_ID_DIGITS / 2)

static pthread_mutex_t streams_lock = PTHREAD_MUTEX_INITIALIZER;
static char streams_path[PATH_SIZE];
static struct own_stream streams[OWN_STREAMS_LIMIT];
static int stream_count;
static int list_known;
static int list_damaged;
static int file_unread;
static char removed_ids[OWN_STREAMS_LIMIT][UI_CHANNEL_UUID_SIZE];
static int removed_count;
static int rows_left = OWN_STREAMS_LIMIT;

static void load_file(void);
static char *read_file(void);
static int read_streams(const cJSON *list);
static int keep_damaged_file(void);
static void damaged_path(char *out, size_t size);
static void note_removed(const char *id);
static int was_removed(const char *id);
static int read_stream(const cJSON *item, struct own_stream *out);
static const char *text_in(const cJSON *item, const char *name);
static int64_t moment_in(const cJSON *item, const char *name);
static enum own_streams_answer check_wish(const struct own_stream_wish *wish,
  struct own_stream *out);
static enum own_streams_answer insert(const struct own_stream *stream);
static int find(const char *id);
static int find_address(const char *address);
static int same_address(const char *one, const char *other);
static int next_number(int from, const struct ui_channel *channels, int count);
static struct ui_channel channel_of(const struct own_stream *stream);
static void drop_at(int at);
static int make_id(char *out, size_t size);
static int save(void);
static cJSON *stream_json(const struct own_stream *stream);

void own_streams_load(const char *path) {
  pthread_mutex_lock(&streams_lock);
  snprintf(streams_path, sizeof streams_path, "%s", path);
  stream_count = 0;
  list_known = 0;
  load_file();
  pthread_mutex_unlock(&streams_lock);
}

int own_streams_copy(struct own_stream *out, int limit) {
  pthread_mutex_lock(&streams_lock);
  const int count = stream_count < limit ? stream_count : limit;
  memcpy(out, streams, sizeof streams[0] * (size_t)count);
  pthread_mutex_unlock(&streams_lock);
  return count;
}

int own_streams_find(const char *id, struct own_stream *out) {
  pthread_mutex_lock(&streams_lock);
  const int at = find(id);
  if (at >= 0) *out = streams[at];
  pthread_mutex_unlock(&streams_lock);
  return at >= 0;
}

int own_streams_gone(const char *id) {
  pthread_mutex_lock(&streams_lock);
  const int gone = was_removed(id) || (list_known && !list_damaged && find(id) < 0);
  pthread_mutex_unlock(&streams_lock);
  return gone;
}

int own_streams_append(struct ui_channel *channels, int count, int limit) {
  pthread_mutex_lock(&streams_lock);
  rows_left = limit - count - stream_count;
  for (int radio = 0; radio <= 1; radio++) {
    int number = radio ? OWN_STREAMS_RADIO_START : OWN_STREAMS_TV_START;
    for (int i = 0; i < stream_count; i++) {
      if (streams[i].radio != radio) continue;
      number = next_number(number, channels, count);
      streams[i].number = number++;
      if (count < limit) channels[count++] = channel_of(&streams[i]);
    }
  }
  pthread_mutex_unlock(&streams_lock);
  return count;
}

enum own_streams_answer own_streams_add(const struct own_stream_wish *wish, char *id,
  size_t size) {
  struct own_stream wanted;
  enum own_streams_answer answer = check_wish(wish, &wanted);
  if (answer != OWN_STREAMS_OK) return answer;
  pthread_mutex_lock(&streams_lock);
  const int at = find_address(wanted.address);
  if (at >= 0 && !streams[at].trial) {
    answer = OWN_STREAMS_KNOWN;
    snprintf(id, size, "%s", streams[at].id);
  } else {
    if (at >= 0) {
      snprintf(wanted.id, sizeof wanted.id, "%s", streams[at].id);
      wanted.health = streams[at].health;
      wanted.checked_at = streams[at].checked_at;
      drop_at(at);
    }
    snprintf(id, size, "%s", wanted.id);
    answer = insert(&wanted);
    if (answer == OWN_STREAMS_OK && save()) {
      drop_at(find(wanted.id));
      answer = OWN_STREAMS_NOT_SAVED;
    }
  }
  pthread_mutex_unlock(&streams_lock);
  return answer;
}

enum own_streams_answer own_streams_try(const struct own_stream_wish *wish, char *id,
  size_t size) {
  struct own_stream wanted;
  enum own_streams_answer answer = check_wish(wish, &wanted);
  if (answer != OWN_STREAMS_OK) return answer;
  own_streams_end_trial("");
  pthread_mutex_lock(&streams_lock);
  const int at = find_address(wanted.address);
  if (at < 0) {
    wanted.trial = 1;
    answer = insert(&wanted);
  }
  snprintf(id, size, "%s", at < 0 ? wanted.id : streams[at].id);
  pthread_mutex_unlock(&streams_lock);
  return answer;
}

int own_streams_end_trial(const char *kept_id) {
  int ended = 0;
  pthread_mutex_lock(&streams_lock);
  for (int i = stream_count - 1; i >= 0; i--) {
    if (!streams[i].trial || !strcmp(streams[i].id, kept_id)) continue;
    drop_at(i);
    ended = 1;
  }
  pthread_mutex_unlock(&streams_lock);
  return ended;
}

enum own_streams_answer own_streams_change(const char *id, const char *name,
  const char *address) {
  char folded[UI_TEXT] = "";
  if (name) own_stream_fold_text(name, folded, sizeof folded);
  if (name && !folded[0]) return OWN_STREAMS_BAD_NAME;
  if (address && own_stream_address_long(address)) return OWN_STREAMS_LONG_ADDRESS;
  if (address && !own_stream_address_good(address)) return OWN_STREAMS_BAD_ADDRESS;
  pthread_mutex_lock(&streams_lock);
  const int at = find(id);
  const int other = address ? find_address(address) : -1;
  enum own_streams_answer answer = at < 0 ? OWN_STREAMS_NOT_FOUND
    : other >= 0 && other != at ? OWN_STREAMS_KNOWN : OWN_STREAMS_OK;
  if (answer == OWN_STREAMS_OK) {
    const struct own_stream before = streams[at];
    if (name) snprintf(streams[at].name, sizeof streams[at].name, "%s", folded);
    if (address && strcmp(address, before.address)) {
      snprintf(streams[at].address, sizeof streams[at].address, "%s", address);
      streams[at].health = OWN_STREAM_UNCHECKED;
      streams[at].checked_at = 0;
      streams[at].silent_since = 0;
      streams[at].refusal[0] = 0;
      streams[at].codec[0] = 0;
    }
    if (save()) {
      streams[at] = before;
      answer = OWN_STREAMS_NOT_SAVED;
    }
  }
  pthread_mutex_unlock(&streams_lock);
  return answer;
}

enum own_streams_answer own_streams_remove(const char *id) {
  pthread_mutex_lock(&streams_lock);
  const int at = find(id);
  enum own_streams_answer answer = at < 0 ? OWN_STREAMS_NOT_FOUND : OWN_STREAMS_OK;
  if (at >= 0) {
    const struct own_stream removed = streams[at];
    drop_at(at);
    if (save()) {
      memmove(&streams[at + 1], &streams[at], sizeof streams[0] * (size_t)(stream_count - at));
      streams[at] = removed;
      stream_count++;
      rows_left--;
      answer = OWN_STREAMS_NOT_SAVED;
    } else note_removed(id);
  }
  pthread_mutex_unlock(&streams_lock);
  return answer;
}

enum own_streams_answer own_streams_order(int radio, const char (*ids)[UI_CHANNEL_UUID_SIZE],
  int count) {
  static struct own_stream ordered[OWN_STREAMS_LIMIT];
  static struct own_stream before[OWN_STREAMS_LIMIT];
  int taken[OWN_STREAMS_LIMIT] = {0};
  pthread_mutex_lock(&streams_lock);
  int placed = 0;
  int good = 1;
  for (int i = 0; good && i < stream_count; i++) {
    ordered[i] = streams[i];
    if (streams[i].radio != radio || streams[i].trial) continue;
    const int at = placed < count ? find(ids[placed]) : -1;
    good = at >= 0 && !taken[at] && streams[at].radio == radio && !streams[at].trial;
    if (!good) break;
    taken[at] = 1;
    ordered[i] = streams[at];
    placed++;
  }
  enum own_streams_answer answer = good && placed == count ? OWN_STREAMS_OK
    : OWN_STREAMS_BAD_ORDER;
  if (answer == OWN_STREAMS_OK) {
    const size_t bytes = sizeof streams[0] * (size_t)stream_count;
    memcpy(before, streams, bytes);
    memcpy(streams, ordered, bytes);
    if (save()) {
      memcpy(streams, before, bytes);
      answer = OWN_STREAMS_NOT_SAVED;
    }
  }
  pthread_mutex_unlock(&streams_lock);
  return answer;
}

enum own_streams_answer own_streams_note_logo(const char *id, int64_t version) {
  pthread_mutex_lock(&streams_lock);
  const int at = find(id);
  enum own_streams_answer answer = at < 0 ? OWN_STREAMS_NOT_FOUND : OWN_STREAMS_OK;
  if (at >= 0) {
    const int64_t before = streams[at].logo;
    streams[at].logo = version;
    if (save()) {
      streams[at].logo = before;
      answer = OWN_STREAMS_NOT_SAVED;
    }
  }
  pthread_mutex_unlock(&streams_lock);
  return answer;
}

void own_streams_note_plays(const char *id, enum own_stream_kind kind, int64_t now) {
  pthread_mutex_lock(&streams_lock);
  const int at = find(id);
  if (at >= 0) {
    const int radio = kind == OWN_STREAM_KIND_UNKNOWN ? streams[at].radio
      : kind == OWN_STREAM_RADIO;
    const int changed = streams[at].health != OWN_STREAM_PLAYS || streams[at].radio != radio;
    streams[at].radio = radio;
    streams[at].health = OWN_STREAM_PLAYS;
    streams[at].checked_at = now;
    streams[at].silent_since = 0;
    streams[at].refusal[0] = 0;
    streams[at].codec[0] = 0;
    if (changed && !streams[at].trial) save();
  }
  pthread_mutex_unlock(&streams_lock);
}

void own_streams_note_silent(const char *id, const char *refusal, const char *codec,
  int64_t now) {
  pthread_mutex_lock(&streams_lock);
  const int at = find(id);
  if (at >= 0) {
    const int changed = streams[at].health != OWN_STREAM_SILENT;
    if (changed) streams[at].silent_since = now;
    streams[at].health = OWN_STREAM_SILENT;
    streams[at].checked_at = now;
    own_stream_fold_text(refusal, streams[at].refusal, sizeof streams[at].refusal);
    own_stream_fold_text(codec, streams[at].codec, sizeof streams[at].codec);
    if (changed && !streams[at].trial) save();
  }
  pthread_mutex_unlock(&streams_lock);
}

static void load_file(void) {
  char *text = read_file();
  const int whole = text != NULL;
  cJSON *json = text ? cJSON_Parse(text) : NULL;
  free(text);
  const cJSON *list = cJSON_GetObjectItemCaseSensitive(json, "streams");
  list_known = cJSON_IsArray(list);
  const int unread = list_known ? read_streams(list) : 0;
  cJSON_Delete(json);
  if (whole && (!list_known || unread) && !keep_damaged_file() && stream_count) save();
  char damaged[PATH_SIZE + sizeof OWN_STREAMS_DAMAGED_ENDING];
  damaged_path(damaged, sizeof damaged);
  list_damaged = !access(damaged, F_OK);
}

static int read_streams(const cJSON *list) {
  int unread = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    struct own_stream stream;
    if (stream_count == OWN_STREAMS_LIMIT || read_stream(item, &stream)) {
      unread++;
      continue;
    }
    if (find(stream.id) >= 0 || find_address(stream.address) >= 0) continue;
    streams[stream_count++] = stream;
  }
  return unread;
}

static int keep_damaged_file(void) {
  char damaged[PATH_SIZE + sizeof OWN_STREAMS_DAMAGED_ENDING];
  damaged_path(damaged, sizeof damaged);
  printf("FREETVBOXD OWN_STREAMS DAMAGED READ=%d\n", stream_count);
  const int failed = rename(streams_path, damaged);
  return failed && errno != ENOENT ? -1 : 0;
}

static void damaged_path(char *out, size_t size) {
  snprintf(out, size, "%s%s", streams_path, OWN_STREAMS_DAMAGED_ENDING);
}

static void note_removed(const char *id) {
  if (!own_stream_id_good(id)) return;
  snprintf(removed_ids[removed_count++ % OWN_STREAMS_LIMIT], UI_CHANNEL_UUID_SIZE, "%s", id);
}

static int was_removed(const char *id) {
  for (int i = 0; i < removed_count && i < OWN_STREAMS_LIMIT; i++) {
    if (!strcmp(removed_ids[i], id)) return 1;
  }
  return 0;
}

static char *read_file(void) {
  FILE *file = fopen(streams_path, "r");
  file_unread = !file && errno != ENOENT;
  if (!file) return NULL;
  char *text = malloc(FILE_LIMIT + 1);
  const size_t used = text ? fread(text, 1, FILE_LIMIT + 1, file) : 0;
  file_unread = !text || ferror(file);
  fclose(file);
  if (!file_unread) {
    text[used <= FILE_LIMIT ? used : 0] = 0;
    return text;
  }
  free(text);
  return NULL;
}

static int read_stream(const cJSON *item, struct own_stream *out) {
  memset(out, 0, sizeof *out);
  const char *id = text_in(item, "id");
  const char *address = text_in(item, "address");
  const cJSON *radio = cJSON_GetObjectItemCaseSensitive(item, "radio");
  own_stream_fold_text(text_in(item, "name"), out->name, sizeof out->name);
  if (!own_stream_id_good(id) || !own_stream_address_good(address) || !out->name[0] ||
    !cJSON_IsBool(radio)) return -1;
  snprintf(out->id, sizeof out->id, "%s", id);
  snprintf(out->address, sizeof out->address, "%s", address);
  out->radio = cJSON_IsTrue(radio);
  out->checked_at = moment_in(item, "checked_at");
  out->silent_since = moment_in(item, "silent_since");
  out->logo = moment_in(item, "logo");
  out->health = out->silent_since ? OWN_STREAM_SILENT
    : out->checked_at ? OWN_STREAM_PLAYS : OWN_STREAM_UNCHECKED;
  own_stream_fold_text(text_in(item, "refusal"), out->refusal, sizeof out->refusal);
  own_stream_fold_text(text_in(item, "codec"), out->codec, sizeof out->codec);
  return 0;
}

static const char *text_in(const cJSON *item, const char *name) {
  const cJSON *value = cJSON_GetObjectItemCaseSensitive(item, name);
  return cJSON_IsString(value) ? value->valuestring : "";
}

static int64_t moment_in(const cJSON *item, const char *name) {
  const cJSON *value = cJSON_GetObjectItemCaseSensitive(item, name);
  const int usable = cJSON_IsNumber(value) && value->valuedouble > 0 && value->valuedouble < 1e11;
  return usable ? (int64_t)value->valuedouble : 0;
}

static enum own_streams_answer check_wish(const struct own_stream_wish *wish,
  struct own_stream *out) {
  memset(out, 0, sizeof *out);
  if (own_stream_address_long(wish->address)) return OWN_STREAMS_LONG_ADDRESS;
  if (!own_stream_address_good(wish->address)) return OWN_STREAMS_BAD_ADDRESS;
  own_stream_fold_text(wish->name, out->name, sizeof out->name);
  if (!out->name[0]) return OWN_STREAMS_BAD_NAME;
  snprintf(out->address, sizeof out->address, "%s", wish->address);
  out->radio = wish->radio != 0;
  return make_id(out->id, sizeof out->id) ? OWN_STREAMS_NOT_SAVED : OWN_STREAMS_OK;
}

static enum own_streams_answer insert(const struct own_stream *stream) {
  if (stream_count == OWN_STREAMS_LIMIT || rows_left <= 0) return OWN_STREAMS_FULL;
  rows_left--;
  streams[stream_count++] = *stream;
  return OWN_STREAMS_OK;
}

static int find(const char *id) {
  for (int i = 0; i < stream_count; i++) if (!strcmp(streams[i].id, id)) return i;
  return -1;
}

static int find_address(const char *address) {
  for (int i = 0; i < stream_count; i++) if (same_address(streams[i].address, address)) return i;
  return -1;
}

static int same_address(const char *one, const char *other) {
  const size_t length = strcspn(one, "#");
  const size_t host_end = own_stream_host_end(one);
  return length == strcspn(other, "#") && host_end == own_stream_host_end(other) &&
    !strncasecmp(one, other, host_end) &&
    !strncmp(one + host_end, other + host_end, length - host_end);
}

static int next_number(int from, const struct ui_channel *channels, int count) {
  for (int i = 0; i < count; i++) {
    if (channels[i].number != from) continue;
    from++;
    i = -1;
  }
  return from;
}

static struct ui_channel channel_of(const struct own_stream *stream) {
  struct ui_channel channel;
  memset(&channel, 0, sizeof channel);
  channel.number = stream->number;
  channel.radio = stream->radio;
  snprintf(channel.name, sizeof channel.name, "%s", stream->name);
  snprintf(channel.uuid, sizeof channel.uuid, "%s", stream->id);
  return channel;
}

static void drop_at(int at) {
  if (at < 0) return;
  stream_count--;
  rows_left++;
  memmove(&streams[at], &streams[at + 1], sizeof streams[0] * (size_t)(stream_count - at));
}

static int make_id(char *out, size_t size) {
  unsigned char bytes[RANDOM_BYTES];
  const int file = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
  if (file < 0) return -1;
  const ssize_t got = read(file, bytes, sizeof bytes);
  close(file);
  if (got != (ssize_t)sizeof bytes) return -1;
  size_t used = (size_t)snprintf(out, size, "%s", OWN_STREAM_ID_PREFIX);
  for (size_t i = 0; i < sizeof bytes; i++) {
    used += (size_t)snprintf(out + used, size - used, "%02x", bytes[i]);
  }
  return 0;
}

static int save(void) {
  if (file_unread) {
    if (keep_damaged_file()) return -1;
    file_unread = 0;
    list_damaged = 1;
  }
  cJSON *json = cJSON_CreateObject();
  cJSON *list = cJSON_AddArrayToObject(json, "streams");
  for (int i = 0; i < stream_count; i++) {
    if (!streams[i].trial) cJSON_AddItemToArray(list, stream_json(&streams[i]));
  }
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = text ? durable_file_open(streams_path, temporary, sizeof temporary) : NULL;
  if (file) fprintf(file, "%s\n", text);
  free(text);
  if (!file || durable_file_commit(file, temporary, streams_path)) return -1;
  list_known = 1;
  return 0;
}

static cJSON *stream_json(const struct own_stream *stream) {
  cJSON *item = cJSON_CreateObject();
  cJSON_AddStringToObject(item, "id", stream->id);
  cJSON_AddStringToObject(item, "name", stream->name);
  cJSON_AddStringToObject(item, "address", stream->address);
  cJSON_AddBoolToObject(item, "radio", stream->radio);
  cJSON_AddNumberToObject(item, "checked_at", (double)stream->checked_at);
  cJSON_AddNumberToObject(item, "silent_since", (double)stream->silent_since);
  cJSON_AddNumberToObject(item, "logo", (double)stream->logo);
  cJSON_AddStringToObject(item, "refusal", stream->refusal);
  cJSON_AddStringToObject(item, "codec", stream->codec);
  return item;
}

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hidden_channels.h"
#include "own_stream_rules.h"

#define LINE_SIZE 512

struct hidden_entry {
  char uuid[UI_CHANNEL_UUID_SIZE];
  int number;
  char name[UI_TEXT];
};

static pthread_mutex_t hidden_lock = PTHREAD_MUTEX_INITIALIZER;
static const char *hidden_path;
static struct hidden_entry entries[HIDDEN_CHANNELS_LIMIT];
static int entry_count;
static char matched_uuids[HIDDEN_CHANNELS_LIMIT][UI_CHANNEL_UUID_SIZE];
static int matched_count;

static struct ui_channel named_channel(const char *uuid, int number, const char *name);
static int parse_line(char *line, struct hidden_entry *out);
static int mark_hidden(struct ui_channel *channels, int count);
static int entry_matches(const struct hidden_entry *entry, const struct ui_channel *channel);
static int entry_is_current(const struct hidden_entry *entry, const struct ui_channel *channel);
static int find_entry(const struct ui_channel *channel);
static int find_channel(const struct ui_channel *channels, int count, const char *uuid);
static int shown_count(const struct ui_channel *channels, int count);
static void forget_matching(const struct ui_channel *channel);
static void copy_channel(struct hidden_entry *entry, const struct ui_channel *channel);
static void copy_clean(char *out, size_t size, const char *text);
static int save(void);

void hidden_channels_load(const char *path) {
  pthread_mutex_lock(&hidden_lock);
  hidden_path = path;
  entry_count = 0;
  matched_count = 0;
  FILE *file = fopen(path, "r");
  char line[LINE_SIZE];
  while (file && entry_count < HIDDEN_CHANNELS_LIMIT && fgets(line, sizeof line, file)) {
    if (parse_line(line, &entries[entry_count])) entry_count++;
  }
  if (file) fclose(file);
  pthread_mutex_unlock(&hidden_lock);
}

int hidden_channels_apply(struct ui_channel *channels, int count) {
  pthread_mutex_lock(&hidden_lock);
  const int hidden = mark_hidden(channels, count);
  pthread_mutex_unlock(&hidden_lock);
  return hidden;
}

void hidden_channels_forget_streams(int (*gone)(const char *id)) {
  pthread_mutex_lock(&hidden_lock);
  int kept = 0;
  for (int i = 0; i < entry_count; i++) {
    const int lost = own_stream_is_id(entries[i].uuid) && gone(entries[i].uuid);
    if (!lost) entries[kept++] = entries[i];
  }
  const int changed = kept != entry_count;
  entry_count = kept;
  if (changed) save();
  pthread_mutex_unlock(&hidden_lock);
}

enum hidden_channels_result hidden_channels_set(struct ui_channel *channels, int count,
  const char *uuid, int hidden) {
  const int at = find_channel(channels, count, uuid);
  if (at < 0) return HIDDEN_CHANNELS_NOT_FOUND;
  pthread_mutex_lock(&hidden_lock);
  mark_hidden(channels, count);
  enum hidden_channels_result result = HIDDEN_CHANNELS_OK;
  const int changing = hidden != channels[at].hidden;
  if (changing && hidden && shown_count(channels, count) <= 1) {
    result = HIDDEN_CHANNELS_LAST_SHOWN;
  } else if (changing && hidden) {
    if (entry_count < HIDDEN_CHANNELS_LIMIT) copy_channel(&entries[entry_count++], &channels[at]);
  } else if (changing) {
    forget_matching(&channels[at]);
  }
  if (result == HIDDEN_CHANNELS_OK && changing && save()) result = HIDDEN_CHANNELS_SAVE_FAILED;
  mark_hidden(channels, count);
  pthread_mutex_unlock(&hidden_lock);
  return result;
}

int hidden_channels_has(const char *uuid, int number, const char *name) {
  const struct ui_channel channel = named_channel(uuid, number, name);
  pthread_mutex_lock(&hidden_lock);
  const int found = find_entry(&channel) >= 0;
  pthread_mutex_unlock(&hidden_lock);
  return found;
}

int hidden_channels_keep(const char *uuid, int number, const char *name) {
  const struct ui_channel channel = named_channel(uuid, number, name);
  pthread_mutex_lock(&hidden_lock);
  int at = 0;
  while (at < entry_count && strcmp(entries[at].uuid, uuid)) at++;
  const int full = at == HIDDEN_CHANNELS_LIMIT;
  int failed = full;
  if (!full && (at == entry_count || !entry_is_current(&entries[at], &channel))) {
    copy_channel(&entries[at], &channel);
    if (at == entry_count) entry_count++;
    failed = save() != 0;
  }
  pthread_mutex_unlock(&hidden_lock);
  return failed;
}

int hidden_channels_describe_json(char *out, size_t size) {
  pthread_mutex_lock(&hidden_lock);
  size_t used = (size_t)snprintf(out, size, "{\"channels\":[");
  for (int i = 0; i < matched_count && used < size; i++) {
    used += (size_t)snprintf(out + used, size - used, "%s\"%s\"", i ? "," : "", matched_uuids[i]);
  }
  if (used < size) used += (size_t)snprintf(out + used, size - used, "]}\n");
  pthread_mutex_unlock(&hidden_lock);
  return used < size;
}

static struct ui_channel named_channel(const char *uuid, int number, const char *name) {
  struct ui_channel channel = {.number = number};
  snprintf(channel.uuid, sizeof channel.uuid, "%s", uuid);
  snprintf(channel.name, sizeof channel.name, "%s", name);
  return channel;
}

static int parse_line(char *line, struct hidden_entry *out) {
  line[strcspn(line, "\r\n")] = 0;
  char *number = strchr(line, '\t');
  if (!number) return 0;
  *number++ = 0;
  char *name = strchr(number, '\t');
  if (!name) return 0;
  *name++ = 0;
  char *end;
  const long parsed = strtol(number, &end, 10);
  if (end == number || *end || parsed < 0 || !*name) return 0;
  if (strlen(line) >= sizeof out->uuid) return 0;
  snprintf(out->uuid, sizeof out->uuid, "%s", line);
  out->number = (int)parsed;
  copy_clean(out->name, sizeof out->name, name);
  return 1;
}

static int mark_hidden(struct ui_channel *channels, int count) {
  int hidden = 0;
  int refreshed = 0;
  matched_count = 0;
  for (int i = 0; i < count; i++) {
    const int at = find_entry(&channels[i]);
    channels[i].hidden = at >= 0;
    if (at < 0) continue;
    hidden++;
    if (matched_count < HIDDEN_CHANNELS_LIMIT) {
      snprintf(matched_uuids[matched_count++], sizeof matched_uuids[0], "%s", channels[i].uuid);
    }
    if (!channels[i].uuid[0] || entry_is_current(&entries[at], &channels[i])) continue;
    copy_channel(&entries[at], &channels[i]);
    refreshed = 1;
  }
  if (refreshed) save();
  return hidden;
}

static int entry_matches(const struct hidden_entry *entry, const struct ui_channel *channel) {
  if (entry->uuid[0] && channel->uuid[0] && !strcmp(entry->uuid, channel->uuid)) return 1;
  if (own_stream_is_id(entry->uuid) || own_stream_is_id(channel->uuid)) return 0;
  return entry->number == channel->number && !strcmp(entry->name, channel->name);
}

static int entry_is_current(const struct hidden_entry *entry, const struct ui_channel *channel) {
  return !strcmp(entry->uuid, channel->uuid) && entry->number == channel->number &&
    !strcmp(entry->name, channel->name);
}

static int find_entry(const struct ui_channel *channel) {
  for (int i = 0; i < entry_count; i++) {
    if (entries[i].uuid[0] && !strcmp(entries[i].uuid, channel->uuid)) return i;
  }
  for (int i = 0; i < entry_count; i++) {
    if (entry_matches(&entries[i], channel)) return i;
  }
  return -1;
}

static int find_channel(const struct ui_channel *channels, int count, const char *uuid) {
  for (int i = 0; i < count; i++) if (!strcmp(channels[i].uuid, uuid)) return i;
  return -1;
}

static int shown_count(const struct ui_channel *channels, int count) {
  int shown = 0;
  for (int i = 0; i < count; i++) shown += !channels[i].hidden;
  return shown;
}

static void forget_matching(const struct ui_channel *channel) {
  int kept = 0;
  for (int i = 0; i < entry_count; i++) {
    if (!entry_matches(&entries[i], channel)) entries[kept++] = entries[i];
  }
  entry_count = kept;
}

static void copy_channel(struct hidden_entry *entry, const struct ui_channel *channel) {
  snprintf(entry->uuid, sizeof entry->uuid, "%s", channel->uuid);
  entry->number = channel->number;
  copy_clean(entry->name, sizeof entry->name, channel->name);
}

static void copy_clean(char *out, size_t size, const char *text) {
  snprintf(out, size, "%s", text);
  for (char *at = out; *at; at++) if (*at == '\t' || *at == '\n' || *at == '\r') *at = ' ';
}

static int save(void) {
  if (!hidden_path) return 0;
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", hidden_path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  int printed = 1;
  for (int i = 0; i < entry_count; i++) {
    printed &= fprintf(file, "%s\t%d\t%s\n", entries[i].uuid, entries[i].number,
      entries[i].name) > 0;
  }
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(temporary, hidden_path)) return 0;
  unlink(temporary);
  return 2;
}

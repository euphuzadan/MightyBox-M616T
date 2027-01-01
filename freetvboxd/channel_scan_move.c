#include <stdio.h>
#include <string.h>
#include "channel_heights.h"
#include "channel_scan_move.h"
#include "tvh.h"
#include "tvh_node.h"

#define MOVE_LIMIT 128
#define CHANNELS_PATH "/api/channel/grid?all=1&limit=2000"
#define SERVICES_PATH "/api/mpegts/service/grid?limit=2000"
#define SAVE_PATH "/api/idnode/save"
#define DATA_DIRECTORY "/tmp/sda1/freetvbox"
#define HIDDEN_FILE DATA_DIRECTORY "/hidden-channels.txt"
#define LINE_SIZE 1024
#define NAME_SIZE 256

struct move {
  char channel[40];
  char from[40];
  char to[40];
  char to_name[NAME_SIZE];
  double to_number;
};

static struct move moves[MOVE_LIMIT];
static const char *const booking_grids[] = {
  "/api/dvr/autorec/grid?limit=2000", "/api/dvr/timerec/grid?limit=2000",
  "/api/dvr/entry/grid_upcoming?limit=2000", "/api/dvr/entry/grid_finished?limit=2000",
};
static const char *const personal_files[] = {
  DATA_DIRECTORY "/favourites.txt", DATA_DIRECTORY "/kids-menu", DATA_DIRECTORY "/parental",
  DATA_DIRECTORY "/reminders.txt", DATA_DIRECTORY "/remote-buttons",
  DATA_DIRECTORY "/stopped-episodes.txt",
};

static struct channel_scan_service facts_of(const cJSON *service);
static int plan_moves(const char *from_mux, const char *to_mux);
static int plan_service(const cJSON *old, const cJSON *twin, int count);
static const cJSON *twin_of(const cJSON *services, const cJSON *old, const char *to_mux);
static int usable(const cJSON *service);
static void add_new_services(const cJSON *before, cJSON *channels, int count);
static void drop_old_services(const cJSON *before, cJSON *channels, int count);
static void keep_name_and_number(const cJSON *before, const cJSON *after, const char *uuid);
static int count_moved(const cJSON *channels, int count);
static int has_moved(const cJSON *channels, const struct move *move);
static void drop_twin_channels(cJSON *channels, int count);
static cJSON *twin_channel(cJSON *channels, const cJSON *moving, const struct move *move);
static int is_twin(const cJSON *moving, const cJSON *other, const struct move *move);
static int has_only_copies(const cJSON *channel, const struct move *move);
static cJSON *spare_of(cJSON *moving, cJSON *twin);
static int in_use(const char *channel);
static int booked(const char *channel);
static int hidden(const cJSON *channel);
static int file_has(const char *path, const char *text);
static int delete_channel(const cJSON *channel);
static cJSON *find_channel(const cJSON *channels, const char *uuid);
static int service_at(const cJSON *channel, const char *service);
static int save_services(const cJSON *before, const cJSON *channel, const struct move *move);
static void pin_name_and_number(cJSON *node, const cJSON *channel, const struct move *move);
static const cJSON *entries_of(const cJSON *grid);

int channel_scan_move(const char *from_mux, const char *to_mux) {
  const int count = plan_moves(from_mux, to_mux);
  if (count <= 0) return count;
  cJSON *before = tvh_get_json(CHANNELS_PATH);
  if (!before) return -1;
  cJSON *working = cJSON_Duplicate(before, 1);
  add_new_services(before, working, count);
  cJSON_Delete(working);
  cJSON *linked = tvh_get_json(CHANNELS_PATH);
  drop_twin_channels(linked, count);
  drop_old_services(before, linked, count);
  cJSON_Delete(linked);
  cJSON *after = tvh_get_json(CHANNELS_PATH);
  for (int i = 0; i < count; i++) keep_name_and_number(before, after, moves[i].channel);
  const int moved = after ? count_moved(after, count) : -1;
  cJSON_Delete(before);
  cJSON_Delete(after);
  return moved;
}

enum channel_scan_pairing channel_scan_pair_listed(const cJSON *old, const cJSON *service) {
  const struct channel_scan_service one = facts_of(old);
  const struct channel_scan_service other = facts_of(service);
  return channel_scan_pair(&one, &other);
}

static struct channel_scan_service facts_of(const cJSON *service) {
  return (struct channel_scan_service){
    .sid = (int)tvh_number(service, "sid"), .number = (int)tvh_number(service, "lcn"),
    .name = tvh_string(service, "svcname"),
  };
}

static int plan_moves(const char *from_mux, const char *to_mux) {
  cJSON *services = tvh_get_json(SERVICES_PATH);
  if (!services) return -1;
  int count = 0;
  const cJSON *old;
  cJSON_ArrayForEach(old, entries_of(services)) {
    if (strcmp(tvh_string(old, "multiplex_uuid"), from_mux)) continue;
    const cJSON *twin = twin_of(services, old, to_mux);
    if (twin) count = plan_service(old, twin, count);
  }
  cJSON_Delete(services);
  return count;
}

static int plan_service(const cJSON *old, const cJSON *twin, int count) {
  const cJSON *channel;
  cJSON_ArrayForEach(channel, cJSON_GetObjectItem(old, "channel")) {
    if (count == MOVE_LIMIT || !cJSON_IsString(channel)) break;
    struct move *move = &moves[count++];
    snprintf(move->channel, sizeof move->channel, "%s", channel->valuestring);
    snprintf(move->from, sizeof move->from, "%s", tvh_string(old, "uuid"));
    snprintf(move->to, sizeof move->to, "%s", tvh_string(twin, "uuid"));
    snprintf(move->to_name, sizeof move->to_name, "%s", tvh_string(twin, "svcname"));
    move->to_number = tvh_number(twin, "lcn");
  }
  return count;
}

static const cJSON *twin_of(const cJSON *services, const cJSON *old, const char *to_mux) {
  const cJSON *service;
  cJSON_ArrayForEach(service, entries_of(services)) {
    if (strcmp(tvh_string(service, "multiplex_uuid"), to_mux)) continue;
    if (channel_scan_pair_listed(old, service) != CHANNEL_SCAN_SAME_SERVICE) continue;
    if (usable(service)) return service;
  }
  return NULL;
}

static int usable(const cJSON *service) {
  return !cJSON_IsFalse(cJSON_GetObjectItem(service, "enabled")) &&
    !cJSON_IsTrue(cJSON_GetObjectItem(service, "encrypted")) && tvh_string(service, "svcname")[0];
}

static void add_new_services(const cJSON *before, cJSON *channels, int count) {
  for (int i = 0; i < count; i++) {
    cJSON *channel = find_channel(channels, moves[i].channel);
    cJSON *services = cJSON_GetObjectItem(channel, "services");
    if (!cJSON_IsArray(services) || service_at(channel, moves[i].to) >= 0) continue;
    cJSON_InsertItemInArray(services, 0, cJSON_CreateString(moves[i].to));
    save_services(before, channel, &moves[i]);
  }
}

static void drop_old_services(const cJSON *before, cJSON *channels, int count) {
  for (int i = 0; i < count; i++) {
    cJSON *channel = find_channel(channels, moves[i].channel);
    const int old = service_at(channel, moves[i].from);
    if (old < 0 || service_at(channel, moves[i].to) < 0) continue;
    cJSON_DeleteItemFromArray(cJSON_GetObjectItem(channel, "services"), old);
    save_services(before, channel, &moves[i]);
  }
}

static void keep_name_and_number(const cJSON *before, const cJSON *after, const char *uuid) {
  const cJSON *old = find_channel(before, uuid);
  const cJSON *now = find_channel(after, uuid);
  if (!old || !now) return;
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  static const char *const fields[] = {"name", "number"};
  int changed = 0;
  for (int i = 0; i < 2; i++) {
    const cJSON *kept = cJSON_GetObjectItem(old, fields[i]);
    if (!kept || cJSON_Compare(kept, cJSON_GetObjectItem(now, fields[i]), 1)) continue;
    cJSON_AddItemToObject(node, fields[i], cJSON_Duplicate(kept, 1));
    changed = 1;
  }
  if (changed) tvh_post_node(SAVE_PATH, "node", node);
  cJSON_Delete(node);
}

static int count_moved(const cJSON *channels, int count) {
  int moved = 0;
  for (int i = 0; i < count; i++) {
    if (!has_moved(channels, &moves[i])) continue;
    channel_heights_note(moves[i].to, channel_heights_of(moves[i].from));
    moved++;
  }
  return moved;
}

static int has_moved(const cJSON *channels, const struct move *move) {
  const cJSON *channel = find_channel(channels, move->channel);
  return !channel || (service_at(channel, move->to) >= 0 && service_at(channel, move->from) < 0);
}

static void drop_twin_channels(cJSON *channels, int count) {
  for (int i = 0; i < count; i++) {
    cJSON *moving = find_channel(channels, moves[i].channel);
    cJSON *twin = moving ? twin_channel(channels, moving, &moves[i]) : NULL;
    cJSON *spare = twin ? spare_of(moving, twin) : NULL;
    if (!spare || delete_channel(spare)) continue;
    cJSON_Delete(cJSON_DetachItemViaPointer(cJSON_GetObjectItem(channels, "entries"), spare));
  }
}

static cJSON *twin_channel(cJSON *channels, const cJSON *moving, const struct move *move) {
  cJSON *other;
  cJSON_ArrayForEach(other, entries_of(channels)) {
    if (other != moving && is_twin(moving, other, move)) return other;
  }
  return NULL;
}

static int is_twin(const cJSON *moving, const cJSON *other, const struct move *move) {
  if (service_at(moving, move->to) < 0 || !has_only_copies(moving, move)) return 0;
  if (service_at(other, move->to) < 0 || !has_only_copies(other, move)) return 0;
  return cJSON_Compare(cJSON_GetObjectItem(moving, "number"),
    cJSON_GetObjectItem(other, "number"), 1) ||
    !strcmp(tvh_string(moving, "name"), tvh_string(other, "name"));
}

static int has_only_copies(const cJSON *channel, const struct move *move) {
  const int copies = (service_at(channel, move->to) >= 0) + (service_at(channel, move->from) >= 0);
  return cJSON_GetArraySize(cJSON_GetObjectItem(channel, "services")) == copies;
}

static cJSON *spare_of(cJSON *moving, cJSON *twin) {
  if (hidden(moving) != hidden(twin)) {
    cJSON *unseen = hidden(moving) ? moving : twin;
    return in_use(tvh_string(unseen, "uuid")) ? NULL : unseen;
  }
  if (!in_use(tvh_string(twin, "uuid"))) return twin;
  return in_use(tvh_string(moving, "uuid")) ? NULL : moving;
}

static int in_use(const char *channel) {
  return booked(channel) || channel_scan_in_personal_file(channel);
}

static int booked(const char *channel) {
  cJSON *bookings = channel_scan_booked_channels();
  const int found = !bookings || cJSON_GetObjectItemCaseSensitive(bookings, channel);
  cJSON_Delete(bookings);
  return found;
}

cJSON *channel_scan_booked_channels(void) {
  cJSON *channels = cJSON_CreateObject();
  for (size_t i = 0; i < sizeof booking_grids / sizeof booking_grids[0]; i++) {
    cJSON *grid = tvh_get_json(booking_grids[i]);
    if (!grid) {
      cJSON_Delete(channels);
      return NULL;
    }
    const cJSON *entry;
    cJSON_ArrayForEach(entry, entries_of(grid)) {
      const char *channel = tvh_string(entry, "channel");
      if (cJSON_GetObjectItemCaseSensitive(channels, channel)) continue;
      cJSON_AddTrueToObject(channels, channel);
    }
    cJSON_Delete(grid);
  }
  return channels;
}

int channel_scan_in_personal_file(const char *channel) {
  int found = 0;
  for (size_t i = 0; i < sizeof personal_files / sizeof personal_files[0] && !found; i++) {
    found = file_has(personal_files[i], channel);
  }
  return found;
}

static int hidden(const cJSON *channel) {
  return cJSON_IsFalse(cJSON_GetObjectItem(channel, "enabled")) ||
    file_has(HIDDEN_FILE, tvh_string(channel, "uuid"));
}

static int file_has(const char *path, const char *text) {
  FILE *file = fopen(path, "r");
  char line[LINE_SIZE];
  int found = 0;
  while (file && !found && fgets(line, sizeof line, file)) found = strstr(line, text) != NULL;
  if (file) fclose(file);
  return found;
}

static int delete_channel(const cJSON *channel) {
  char form[64];
  snprintf(form, sizeof form, "uuid=%s", tvh_string(channel, "uuid"));
  const int failed = tvh_post_form("/api/idnode/delete", form);
  printf("FREETVBOXD CHANNEL SCAN TWIN UUID=%s RC=%d\n", tvh_string(channel, "uuid"), failed);
  return failed;
}

static cJSON *find_channel(const cJSON *channels, const char *uuid) {
  cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(channels)) {
    if (!strcmp(tvh_string(channel, "uuid"), uuid)) return channel;
  }
  return NULL;
}

static int service_at(const cJSON *channel, const char *service) {
  int at = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "services")) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, service)) return at;
    at++;
  }
  return -1;
}

static int save_services(const cJSON *before, const cJSON *channel, const struct move *move) {
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", tvh_string(channel, "uuid"));
  cJSON_AddItemToObject(node, "services",
    cJSON_Duplicate(cJSON_GetObjectItem(channel, "services"), 1));
  pin_name_and_number(node, find_channel(before, move->channel), move);
  const int failed = tvh_post_node(SAVE_PATH, "node", node);
  cJSON_Delete(node);
  return failed;
}

static void pin_name_and_number(cJSON *node, const cJSON *channel, const struct move *move) {
  const char *name = tvh_string(channel, "name");
  const double number = tvh_number(channel, "number");
  if (name[0] && strcmp(name, move->to_name)) cJSON_AddStringToObject(node, "name", name);
  if (number > 0 && number != move->to_number) {
    cJSON_AddItemToObject(node, "number",
      cJSON_Duplicate(cJSON_GetObjectItem(channel, "number"), 1));
  }
}

static const cJSON *entries_of(const cJSON *grid) {
  return cJSON_GetObjectItem(grid, "entries");
}

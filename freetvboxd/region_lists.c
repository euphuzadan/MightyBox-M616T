#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "folder_reader.h"
#include "region_lists.h"
#include "stamped_file.h"

#define PATH_TEXT 256
#define BOX_FILE "box-channels.cache"
#define LIST_PREFIX "channels"
#define LIST_SUFFIX ".cache"
#define BOX_CHANNEL_LIMIT 400
#define LISTED_CHANNEL_LIMIT 256
#define CHANNEL_GRID_PATH "/api/channel/grid?limit=1000&sort=number"
#define SERVICE_GRID_PATH "/api/mpegts/service/grid?limit=1000"
#define MUX_GRID_PATH "/api/mpegts/mux/grid?limit=1000"

static char directory[PATH_TEXT / 2];
static struct region_lists_hooks hooks;
static struct freeview_box_channel box[BOX_CHANNEL_LIMIT];
static int box_count;
static struct freeview_channel listed[LISTED_CHANNEL_LIMIT];
static int listed_count;
static time_t good_until;
static int incomplete;

static void load_saved_box(void);
static int read_grids(struct freeview_box_channel *out);
static void save_box(void);
static void load_region(const char *region, time_t now);
static void download_list(const char *region, const char *path);
static int read_list(const char *path);
static void remove_other_lists(const struct freeview_choice *choice);
static int is_chosen(const char *name, const struct freeview_choice *choice);
static void list_name(const char *region, char *out, size_t size);
static void path_of(const char *name, char *out, size_t size);

void region_lists_use(const char *new_directory, const struct region_lists_hooks *new_hooks) {
  snprintf(directory, sizeof directory, "%s", new_directory);
  hooks = *new_hooks;
  listed_count = 0;
  good_until = 0;
  incomplete = 0;
  load_saved_box();
}

enum region_lists_box region_lists_read_box(void) {
  static struct freeview_box_channel fresh[BOX_CHANNEL_LIMIT];
  const int count = read_grids(fresh);
  if (count < 0) return REGION_BOX_NO_ANSWER;
  const size_t size = (size_t)count * sizeof fresh[0];
  if (!count || (count == box_count && !memcmp(fresh, box, size))) return REGION_BOX_SAME;
  memcpy(box, fresh, size);
  box_count = count;
  good_until = 0;
  save_box();
  return REGION_BOX_CHANGED;
}

int region_lists_load(void) {
  const time_t now = time(NULL);
  if (listed_count && now < good_until) return 0;
  if (!box_count) return 1;
  struct freeview_choice choice;
  freeview_choose_regions(box, box_count, &choice);
  listed_count = 0;
  incomplete = 0;
  good_until = now + REGION_LISTS_KEEP_SECONDS;
  for (int i = 0; i < choice.count; i++) load_region(choice.regions[i], now);
  if (incomplete) good_until = now + REGION_LISTS_RETRY_SECONDS;
  else remove_other_lists(&choice);
  printf("FREETVBOXD REGION LISTS=%d FIRST=%s CHANNELS=%d BOX=%d INCOMPLETE=%d\n", choice.count,
    choice.regions[0], listed_count, box_count, incomplete);
  return listed_count == 0;
}

int region_lists_incomplete(void) {
  return incomplete;
}

const struct freeview_channel *region_lists_channels(int *count) {
  *count = listed_count;
  return listed;
}

const struct freeview_box_channel *region_lists_box(int *count) {
  *count = box_count;
  return box;
}

const struct freeview_box_channel *region_lists_numbered(int number, int turn) {
  return freeview_box_numbered(box, box_count, number, turn);
}

const struct freeview_channel *region_lists_listed(const struct freeview_box_channel *wanted) {
  return freeview_listed_channel(listed, listed_count, box, box_count, wanted);
}

static void load_saved_box(void) {
  char path[PATH_TEXT];
  path_of(BOX_FILE, path, sizeof path);
  size_t size = 0;
  unsigned char *data = stamped_file_read_all(path,
    STAMPED_FILE_STAMP_BYTES + (long)sizeof box, &size);
  const size_t saved = data && size > (size_t)STAMPED_FILE_STAMP_BYTES
    ? size - (size_t)STAMPED_FILE_STAMP_BYTES : 0;
  box_count = saved % sizeof box[0] ? 0 : (int)(saved / sizeof box[0]);
  if (box_count) memcpy(box, data + STAMPED_FILE_STAMP_BYTES, saved);
  free(data);
}

static int read_grids(struct freeview_box_channel *out) {
  cJSON *channels = hooks.tvheadend_get(CHANNEL_GRID_PATH);
  cJSON *services = channels ? hooks.tvheadend_get(SERVICE_GRID_PATH) : NULL;
  cJSON *muxes = services ? hooks.tvheadend_get(MUX_GRID_PATH) : NULL;
  const int count = freeview_read_box(muxes, services, channels, out, BOX_CHANNEL_LIMIT);
  cJSON_Delete(channels);
  cJSON_Delete(services);
  cJSON_Delete(muxes);
  return count;
}

static void save_box(void) {
  char path[PATH_TEXT];
  path_of(BOX_FILE, path, sizeof path);
  stamped_file_write(path, time(NULL), box, (size_t)box_count * sizeof box[0]);
}

static void load_region(const char *region, time_t now) {
  char name[PATH_TEXT / 2];
  char path[PATH_TEXT];
  list_name(region, name, sizeof name);
  path_of(name, path, sizeof path);
  int64_t saved_at = 0;
  const int fresh = !stamped_file_read_stamp(path, &saved_at) &&
    now - saved_at < REGION_LISTS_KEEP_SECONDS;
  if (fresh && !read_list(path)) {
    if (saved_at + REGION_LISTS_KEEP_SECONDS < good_until) {
      good_until = (time_t)saved_at + REGION_LISTS_KEEP_SECONDS;
    }
    return;
  }
  download_list(region, path);
  read_list(path);
}

static void download_list(const char *region, const char *path) {
  size_t size = 0;
  char *json = hooks.download(region, &size);
  if (!json) {
    incomplete = 1;
    return;
  }
  static struct freeview_channel parsed[FREEVIEW_CHANNEL_LIMIT];
  const int count = freeview_parse_channels(json, parsed, FREEVIEW_CHANNEL_LIMIT);
  if (count) {
    if (stamped_file_write(path, time(NULL), json, size)) incomplete = 1;
  } else if (size) {
    incomplete = 1;
  } else if (access(path, F_OK)) {
    stamped_file_write(path, time(NULL), "", 0);
  } else {
    stamped_file_set_stamp(path, time(NULL));
  }
  free(json);
  printf("FREETVBOXD REGION DOWNLOADED=%s CHANNELS=%d\n", region, count);
}

static int read_list(const char *path) {
  size_t size = 0;
  unsigned char *data = stamped_file_read_all(path,
    REGION_LISTS_JSON_BYTES + STAMPED_FILE_STAMP_BYTES, &size);
  if (!data || size < (size_t)STAMPED_FILE_STAMP_BYTES) {
    free(data);
    return 1;
  }
  const int none_offered = size == (size_t)STAMPED_FILE_STAMP_BYTES;
  static struct freeview_channel parsed[FREEVIEW_CHANNEL_LIMIT];
  const int count = freeview_parse_channels((const char *)data + STAMPED_FILE_STAMP_BYTES, parsed,
    FREEVIEW_CHANNEL_LIMIT);
  free(data);
  listed_count = freeview_add_channels(listed, listed_count, LISTED_CHANNEL_LIMIT, parsed, count);
  return !count && !none_offered;
}

static void remove_other_lists(const struct freeview_choice *choice) {
  struct folder_reader *handle = folder_open(directory);
  if (!handle) return;
  struct folder_entry entry;
  while (folder_next(handle, &entry) > 0) {
    const char *suffix = strstr(entry.name, LIST_SUFFIX);
    const int is_list = !strncmp(entry.name, LIST_PREFIX, strlen(LIST_PREFIX)) && suffix;
    if (!is_list || is_chosen(entry.name, choice)) continue;
    char path[PATH_TEXT * 2];
    path_of(entry.name, path, sizeof path);
    unlink(path);
  }
  folder_close(handle);
}

static int is_chosen(const char *name, const struct freeview_choice *choice) {
  for (int i = 0; i < choice->count; i++) {
    char chosen[PATH_TEXT / 2];
    list_name(choice->regions[i], chosen, sizeof chosen);
    if (!strcmp(name, chosen)) return 1;
  }
  return 0;
}

static void list_name(const char *region, char *out, size_t size) {
  snprintf(out, size, LIST_PREFIX "-%s" LIST_SUFFIX, region);
}

static void path_of(const char *name, char *out, size_t size) {
  snprintf(out, size, "%s/%s", directory, name);
}

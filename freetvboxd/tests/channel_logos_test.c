#include <dirent.h>
static char folder[] = "/tmp/freetvbox-logos-XXXXXX";
#define IMAGERY_DIRECTORY folder
#include "imagery.c"

#define SYDNEY "freetvboxd/tests/fixtures/freeview/region_nsw_sydney.json"
#define SYDNEY_LIST "channels-region_nsw_sydney.cache"
#define JSON_LIMIT (256 * 1024)

static struct freeview_channel sydney[FREEVIEW_CHANNEL_LIMIT];
static int sydney_count;
static int tvheadend_answers;
static int logos_on_screen;
static int times_shown;
static int failures;

static void test_first_start_after_the_update(void);
static void test_next_start_shows_logos_at_once(void);
static void test_logos_stay_without_a_region_list(void);
static void save_region_list(void);
static void save_logos(void);
static void start_again(void);
static void refresh_and_show(void);
static void remove_folder(void);
static void expect(int condition, const char *what);

int main(void) {
  if (!mkdtemp(folder)) return 1;
  logos_wanted = 1;
  save_region_list();
  save_logos();
  test_first_start_after_the_update();
  test_next_start_shows_logos_at_once();
  test_logos_stay_without_a_region_list();
  remove_folder();
  printf("channel logos: %s\n", failures ? "FAILED" : "all passed");
  return failures != 0;
}

static void test_first_start_after_the_update(void) {
  start_again();
  refresh_and_show();
  expect(!times_shown, "nothing is published while the channels of the box are unknown");
  tvheadend_answers = 1;
  read_box();
  refresh_and_show();
  expect(logos_on_screen > 20, "the logos come when TVHeadend answers");
}

static void test_next_start_shows_logos_at_once(void) {
  const int before = logos_on_screen;
  tvheadend_answers = 0;
  logos_on_screen = 0;
  start_again();
  refresh_and_show();
  expect(logos_on_screen == before, "the saved logos show before TVHeadend answers");
}

static void test_logos_stay_without_a_region_list(void) {
  const int before = logos_on_screen;
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", folder, SYDNEY_LIST);
  unlink(path);
  start_again();
  refresh_and_show();
  expect(before && logos_on_screen == before, "the logos stay while the region list is missing");
}

static void save_region_list(void) {
  size_t size = 0;
  char *json = (char *)stamped_file_read_all(SYDNEY, JSON_LIMIT, &size);
  if (!json) exit(1);
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", folder, SYDNEY_LIST);
  stamped_file_write(path, time(NULL), json, size);
  sydney_count = freeview_parse_channels(json, sydney, FREEVIEW_CHANNEL_LIMIT);
  free(json);
}

static void save_logos(void) {
  static uint32_t pixels[LOGO_PIXELS_MAX];
  for (int i = 0; i < sydney_count; i++) {
    char path[PATH_TEXT];
    cache_path("logo", sydney[i].logo_url, path, sizeof path);
    stamped_file_write(path, time(NULL), pixels, LOGO_BYTES);
  }
}

static void start_again(void) {
  static const struct region_lists_hooks hooks = {tvh_get_json, download_region_list};
  region_lists_use(folder, &hooks);
}

static void refresh_and_show(void) {
  refresh_logos();
  imagery_apply();
}

cJSON *tvh_get_json(const char *path) {
  if (!tvheadend_answers) return NULL;
  cJSON *grid = cJSON_CreateObject();
  cJSON *entries = cJSON_AddArrayToObject(grid, "entries");
  for (int i = 0; i < sydney_count; i++) {
    unsigned onid = 0, tsid = 0, sid = 0;
    sscanf(sydney[i].triplet, "%x:%x:%x", &onid, &tsid, &sid);
    char uuid[16];
    snprintf(uuid, sizeof uuid, "id-%d", i);
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "uuid", uuid);
    cJSON_AddStringToObject(entry, "multiplex_uuid", uuid);
    if (strstr(path, "/channel/")) {
      cJSON_AddNumberToObject(entry, "number", sydney[i].lcn);
      cJSON_AddItemToArray(cJSON_AddArrayToObject(entry, "services"), cJSON_CreateString(uuid));
    }
    cJSON_AddNumberToObject(entry, "onid", onid);
    cJSON_AddNumberToObject(entry, "tsid", tsid);
    cJSON_AddNumberToObject(entry, "sid", sid);
    cJSON_AddItemToArray(entries, entry);
  }
  return grid;
}

void ui_set_channel_logos(const struct ui_channel_logo *logos, int count) {
  (void)logos;
  logos_on_screen = count;
  times_shown++;
}

void ui_set_programme_details(const struct ui_programme_details *details) {
  (void)details;
}

void ui_kids_pictures_changed(void) {
}

static void remove_folder(void) {
  DIR *handle = opendir(folder);
  if (!handle) return;
  struct dirent *entry;
  while ((entry = readdir(handle))) {
    char path[PATH_TEXT * 2];
    snprintf(path, sizeof path, "%s/%s", folder, entry->d_name);
    if (entry->d_name[0] != '.') unlink(path);
  }
  closedir(handle);
  rmdir(folder);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

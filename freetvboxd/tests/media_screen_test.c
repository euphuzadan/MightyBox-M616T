#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "media_home.h"
#include "media_picture.h"
#include "media_progress.h"
#include "media_screen.h"
#include "media_session.h"
#include "ui.h"
#include "ui_media_rules.h"

#define WAIT_STEPS 1000
#define WAIT_STEP_US 10000

static int failures;
static struct ui_media_handlers screen;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static volatile int stick_in = 1;
static volatile int device_present = 1;
static volatile int searching;
static volatile int searches;
static volatile int open_calls;
static volatile unsigned closed_session;
static enum media_answer open_answer = MEDIA_OK;
static int file_plays = 1;
static int allowed_seen = -1;
static unsigned sessions;
static char opened_path[MEDIA_PATH_LIMIT];
static unsigned play_requests;
static unsigned played_session;
static unsigned played_from_ms;
static int stops;
static int media_expected;
static unsigned hook_request;
static int place_total;
static int list_count;
static unsigned list_request;
static char list_names[8][64];
static enum ui_media_answer list_answer;
static int details_children = -5;
static char details_artist[64];
static int picture_width;
static int ended_calls;
static enum ui_media_end ended_as;
static char ended_refusal[32];
static int progress_position = -1;
static char message[128];
static char left_out[64];

static void expect(int passed, const char *check) {
  if (passed) return;
  printf("FAIL %s\n", check);
  failures++;
}

static int64_t clock_ms = 100000;
int64_t monotonic_ms(void) { return __sync_add_and_fetch(&clock_ms, 5); }

struct media_place_sources media_places_of_box(void) {
  struct media_place_sources sources;
  memset(&sources, 0, sizeof sources);
  return sources;
}

int media_places_read(const struct media_place_sources *sources, struct media_place *out,
  int limit) {
  (void)sources;
  (void)limit;
  memset(out, 0, sizeof *out);
  if (!stick_in) return 0;
  snprintf(out->id, sizeof out->id, "usb-sdb1");
  out->readable = 1;
  return 1;
}

static void add(struct media_listing *listing, const char *name, enum media_kind kind) {
  struct media_entry *entry = &listing->entries[listing->count++];
  memset(entry, 0, sizeof *entry);
  entry->name = strdup(name);
  entry->kind = kind;
  entry->children = -1;
}

enum media_answer media_place_list(const struct media_place_sources *sources, const char *id,
  const char *folder, enum media_order order, struct media_listing *listing) {
  (void)sources;
  (void)order;
  memset(listing, 0, sizeof *listing);
  if (!strcmp(id, "gone")) return MEDIA_GONE;
  listing->entries = calloc(8, sizeof *listing->entries);
  if (!strcmp(folder, "")) {
    add(listing, "Music", MEDIA_FOLDER);
    add(listing, "Beach.day.mp4", MEDIA_VIDEO);
  }
  if (!strcmp(folder, "Music")) {
    add(listing, "Album", MEDIA_FOLDER);
    add(listing, "Loose.mp3", MEDIA_MUSIC);
  }
  if (!strcmp(folder, "Music/Album")) {
    add(listing, "One.mp3", MEDIA_MUSIC);
    add(listing, "Two.mp3", MEDIA_MUSIC);
  }
  return MEDIA_OK;
}

void media_listing_free(struct media_listing *listing) {
  for (int i = 0; i < listing->count; i++) free(listing->entries[i].name);
  free(listing->entries);
  memset(listing, 0, sizeof *listing);
}

int media_place_is_home(const char *id) { return !strncmp(id, "dlna-", 5); }
int media_place_present(const struct media_place_sources *sources, const char *id) {
  (void)sources;
  return media_place_is_home(id) ? device_present : stick_in;
}
void media_home_search(void) { searches++; }
int media_home_searching(void) { return searching; }
int media_home_forget(const char *id) { (void)id; return 0; }
void media_home_leave_out(const char *host) { snprintf(left_out, sizeof left_out, "%s", host); }
void media_shown_name(const char *name, char *out, size_t size) { snprintf(out, size, "%s", name); }

int media_progress_find(int64_t bytes, const char *name, struct media_progress *out) {
  (void)bytes;
  (void)name;
  memset(out, 0, sizeof *out);
  return 0;
}

enum media_answer media_session_facts(const char *place, const char *path,
  struct media_facts *facts, int64_t *bytes) {
  (void)place;
  (void)path;
  (void)bytes;
  memset(facts, 0, sizeof *facts);
  facts->plays = 1;
  facts->length_ms = 245000;
  snprintf(facts->artist, sizeof facts->artist, "The Salt Flats");
  return MEDIA_OK;
}

enum media_answer media_session_open(const char *place, const char *path, int video_allowed,
  unsigned *id, struct media_facts *facts) {
  (void)place;
  open_calls++;
  pthread_mutex_lock(&gate);
  allowed_seen = video_allowed;
  snprintf(opened_path, sizeof opened_path, "%s", path);
  memset(facts, 0, sizeof *facts);
  facts->plays = file_plays;
  snprintf(facts->refusal, sizeof facts->refusal, "%s", file_plays ? "" : "video_codec");
  *id = open_answer == MEDIA_OK && file_plays ? ++sessions : 0;
  const enum media_answer answer = open_answer;
  pthread_mutex_unlock(&gate);
  return answer;
}

int media_session_read(unsigned id, struct media_session_view *view) {
  memset(view, 0, sizeof *view);
  snprintf(view->place, sizeof view->place, "%s", id % 2 ? "usb-sdb1" : "dlna-1");
  return 0;
}
void media_session_close(unsigned id) { closed_session = id; }

enum media_answer media_picture_read(const char *place, const char *path, int width, int height,
  struct picture *out) {
  (void)place;
  (void)path;
  *out = (struct picture){width, height, calloc((size_t)width * (size_t)height, 4)};
  return MEDIA_OK;
}
void picture_free(struct picture *picture) { free(picture->pixels); }
void picture_cover(const struct picture *source, uint32_t *out, int width, int height) {
  (void)source;
  memset(out, 0, (size_t)width * (size_t)height * 4);
}

unsigned player_play_media(unsigned session, unsigned start_ms) {
  played_session = session;
  played_from_ms = start_ms;
  return ++play_requests;
}
void player_expect_media(int expected) { media_expected = expected; }
unsigned player_stop(void) { stops++; return ++play_requests; }

void ui_set_media_handlers(const struct ui_media_handlers *handlers) { screen = *handlers; }
void ui_media_set_places(const struct ui_media_place *places, int count, int scanning) {
  (void)places;
  (void)scanning;
  place_total = count;
}
void ui_media_set_list(unsigned request, const struct ui_media_list *list) {
  list_request = request;
  list_answer = list->answer;
  list_count = list->count;
  for (int i = 0; i < list->count && i < 8; i++) {
    snprintf(list_names[i], sizeof list_names[i], "%s|%s", list->items[i].name,
      list->items[i].title);
  }
}
void ui_media_set_details(unsigned request, int index, const struct ui_media_details *details) {
  (void)request;
  (void)index;
  details_children = details->children;
  snprintf(details_artist, sizeof details_artist, "%s", details->artist);
}
void ui_media_set_picture(const struct ui_media_picture *picture) {
  picture_width = picture->width;
  free(picture->pixels);
}
void ui_media_set_facts(const struct ui_media_facts *facts) { (void)facts; }
void ui_media_set_progress(int position_seconds, int length_seconds) {
  (void)length_seconds;
  progress_position = position_seconds;
}
void ui_media_ended(enum ui_media_end end, const char *refusal) {
  ended_calls++;
  ended_as = end;
  snprintf(ended_refusal, sizeof ended_refusal, "%s", refusal);
}
void ui_show_message_for(const char *text, int milliseconds) {
  (void)milliseconds;
  snprintf(message, sizeof message, "%s", text);
}

static void note_request(unsigned request) { hook_request = request; }
static int kids_open;
static int refused(void) { return kids_open; }
static int never(void) { return 0; }
static void own_address(char *out, size_t size) { snprintf(out, size, "192.168.1.50"); }

#define EVENTUALLY(condition, check) do { \
  for (int step = 0; step < WAIT_STEPS && !(condition); step++) { \
    media_screen_apply(); \
    usleep(WAIT_STEP_US); \
  } \
  expect(condition, check); \
} while (0)

static void play(const char *place, const char *path) {
  struct ui_media_play file = {.kind = UI_MEDIA_KIND_VIDEO, .from_seconds = 12, .video_allowed = 1};
  snprintf(file.place, sizeof file.place, "%s", place);
  snprintf(file.path, sizeof file.path, "%s", path);
  screen.play(&file);
}

static void check_lists(void) {
  EVENTUALLY(place_total == 1, "the places arrive");
  screen.list(7, "usb-sdb1", "", UI_MEDIA_BY_NAME, 0);
  EVENTUALLY(list_request == 7, "a list arrives");
  expect(list_count == 2 && !strcmp(list_names[1], "Beach.day.mp4|Beach.day"),
    "a title has no file ending");
  screen.list(8, "usb-sdb1", "Music", UI_MEDIA_BY_NAME, 1);
  EVENTUALLY(list_request == 8, "a deep list arrives");
  expect(list_count == 3 && !strcmp(list_names[0], "Loose.mp3|Loose") &&
    !strcmp(list_names[2], "Album/Two.mp3|Two"), "a deep list keeps the path of each file");
  screen.list(9, "gone", "", UI_MEDIA_BY_NAME, 1);
  EVENTUALLY(list_request == 9, "a failed list arrives");
  expect(list_answer == UI_MEDIA_ANSWER_PLACE_GONE, "a missing place is told");
  screen.details(1, 0, "usb-sdb1", "Music", UI_MEDIA_KIND_FOLDER, "Music", 0);
  EVENTUALLY(details_children == 2, "a folder is counted");
  screen.details(1, 0, "usb-sdb1", "Music/Loose.mp3", UI_MEDIA_KIND_MUSIC, "Loose.mp3", 5);
  EVENTUALLY(!strcmp(details_artist, "The Salt Flats"), "a track has its artist");
  screen.picture(3, "usb-sdb1", "a.jpg", 170, 128, 1);
  EVENTUALLY(picture_width == 170, "a small picture arrives");
}

static void check_playing(void) {
  play("usb-sdb1", "Beach.mp4");
  expect(media_expected, "the presses wait for the file");
  EVENTUALLY(hook_request && played_session == 1, "a file starts");
  expect(allowed_seen == 1 && played_from_ms == 12000, "with its place and its permission");
  struct player_view view = {.request = hook_request, .state = UI_PLAYER_PLAYING,
    .position_request = hook_request, .position_samples = 1, .position_ms = 13000};
  expect(!media_screen_follow(&view) && progress_position == 13, "the position is followed");
  view.state = UI_PLAYER_IDLE;
  view.ended_request = view.request;
  expect(media_screen_follow(&view) && ended_as == UI_MEDIA_END_FINISHED, "the end is told");
  const int calls = ended_calls;
  media_screen_follow(&view);
  expect(ended_calls == calls, "and told once");
  file_plays = 0;
  play("usb-sdb1", "Bad.wmv");
  EVENTUALLY(ended_as == UI_MEDIA_END_REFUSED, "a refused file is told");
  expect(!strcmp(ended_refusal, "video_codec"), "with its reason");
  expect(!media_expected, "and no press waits for it");
  file_plays = 1;
  open_answer = MEDIA_LOCKED;
  struct ui_media_play named = {.kind = UI_MEDIA_KIND_MUSIC, .place = "usb-sdb1",
    .path = "Locked.mp3"};
  screen.play(&named);
  EVENTUALLY(ended_as == UI_MEDIA_END_LOCKED, "a locked file never starts");
  expect(!allowed_seen, "no permission reaches the media helper");
  open_answer = MEDIA_OK;
}

static void check_stop_while_opening(void) {
  const unsigned opened_before = sessions;
  const int calls = open_calls;
  const unsigned started = played_session;
  pthread_mutex_lock(&gate);
  play("usb-sdb1", "Slow.mp4");
  while (open_calls == calls) usleep(WAIT_STEP_US);
  media_screen_stop();
  pthread_mutex_unlock(&gate);
  EVENTUALLY(sessions > opened_before && closed_session == sessions,
    "a file that opens after Stop is closed again");
  expect(played_session == started, "and never plays");
}

static void check_kids_menu(void) {
  const unsigned started = played_session;
  const int calls = ended_calls;
  const unsigned opened_before = sessions;
  kids_open = 1;
  play("usb-sdb1", "Beach.mp4");
  EVENTUALLY(sessions > opened_before && closed_session == sessions,
    "a file that opens in the kids menu is closed again");
  expect(played_session == started && ended_calls == calls, "it never plays and shows no message");
  kids_open = 0;
}

static void check_removed(void) {
  while (sessions % 2) sessions++;
  play("usb-sdb1", "Beach.mp4");
  EVENTUALLY(played_session == sessions, "a file plays from the stick");
  stick_in = 0;
  struct player_view view = {.request = hook_request, .state = UI_PLAYER_FAILED};
  expect(media_screen_follow(&view) && ended_as == UI_MEDIA_END_PLACE_GONE,
    "a removed stick is told");
  play("dlna-1", "id-5");
  EVENTUALLY(played_session == sessions && !(sessions % 2), "a file plays from a device");
  view.request = hook_request;
  const int calls = ended_calls;
  const int before = searches;
  expect(media_screen_follow(&view) && ended_calls == calls, "a lost device is looked up first");
  EVENTUALLY(searches > before, "with a search of the network");
  device_present = 0;
  EVENTUALLY(ended_calls == calls + 1, "and then told");
  expect(ended_as == UI_MEDIA_END_PLACE_GONE, "as a device that is gone");
  expect(!strcmp(left_out, "192.168.1.50"), "the search leaves out this box");
}

int main(void) {
  media_screen_start(&(struct media_screen_hooks){note_request, NULL, refused, never, own_address});
  check_lists();
  check_playing();
  check_stop_while_opening();
  check_kids_menu();
  check_removed();
  if (failures) return 1;
  printf("Media screen: all checks passed\n");
  return 0;
}

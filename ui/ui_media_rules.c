#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ui_media_rules.h"

#define GIGABYTE 1e9
#define MEGABYTE 1e6
#define KILOBYTE 1e3
#define STICK_GIGABYTE (1024LL * 1024 * 1024)
#define MINUTE 60
#define HOUR 3600
#define HASH_START 14695981039346656037ULL
#define HASH_STEP 1099511628211ULL

struct slide_time {
  int seconds;
  const char *name;
};

static const struct slide_time slide_times[] = {
  {5, "5 seconds"}, {10, "10 seconds"}, {20, "20 seconds"}, {30, "30 seconds"}, {60, "1 minute"},
};

#define SLIDE_TIMES ((int)(sizeof slide_times / sizeof slide_times[0]))
#define USUAL_SLIDE_TIME 1

static struct ui_stick *stick_of(struct ui_stick_watch *watch, const char *id, int64_t now_ms);
static void forget_missing_sticks(struct ui_stick_watch *watch, int64_t now_ms);
static int slide_time_of(int seconds);
static size_t text_room(const struct ui_media_list *list);
static const char *keep_text(char **at, const char *text);
static int known(const char *text);
static void size_text(int64_t bytes, char *out, size_t size);
static uint64_t hash_text(uint64_t hash, const char *text);
static uint32_t next_random(uint32_t *seed);
static int usual_photo(const char *file_name);
static int contains_word(const char *text, const char *word);

int ui_stick_watch_step(struct ui_stick_watch *watch, const struct ui_media_place *places,
  int count, int64_t now_ms) {
  if (!watch->started) {
    watch->started = 1;
    watch->started_ms = now_ms;
  }
  const int starting = now_ms - watch->started_ms < UI_STICK_START_MS;
  int ready = -1;
  for (int i = 0; i < count; i++) {
    if (places[i].home) continue;
    struct ui_stick *stick = stick_of(watch, places[i].id, now_ms);
    if (!stick) continue;
    stick->last_ms = now_ms;
    if (starting) stick->told = 1;
    if (stick->told || ready >= 0) continue;
    if (!places[i].readable && now_ms - stick->first_ms < UI_STICK_UNREADABLE_MS) continue;
    stick->told = 1;
    ready = i;
  }
  forget_missing_sticks(watch, now_ms);
  return ready;
}

int ui_stick_settled(const struct ui_stick_watch *watch, const struct ui_media_place *place,
  int64_t now_ms) {
  if (place->home || place->readable) return 1;
  for (int i = 0; i < watch->count; i++) {
    if (strcmp(watch->sticks[i].id, place->id)) continue;
    return now_ms - watch->sticks[i].first_ms >= UI_STICK_UNREADABLE_MS;
  }
  return 0;
}

enum ui_stick_notice ui_stick_notice_of(int readable, int has_media, int has_games) {
  if (!readable) return UI_STICK_NOTICE_UNREADABLE;
  if (has_media && has_games) return UI_STICK_NOTICE_BOTH;
  if (has_media) return UI_STICK_NOTICE_MEDIA;
  return has_games ? UI_STICK_NOTICE_GAMES : UI_STICK_NOTICE_NOTHING;
}

const char *ui_stick_notice_text(enum ui_stick_notice notice) {
  static const char *const texts[] = {
    "USB stick ready: Recordings › Your media",
    "USB stick ready: Games › Your games",
    "USB stick ready: see Your media and Your games",
    "No videos, music, photos or games on this USB stick",
    "This USB stick can't be read: see Your media",
  };
  return texts[notice];
}

int ui_media_needs_pin(const struct ui_parental *parental, enum ui_media_kind kind,
  int minute_of_day) {
  return kind == UI_MEDIA_KIND_VIDEO && ui_parental_active(parental) &&
    ui_pin_needed_at(&parental->hours, minute_of_day);
}

void ui_media_unlock_key(const struct ui_media_play *file, int64_t bytes, unsigned visit,
  char *out, size_t size) {
  const uint64_t place = hash_text(HASH_START, file->place);
  snprintf(out, size, "media:%016llx:%llx:%x", (unsigned long long)hash_text(place, file->path),
    (unsigned long long)bytes, visit);
}

int ui_media_stick_changed(const struct ui_media_place *before, int before_count,
  const struct ui_media_place *after, int after_count) {
  for (int i = 0; i < before_count; i++) {
    if (before[i].home) continue;
    int same = 0;
    for (int j = 0; j < after_count; j++) {
      same = same || (!strcmp(before[i].id, after[j].id) && before[i].bytes == after[j].bytes &&
        !strcmp(before[i].maker, after[j].maker) && before[i].readable == after[j].readable);
    }
    if (!same) return 1;
  }
  return 0;
}

int ui_media_next(int at, int count, int step, int repeats) {
  const int next = at + step;
  if (next >= 0 && next < count) return next;
  return repeats && count > 0 ? (next + count) % count : -1;
}

void ui_media_fill_order(int *order, int count, int first, int shuffled, uint32_t seed) {
  for (int i = 0; i < count; i++) order[i] = i;
  if (!shuffled) return;
  for (int i = count - 1; i > 0; i--) {
    const int other = (int)(next_random(&seed) % (uint32_t)(i + 1));
    const int held = order[i];
    order[i] = order[other];
    order[other] = held;
  }
  for (int i = 0; first >= 0 && i < count; i++) {
    if (order[i] != first) continue;
    order[i] = order[0];
    order[0] = first;
    return;
  }
}

int ui_media_shows_grid(const struct ui_media_shelf *shelf) {
  for (int i = 0; i < shelf->count; i++) {
    if (shelf->items[i].kind != UI_MEDIA_KIND_PHOTO) return 0;
  }
  return shelf->count > 0;
}

enum ui_media_kind ui_media_best_kind(const struct ui_media_shelf *shelf) {
  int counts[UI_MEDIA_KIND_PHOTO + 1] = {0};
  for (int i = 0; i < shelf->count; i++) counts[shelf->items[i].kind]++;
  if (counts[UI_MEDIA_KIND_MUSIC]) return UI_MEDIA_KIND_MUSIC;
  if (counts[UI_MEDIA_KIND_VIDEO]) return UI_MEDIA_KIND_VIDEO;
  return counts[UI_MEDIA_KIND_PHOTO] ? UI_MEDIA_KIND_PHOTO : UI_MEDIA_KIND_FOLDER;
}

int ui_media_place_away(const struct ui_media_place *place) {
  return place->home && !place->readable;
}

int ui_media_place_is_drive(const struct ui_media_place *place) {
  static const char *const words[] = {
    "drive", "nas", "synology", "diskstation", "qnap", "server", "storage", "readynas",
  };
  for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
    if (contains_word(place->name, words[i])) return 1;
  }
  return 0;
}

int ui_media_shelf_fill(struct ui_media_shelf *shelf, const struct ui_media_list *list,
  const char *folder) {
  struct ui_media_shelf filled = {.count = list->count, .has_games = list->has_games,
    .names_are_paths = list->names_are_paths};
  snprintf(filled.folder, sizeof filled.folder, "%s", folder);
  filled.items = calloc((size_t)list->count + 1, sizeof filled.items[0]);
  filled.text = malloc(text_room(list));
  if (!filled.items || !filled.text) {
    filled.count = 0;
    ui_media_shelf_free(&filled);
    return -1;
  }
  char *at = filled.text;
  for (int i = 0; i < list->count; i++) {
    struct ui_media_item *item = &filled.items[i];
    *item = list->items[i];
    item->name = keep_text(&at, item->name);
    item->title = keep_text(&at, item->title);
    item->artist = keep_text(&at, item->artist);
    item->album = keep_text(&at, item->album);
    item->details = NULL;
    item->asked = 0;
  }
  ui_media_shelf_free(shelf);
  *shelf = filled;
  return 0;
}

void ui_media_shelf_take_details(struct ui_media_shelf *shelf, int index,
  const struct ui_media_details *details) {
  if (index < 0 || index >= shelf->count) return;
  struct ui_media_item *item = &shelf->items[index];
  if (details->children != UI_MEDIA_UNKNOWN) item->children = details->children;
  if (details->seconds > 0) item->seconds = details->seconds;
  item->position_seconds = details->position_seconds;
  snprintf(item->refusal, sizeof item->refusal, "%s", details->refusal ? details->refusal : "");
  if (!known(details->title) && !known(details->artist) && !known(details->album)) return;
  const struct ui_media_item texts = {
    .title = known(details->title) ? details->title : item->title,
    .artist = known(details->artist) ? details->artist : item->artist,
    .album = known(details->album) ? details->album : item->album,
  };
  char *room = malloc(text_room(&(struct ui_media_list){.items = &texts, .count = 1}));
  if (!room) return;
  char *at = room;
  item->title = keep_text(&at, texts.title);
  item->artist = keep_text(&at, texts.artist);
  item->album = keep_text(&at, texts.album);
  free(item->details);
  item->details = room;
}

void ui_media_shelf_free(struct ui_media_shelf *shelf) {
  for (int i = 0; i < shelf->count; i++) free(shelf->items[i].details);
  free(shelf->items);
  free(shelf->text);
  memset(shelf, 0, sizeof *shelf);
}

int ui_media_shelf_path(const struct ui_media_shelf *shelf, int index, char *out, size_t size) {
  if (index < 0 || index >= shelf->count) return -1;
  const char *name = shelf->items[index].name;
  const int below = !shelf->names_are_paths && shelf->folder[0];
  const int length = snprintf(out, size, "%s%s%s", below ? shelf->folder : "", below ? "/" : "",
    name);
  return length > 0 && (size_t)length < size ? 0 : -1;
}

void ui_media_title(const struct ui_media_item *item, char *out, size_t size) {
  if (known(item->title)) {
    snprintf(out, size, "%s", item->title);
    return;
  }
  const char *slash = strrchr(item->name, '/');
  const char *name = slash ? slash + 1 : item->name;
  const char *dot = item->kind == UI_MEDIA_KIND_FOLDER ? NULL : strrchr(name, '.');
  const int length = dot && dot != name ? (int)(dot - name) : (int)strlen(name);
  snprintf(out, size, "%.*s", length, name);
}

void ui_media_place_line(const struct ui_media_place *place, char *out, size_t size) {
  if (place->home) {
    snprintf(out, size, "%s", place->readable ? "On your home network (DLNA)"
      : "Not on the network now");
    return;
  }
  if (!place->readable) {
    snprintf(out, size, "Can't be read");
    return;
  }
  char maker[UI_MEDIA_MAKER];
  snprintf(maker, sizeof maker, "%s", place->maker);
  for (char *at = maker; *at; at++) *at = (char)toupper((unsigned char)*at);
  const long long gigabytes = place->bytes / STICK_GIGABYTE;
  if (gigabytes < 1) {
    snprintf(out, size, "%s", maker);
    return;
  }
  snprintf(out, size, "%s%s%lldGB", maker, maker[0] ? " · " : "", gigabytes);
}

void ui_media_item_line(const struct ui_media_item *item, char *out, size_t size) {
  static const char *const kinds[] = {"", "Video", "Music", "Photo"};
  out[0] = 0;
  if (item->kind == UI_MEDIA_KIND_FOLDER) {
    if (item->children >= 0) {
      snprintf(out, size, "%d %s", item->children, item->children == 1 ? "item" : "items");
    }
    return;
  }
  if (item->kind == UI_MEDIA_KIND_MUSIC && (known(item->artist) || known(item->album))) {
    ui_media_track_line(item->artist, item->album, out, size);
    return;
  }
  char bytes[24];
  size_text(item->bytes, bytes, sizeof bytes);
  snprintf(out, size, "%s%s%s", kinds[item->kind], bytes[0] ? " · " : "", bytes);
}

void ui_media_item_end(const struct ui_media_item *item, char *out, size_t size) {
  out[0] = 0;
  if (item->refusal[0]) {
    snprintf(out, size, "Can't play");
    return;
  }
  if (item->kind == UI_MEDIA_KIND_MUSIC && item->seconds > 0) {
    ui_media_length(item->seconds, out, size);
    return;
  }
  const int left = item->seconds - item->position_seconds;
  if (item->kind != UI_MEDIA_KIND_VIDEO || item->position_seconds <= 0 || left <= 0) return;
  const int minutes = (left + MINUTE / 2) / MINUTE;
  if (minutes < 60) snprintf(out, size, "%d min left", minutes < 1 ? 1 : minutes);
  else if (minutes % 60) snprintf(out, size, "%dh %d min left", minutes / 60, minutes % 60);
  else snprintf(out, size, "%dh left", minutes / 60);
}

void ui_media_track_line(const char *artist, const char *album, char *out, size_t size) {
  const int both = known(artist) && known(album);
  snprintf(out, size, "%s%s%s", artist ? artist : "", both ? " · " : "", album ? album : "");
}

void ui_media_length(int seconds, char *out, size_t size) {
  if (seconds >= HOUR) {
    snprintf(out, size, "%d:%02d:%02d", seconds / HOUR, seconds / MINUTE % 60, seconds % MINUTE);
    return;
  }
  snprintf(out, size, "%d:%02d", seconds / MINUTE, seconds % MINUTE);
}

void ui_media_problem_of(enum ui_media_kind kind, const char *file_name, const char *refusal,
  int on_stick, struct ui_media_problem *out) {
  static const char *const titles[] = {"", "This video can't play", "This music can't play",
    "This photo can't be shown"};
  static const char *const reasons[] = {"",
    "The box doesn't support this kind of video. MP4 and MKV files are more likely to play.",
    "The box doesn't support this kind of music. MP3 and FLAC files are more likely to play.",
    "The box doesn't support this kind of photo. JPEG and PNG files are more likely to show."};
  const char *reason = reasons[kind];
  if (kind == UI_MEDIA_KIND_VIDEO && !strcmp(refusal, "video_size")) {
    reason = "This one is too large. The box plays 4K videos in HEVC, and other videos up to 1080p.";
  }
  const int readable_kind = kind == UI_MEDIA_KIND_PHOTO ? usual_photo(file_name)
    : !strcmp(refusal, "unreadable");
  if (readable_kind) {
    reason = on_stick ? "The file is damaged or not complete. Copy it to the stick again."
      : "The file is damaged or not complete.";
  }
  const char *slash = strrchr(file_name, '/');
  snprintf(out->title, sizeof out->title, "%s", titles[kind]);
  snprintf(out->detail, sizeof out->detail, "%.300s · %s", slash ? slash + 1 : file_name, reason);
}

const char *ui_media_order_name(enum ui_media_order order) {
  static const char *const names[] = {"By name", "By date", "By size"};
  return names[order];
}

const char *ui_slide_order_name(enum ui_slide_order order) {
  static const char *const names[] = {"By name", "By date", "Shuffle"};
  return names[order];
}

const char *ui_slide_seconds_name(int seconds) {
  return slide_times[slide_time_of(seconds)].name;
}

int ui_slide_seconds_step(int seconds, int step) {
  const int at = slide_time_of(seconds) + step;
  return slide_times[at < 0 ? 0 : at >= SLIDE_TIMES ? SLIDE_TIMES - 1 : at].seconds;
}

int ui_media_name_order(const char *one, const char *other) {
  while (*one && *other) {
    if (isdigit((unsigned char)*one) && isdigit((unsigned char)*other)) {
      const unsigned long first = strtoul(one, (char **)&one, 10);
      const unsigned long second = strtoul(other, (char **)&other, 10);
      if (first != second) return first < second ? -1 : 1;
      continue;
    }
    const int first = tolower((unsigned char)*one++);
    const int second = tolower((unsigned char)*other++);
    if (first != second) return first - second;
  }
  return *one ? 1 : *other ? -1 : 0;
}

struct ui_slideshow_choices ui_slideshow_checked(struct ui_slideshow_choices choices) {
  const int order_known = (int)choices.order >= 0 && choices.order < UI_SLIDE_ORDER_COUNT;
  return (struct ui_slideshow_choices){
    slide_times[slide_time_of(choices.seconds)].seconds,
    order_known ? choices.order : UI_SLIDES_BY_NAME,
    choices.repeats != 0,
  };
}

static struct ui_stick *stick_of(struct ui_stick_watch *watch, const char *id, int64_t now_ms) {
  for (int i = 0; i < watch->count; i++) {
    if (!strcmp(watch->sticks[i].id, id)) return &watch->sticks[i];
  }
  if (watch->count == UI_MEDIA_PLACE_LIMIT) return NULL;
  struct ui_stick *stick = &watch->sticks[watch->count++];
  *stick = (struct ui_stick){.first_ms = now_ms, .last_ms = now_ms};
  snprintf(stick->id, sizeof stick->id, "%s", id);
  return stick;
}

static void forget_missing_sticks(struct ui_stick_watch *watch, int64_t now_ms) {
  int kept = 0;
  for (int i = 0; i < watch->count; i++) {
    if (now_ms - watch->sticks[i].last_ms > UI_STICK_MISSING_MS) continue;
    watch->sticks[kept++] = watch->sticks[i];
  }
  watch->count = kept;
}

static int slide_time_of(int seconds) {
  for (int i = 0; i < SLIDE_TIMES; i++) if (slide_times[i].seconds == seconds) return i;
  return USUAL_SLIDE_TIME;
}

static size_t text_room(const struct ui_media_list *list) {
  size_t room = 1;
  for (int i = 0; i < list->count; i++) {
    const struct ui_media_item *item = &list->items[i];
    const char *const texts[] = {item->name, item->title, item->artist, item->album};
    for (size_t j = 0; j < sizeof texts / sizeof texts[0]; j++) {
      room += (texts[j] ? strlen(texts[j]) : 0) + 1;
    }
  }
  return room;
}

static const char *keep_text(char **at, const char *text) {
  char *kept = *at;
  const size_t length = text ? strlen(text) : 0;
  if (length) memcpy(kept, text, length);
  kept[length] = 0;
  *at += length + 1;
  return kept;
}

static int known(const char *text) {
  return text && text[0];
}

static void size_text(int64_t bytes, char *out, size_t size) {
  out[0] = 0;
  if (bytes <= 0) return;
  const double amount = (double)bytes;
  if (amount >= GIGABYTE) snprintf(out, size, "%.1fGB", amount / GIGABYTE);
  else if (amount >= 10 * MEGABYTE) snprintf(out, size, "%.0fMB", amount / MEGABYTE);
  else if (amount >= MEGABYTE) snprintf(out, size, "%.1fMB", amount / MEGABYTE);
  else snprintf(out, size, "%.0fKB", amount < KILOBYTE ? 1 : amount / KILOBYTE);
}

static int usual_photo(const char *file_name) {
  static const char *const endings[] = {"jpg", "jpeg", "png"};
  const char *dot = strrchr(file_name, '.');
  for (size_t i = 0; dot && i < sizeof endings / sizeof endings[0]; i++) {
    if (!strcasecmp(dot + 1, endings[i])) return 1;
  }
  return 0;
}

static uint64_t hash_text(uint64_t hash, const char *text) {
  for (;; text++) {
    hash = (hash ^ (unsigned char)*text) * HASH_STEP;
    if (!*text) return hash;
  }
}

static uint32_t next_random(uint32_t *seed) {
  uint32_t value = *seed ? *seed : 1;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  *seed = value;
  return value;
}

static int contains_word(const char *text, const char *word) {
  const size_t length = strlen(word);
  for (const char *at = text; *at; at++) {
    const int starts = at == text || !isalpha((unsigned char)at[-1]);
    if (starts && !strncasecmp(at, word, length) && !isalpha((unsigned char)at[length])) return 1;
  }
  return 0;
}

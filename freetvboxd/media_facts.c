#include <stdio.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "media_session.h"

#define LENGTH_MARGIN_MS 10000
#define LONGEST_POSITION_MS (24U * 60 * 60 * 1000)
#define SMALL_NUMBER_LIMIT 1000000

static int read_tracks(const cJSON *list, struct media_track *tracks, int limit);
static void copy_text(const cJSON *object, const char *name, char *out, size_t size);
static double number_of(const cJSON *object, const char *name);
static int small_number_of(const cJSON *object, const char *name);
static int true_of(const cJSON *object, const char *name);

int media_facts_read(const char *text, struct media_facts *facts) {
  memset(facts, 0, sizeof *facts);
  cJSON *root = cJSON_Parse(text);
  if (!cJSON_IsObject(root)) {
    cJSON_Delete(root);
    return -1;
  }
  char kind[16];
  copy_text(root, "kind", kind, sizeof kind);
  facts->kind = !strcmp(kind, "video") ? MEDIA_VIDEO
    : !strcmp(kind, "music") ? MEDIA_MUSIC : MEDIA_OTHER;
  facts->plays = true_of(root, "plays");
  copy_text(root, "refusal", facts->refusal, sizeof facts->refusal);
  const double length = number_of(root, "length_ms");
  facts->length_ms = length > 0 && length < 4e9 ? (unsigned)length : 0;
  copy_text(root, "title", facts->title, sizeof facts->title);
  copy_text(root, "artist", facts->artist, sizeof facts->artist);
  copy_text(root, "album", facts->album, sizeof facts->album);
  copy_text(root, "station", facts->station, sizeof facts->station);
  const cJSON *video = cJSON_GetObjectItemCaseSensitive(root, "video");
  copy_text(video, "codec", facts->video_codec, sizeof facts->video_codec);
  facts->width = small_number_of(video, "width");
  facts->height = small_number_of(video, "height");
  facts->waits_for_box_test = true_of(video, "waits_for_box_test");
  facts->first_audio = small_number_of(root, "first_audio");
  facts->audio_count = read_tracks(cJSON_GetObjectItemCaseSensitive(root, "audio"), facts->audio,
    MEDIA_TRACK_LIMIT);
  facts->subtitle_count = read_tracks(cJSON_GetObjectItemCaseSensitive(root, "subtitles"),
    facts->subtitles, MEDIA_SUBTITLE_LIMIT);
  copy_text(root, "captions", facts->subtitle_address, sizeof facts->subtitle_address);
  cJSON_Delete(root);
  return 0;
}

int media_facts_unopened(const struct media_facts *facts) {
  static const char *const words[] = {"no_response", "timeout", "site_error", "not_found",
    "refused_by_site", "too_many_redirects", "certificate", "address_too_long", "web_page",
    "address_refused", "no_random"};
  for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
    if (!facts->plays && !strcmp(facts->refusal, words[i])) return 1;
  }
  return 0;
}

int media_position_known(unsigned position_ms, unsigned length_ms) {
  return position_ms < (length_ms ? length_ms + LENGTH_MARGIN_MS : LONGEST_POSITION_MS);
}

static int read_tracks(const cJSON *list, struct media_track *tracks, int limit) {
  int count = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    if (count == limit) break;
    struct media_track *track = &tracks[count++];
    char action[16];
    copy_text(item, "codec", track->codec, sizeof track->codec);
    copy_text(item, "language", track->language, sizeof track->language);
    copy_text(item, "title", track->title, sizeof track->title);
    copy_text(item, "action", action, sizeof action);
    track->channels = small_number_of(item, "channels");
    track->plays = strcmp(action, "refuse") != 0;
    track->described = true_of(item, "described");
    track->first_choice = true_of(item, "default");
    track->forced = true_of(item, "forced");
    track->hearing_impaired = true_of(item, "hearing_impaired");
    track->commentary = true_of(item, "commentary");
  }
  return count;
}

static void copy_text(const cJSON *object, const char *name, char *out, size_t size) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  snprintf(out, size, "%s", cJSON_IsString(item) ? item->valuestring : "");
  size_t length = strlen(out);
  while (length && ((unsigned char)out[length - 1] & 0xc0) == 0x80) length--;
  if (length && strlen(out) == size - 1 && (unsigned char)out[length - 1] >= 0xc0) {
    out[length - 1] = 0;
  }
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static int small_number_of(const cJSON *object, const char *name) {
  const double number = number_of(object, name);
  return number >= -1 && number <= SMALL_NUMBER_LIMIT ? (int)number : 0;
}

static int true_of(const cJSON *object, const char *name) {
  return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(object, name));
}

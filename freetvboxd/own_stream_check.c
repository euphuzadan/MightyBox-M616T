#define _GNU_SOURCE
#include <ctype.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "own_stream_check.h"
#include "own_stream_engine.h"

#define FACTS_BYTES 32768
#define VIDEOS_REMEMBERED 256
#define HASH_START 14695981039346656037ULL
#define HASH_STEP 1099511628211ULL

static pthread_mutex_t checks_lock = PTHREAD_MUTEX_INITIALIZER;
static int checks_running;
static uint64_t videos_seen[VIDEOS_REMEMBERED];
static unsigned next_video;

static enum own_stream_check_answer run(const char *address, struct own_stream_facts *facts,
  char **playlist);
static void remember_kind(const char *address, const struct own_stream_facts *facts);
static uint64_t mark_of(const char *address);
static int video_place(uint64_t mark);
static char *read_playlist(const char *address);
static int named_as_playlist(const char *address);
static int ends_with(const char *text, size_t length, const char *ending);

enum own_stream_check_answer own_stream_check(const char *address, struct own_stream_facts *facts,
  char **playlist) {
  memset(facts, 0, sizeof *facts);
  facts->kind = OWN_STREAM_KIND_UNKNOWN;
  *playlist = NULL;
  pthread_mutex_lock(&checks_lock);
  const int busy = checks_running >= OWN_STREAM_CHECKS_AT_ONCE;
  checks_running += !busy;
  pthread_mutex_unlock(&checks_lock);
  if (busy) return OWN_STREAM_CHECK_BUSY;
  const enum own_stream_check_answer answer = run(address, facts, playlist);
  pthread_mutex_lock(&checks_lock);
  checks_running--;
  remember_kind(address, facts);
  pthread_mutex_unlock(&checks_lock);
  return answer;
}

int own_stream_check_saw_video(const char *address) {
  pthread_mutex_lock(&checks_lock);
  const int seen = video_place(mark_of(address)) >= 0;
  pthread_mutex_unlock(&checks_lock);
  return seen;
}

int own_stream_playlist_text(const char *text) {
  return !strstr(text, "#EXT-X-") && (strcasestr(text, "http://") || strcasestr(text, "https://")) &&
    (strstr(text, "#EXTM3U") || strcasestr(text, "[playlist]") || !strchr(text, '<'));
}

static enum own_stream_check_answer run(const char *address, struct own_stream_facts *facts,
  char **playlist) {
  if (!own_stream_engine_ready()) return OWN_STREAM_CHECK_FAILED;
  const int named = named_as_playlist(address);
  *playlist = named ? read_playlist(address) : NULL;
  if (*playlist) return OWN_STREAM_CHECK_PLAYLIST;
  char *text = malloc(FACTS_BYTES);
  const int unread = !text || own_stream_engine_probe(address, text, FACTS_BYTES) ||
    own_stream_facts_read(text, facts);
  free(text);
  if (unread) {
    memset(facts, 0, sizeof *facts);
    facts->kind = OWN_STREAM_KIND_UNKNOWN;
    memcpy(facts->refusal, "unreadable", sizeof "unreadable");
  }
  if (facts->refusal[0]) printf("FREETVBOXD OWN_STREAM CHECK REFUSAL=%s\n", facts->refusal);
  if (!named && !strcmp(facts->refusal, "unreadable")) *playlist = read_playlist(address);
  return *playlist ? OWN_STREAM_CHECK_PLAYLIST : OWN_STREAM_CHECK_DONE;
}

static void remember_kind(const char *address, const struct own_stream_facts *facts) {
  const uint64_t mark = mark_of(address);
  const int at = video_place(mark);
  if (at >= 0 && facts->kind == OWN_STREAM_RADIO) videos_seen[at] = 0;
  if (at < 0 && facts->kind == OWN_STREAM_TV) videos_seen[next_video++ % VIDEOS_REMEMBERED] = mark;
}

static uint64_t mark_of(const char *address) {
  uint64_t mark = HASH_START;
  const size_t host_end = own_stream_host_end(address);
  for (size_t i = 0; address[i] && address[i] != '#'; i++) {
    const int letter = (unsigned char)address[i];
    mark = (mark ^ (uint64_t)(i < host_end ? tolower(letter) : letter)) * HASH_STEP;
  }
  return mark ? mark : 1;
}

static int video_place(uint64_t mark) {
  for (int i = 0; i < VIDEOS_REMEMBERED; i++) if (videos_seen[i] == mark) return i;
  return -1;
}

static char *read_playlist(const char *address) {
  char *text = malloc(OWN_STREAM_PLAYLIST_LIMIT + 1);
  if (text && !own_stream_engine_text(address, text, OWN_STREAM_PLAYLIST_LIMIT + 1) &&
    own_stream_playlist_text(text)) return text;
  free(text);
  return NULL;
}

static int named_as_playlist(const char *address) {
  const size_t length = strcspn(address, "?#");
  return ends_with(address, length, ".m3u") || ends_with(address, length, ".pls");
}

static int ends_with(const char *text, size_t length, const char *ending) {
  const size_t wanted = strlen(ending);
  return length >= wanted && !strncasecmp(text + length - wanted, ending, wanted);
}

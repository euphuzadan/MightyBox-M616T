#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "channel_list.h"
#include "library.h"
#include "own_streams.h"
#include "recorded_length.h"
#include "recorder_question.h"
#include "recording_state.h"
#include "saved_clock.h"
#include "tvh.h"

#define REFRESH_SECONDS 60
#define FIRST_RESULT_RETRY_SECONDS 2
#define UNSYNCED_CLOCK_GRACE_SECONDS 90
#define CACHE_FILE "/tmp/sda1/freetvbox/library.cache"
#define CACHE_TEMP_FILE CACHE_FILE ".new"
#define RECORDED_LENGTHS_FILE "/tmp/sda1/freetvbox/recorded-lengths.txt"
#define CHANNEL_LIST_FILE "/tmp/sda1/freetvbox/channel-list.txt"
#define CACHE_MAGIC 0x4c425446U
#define CACHE_VERSION 8U
#define FNV_OFFSET 2166136261U
#define FNV_PRIME 16777619U

struct cache_header {
  uint32_t magic;
  uint32_t version;
  uint32_t channel_size;
  uint32_t recording_size;
  int32_t channel_count;
  int32_t recording_count;
  uint32_t checksum;
};

static struct ui_channel channels[LIBRARY_LIMIT];
static struct ui_channel aerial_channels[LIBRARY_LIMIT];
static int aerial_count;
static struct ui_recording recordings[LIBRARY_LIMIT];
static int channel_count;
static int recording_count;
static unsigned generation;
static int channels_read;
static int recordings_read;
static pthread_mutex_t library_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ui_channel cached_channels[LIBRARY_LIMIT];
static struct ui_recording cached_recordings[LIBRARY_LIMIT];
static int cached_channel_count = -1;
static int cached_recording_count = -1;

static void *refresh_thread(void *argument);
static void load_cache(void);
static int read_cache(void);
static int read_cache_body(int fd, const struct cache_header *header);
static void save_cache_if_changed(const struct ui_channel *fresh_channels, int fresh_channel_count,
  const struct ui_recording *fresh_recordings, int fresh_recording_count);
static int write_cache(void);
static void publish(const struct ui_channel *fresh_channels, int fresh_channel_count,
  const struct ui_recording *fresh_recordings, int fresh_recording_count);
static int note_lists_read(int fresh_channel_count, int fresh_recording_count);
static int join_streams(void);
static void strip_programmes(struct ui_channel *list, int count);
static void keep_known_subtitles(struct ui_channel *list, int count);
static int published_subtitles(const char *uuid);
static int valid_count(int32_t count);
static uint32_t cache_checksum(size_t channel_bytes, size_t recording_bytes);
static int read_exact(int fd, void *buffer, size_t size);
static int write_exact(int fd, const void *buffer, size_t size);
static uint32_t checksum_of(uint32_t hash, const void *data, size_t size);
static long monotonic_seconds(void);

int library_start(void) {
  recorded_length_use_store(RECORDED_LENGTHS_FILE);
  load_cache();
  library_streams_changed();
  pthread_t thread;
  if (pthread_create(&thread, NULL, refresh_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

unsigned library_generation(void) {
  pthread_mutex_lock(&library_lock);
  const unsigned current = generation;
  pthread_mutex_unlock(&library_lock);
  return current;
}

void library_copy(struct library_snapshot *snapshot) {
  pthread_mutex_lock(&library_lock);
  memcpy(snapshot->channels, channels, sizeof channels);
  memcpy(snapshot->recordings, recordings, sizeof recordings);
  snapshot->channel_count = channel_count;
  snapshot->recording_count = recording_count;
  snapshot->lists_read = channels_read && recordings_read;
  snapshot->generation = generation;
  pthread_mutex_unlock(&library_lock);
}

int library_recordings_now(void) {
  pthread_mutex_lock(&library_lock);
  int count = 0;
  for (int i = 0; i < recording_count; i++) count += recordings[i].recording_now != 0;
  pthread_mutex_unlock(&library_lock);
  return count;
}

int library_aerial_channels(void) {
  pthread_mutex_lock(&library_lock);
  const int count = channels_read ? aerial_count : LIBRARY_UNREAD;
  pthread_mutex_unlock(&library_lock);
  return count;
}

int library_channel_radio(const char *uuid) {
  pthread_mutex_lock(&library_lock);
  int radio = 0;
  for (int i = 0; i < channel_count; i++) {
    if (!strcmp(channels[i].uuid, uuid)) radio = channels[i].radio;
  }
  pthread_mutex_unlock(&library_lock);
  return radio;
}

void library_streams_changed(void) {
  pthread_mutex_lock(&library_lock);
  join_streams();
  generation++;
  pthread_mutex_unlock(&library_lock);
}

int library_recording_title(const char *uuid, char *out, size_t size) {
  int found = 0;
  pthread_mutex_lock(&library_lock);
  for (int i = 0; i < recording_count && !found; i++) {
    if (strcmp(recordings[i].uuid, uuid)) continue;
    snprintf(out, size, "%s", recordings[i].title);
    found = 1;
  }
  pthread_mutex_unlock(&library_lock);
  return found;
}

static void *refresh_thread(void *argument) {
  (void)argument;
  static struct ui_channel fresh_channels[LIBRARY_LIMIT];
  static struct ui_recording fresh_recordings[LIBRARY_LIMIT];
  const long started = monotonic_seconds();
  for (;;) {
    memset(fresh_channels, 0, sizeof fresh_channels);
    memset(fresh_recordings, 0, sizeof fresh_recordings);
    const int clock_synced = saved_clock_synced();
    const int clock_set = saved_clock_set();
    const int fresh_channel_count = tvh_read_channels(fresh_channels, LIBRARY_LIMIT);
    keep_known_subtitles(fresh_channels, fresh_channel_count);
    const int fresh_recording_count = tvh_read_recordings(fresh_recordings,
      LIBRARY_LIMIT, recording_state_gone);
    const int grace_over = monotonic_seconds() - started >= UNSYNCED_CLOCK_GRACE_SECONDS;
    const int recordings_trusted = fresh_recording_count >= 0 && clock_synced;
    const int recordings_fallback = fresh_recording_count >= 0 && !clock_synced && grace_over
      && (clock_set || cached_recording_count <= 0);
    const int recordings_accepted = recordings_trusted || recordings_fallback;
    publish(fresh_channels, fresh_channel_count, fresh_recordings,
      recordings_accepted ? fresh_recording_count : -1);
    if (channel_list_save(CHANNEL_LIST_FILE, fresh_channels, fresh_channel_count)) {
      printf("FREETVBOXD CHANNEL_LIST NOT SAVED\n");
    }
    if (fresh_channel_count >= 0 && recordings_trusted) {
      save_cache_if_changed(fresh_channels, fresh_channel_count, fresh_recordings,
        fresh_recording_count);
    }
    saved_clock_keep();
    printf("FREETVBOXD LIBRARY CHANNELS=%d RECORDINGS=%d CLOCK=%s ACCEPTED=%s UPTIME=%ld\n",
      fresh_channel_count, fresh_recording_count,
      clock_synced ? "synced" : clock_set ? "unconfirmed" : "unset",
      recordings_trusted ? "trusted" : recordings_fallback ? "fallback" : "no",
      monotonic_seconds());
    fflush(stdout);
    const int settled = fresh_channel_count >= 0 && (recordings_trusted || grace_over);
    recorder_question_wait(settled ? REFRESH_SECONDS : FIRST_RESULT_RETRY_SECONDS,
      tvh_still_records);
  }
  return NULL;
}

static void load_cache(void) {
  const int problem = read_cache();
  if (problem) {
    printf("FREETVBOXD LIBRARY_CACHE IGNORED REASON=%d\n", problem);
    cached_channel_count = -1;
    cached_recording_count = -1;
    return;
  }
  publish(cached_channels, cached_channel_count, cached_recordings, cached_recording_count);
  printf("FREETVBOXD LIBRARY_CACHE LOADED CHANNELS=%d RECORDINGS=%d UPTIME=%ld\n",
    cached_channel_count, cached_recording_count, monotonic_seconds());
}

static int read_cache(void) {
  memset(cached_channels, 0, sizeof cached_channels);
  memset(cached_recordings, 0, sizeof cached_recordings);
  const int fd = open(CACHE_FILE, O_RDONLY);
  if (fd < 0) return 1;
  struct cache_header header;
  int problem = read_exact(fd, &header, sizeof header) ? 2 : 0;
  if (!problem && (header.magic != CACHE_MAGIC || header.version != CACHE_VERSION)) problem = 3;
  if (!problem && (header.channel_size != sizeof(struct ui_channel)
    || header.recording_size != sizeof(struct ui_recording))) problem = 4;
  if (!problem && (!valid_count(header.channel_count) || !valid_count(header.recording_count))) {
    problem = 5;
  }
  if (!problem) problem = read_cache_body(fd, &header);
  close(fd);
  if (problem) return problem;
  cached_channel_count = header.channel_count;
  cached_recording_count = header.recording_count;
  strip_programmes(cached_channels, cached_channel_count);
  return 0;
}

static int read_cache_body(int fd, const struct cache_header *header) {
  const size_t channel_bytes = (size_t)header->channel_count * sizeof cached_channels[0];
  const size_t recording_bytes = (size_t)header->recording_count * sizeof cached_recordings[0];
  if (read_exact(fd, cached_channels, channel_bytes)) return 6;
  if (read_exact(fd, cached_recordings, recording_bytes)) return 6;
  uint8_t extra;
  if (read(fd, &extra, 1) != 0) return 7;
  if (cache_checksum(channel_bytes, recording_bytes) != header->checksum) return 8;
  return 0;
}

static void save_cache_if_changed(const struct ui_channel *fresh_channels, int fresh_channel_count,
  const struct ui_recording *fresh_recordings, int fresh_recording_count) {
  static struct ui_channel stripped[LIBRARY_LIMIT];
  memcpy(stripped, fresh_channels, sizeof stripped);
  strip_programmes(stripped, fresh_channel_count);
  const int same = fresh_channel_count == cached_channel_count
    && fresh_recording_count == cached_recording_count
    && !memcmp(stripped, cached_channels, (size_t)fresh_channel_count * sizeof stripped[0])
    && !memcmp(fresh_recordings, cached_recordings,
      (size_t)fresh_recording_count * sizeof fresh_recordings[0]);
  if (same) return;
  memcpy(cached_channels, stripped, sizeof cached_channels);
  memcpy(cached_recordings, fresh_recordings, sizeof cached_recordings);
  cached_channel_count = fresh_channel_count;
  cached_recording_count = fresh_recording_count;
  const int failed = write_cache();
  printf("FREETVBOXD LIBRARY_CACHE SAVED CHANNELS=%d RECORDINGS=%d RC=%d\n", cached_channel_count,
    cached_recording_count, failed);
}

static int write_cache(void) {
  const size_t channel_bytes = (size_t)cached_channel_count * sizeof cached_channels[0];
  const size_t recording_bytes = (size_t)cached_recording_count * sizeof cached_recordings[0];
  const struct cache_header header = {
    .magic = CACHE_MAGIC,
    .version = CACHE_VERSION,
    .channel_size = sizeof(struct ui_channel),
    .recording_size = sizeof(struct ui_recording),
    .channel_count = cached_channel_count,
    .recording_count = cached_recording_count,
    .checksum = cache_checksum(channel_bytes, recording_bytes),
  };
  const int fd = open(CACHE_TEMP_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) return 1;
  const int written = !write_exact(fd, &header, sizeof header)
    && !write_exact(fd, cached_channels, channel_bytes)
    && !write_exact(fd, cached_recordings, recording_bytes)
    && !fsync(fd);
  close(fd);
  if (!written || rename(CACHE_TEMP_FILE, CACHE_FILE)) {
    unlink(CACHE_TEMP_FILE);
    return 2;
  }
  return 0;
}

static void publish(const struct ui_channel *fresh_channels, int fresh_channel_count,
  const struct ui_recording *fresh_recordings, int fresh_recording_count) {
  pthread_mutex_lock(&library_lock);
  if (fresh_channel_count >= 0) {
    memcpy(aerial_channels, fresh_channels, sizeof aerial_channels);
    aerial_count = fresh_channel_count;
  }
  int changed = join_streams();
  if (note_lists_read(fresh_channel_count, fresh_recording_count)) changed = 1;
  if (fresh_recording_count >= 0 && (fresh_recording_count != recording_count
    || memcmp(recordings, fresh_recordings, sizeof recordings))) {
    memcpy(recordings, fresh_recordings, sizeof recordings);
    recording_count = fresh_recording_count;
    changed = 1;
  }
  if (changed) generation++;
  pthread_mutex_unlock(&library_lock);
}

static int note_lists_read(int fresh_channel_count, int fresh_recording_count) {
  const int read_before = channels_read && recordings_read;
  if (fresh_channel_count >= 0) channels_read = 1;
  if (fresh_recording_count >= 0) recordings_read = 1;
  return !read_before && channels_read && recordings_read;
}

static int join_streams(void) {
  static struct ui_channel joined[LIBRARY_LIMIT];
  memcpy(joined, aerial_channels, sizeof joined);
  const int count = own_streams_append(joined, aerial_count, LIBRARY_LIMIT);
  if (count == channel_count && !memcmp(channels, joined, sizeof channels)) return 0;
  memcpy(channels, joined, sizeof channels);
  channel_count = count;
  return 1;
}

static void strip_programmes(struct ui_channel *list, int count) {
  for (int i = 0; i < count; i++) {
    memset(list[i].now, 0, sizeof list[i].now);
    memset(list[i].next, 0, sizeof list[i].next);
    list[i].now_start = 0;
    list[i].now_stop = 0;
    list[i].now_rating = UI_RATING_NONE;
  }
}

static void keep_known_subtitles(struct ui_channel *list, int count) {
  for (int i = 0; i < count; i++) {
    if (list[i].subtitles_offered != TVH_SUBTITLES_UNKNOWN) continue;
    list[i].subtitles_offered = published_subtitles(list[i].uuid);
  }
}

static int published_subtitles(const char *uuid) {
  pthread_mutex_lock(&library_lock);
  int offered = 0;
  for (int i = 0; i < channel_count; i++) {
    if (!strcmp(channels[i].uuid, uuid)) offered = channels[i].subtitles_offered;
  }
  pthread_mutex_unlock(&library_lock);
  return offered;
}

static int valid_count(int32_t count) {
  return count >= 0 && count <= LIBRARY_LIMIT;
}

static uint32_t cache_checksum(size_t channel_bytes, size_t recording_bytes) {
  const uint32_t channel_hash = checksum_of(FNV_OFFSET, cached_channels, channel_bytes);
  return checksum_of(channel_hash, cached_recordings, recording_bytes);
}

static int read_exact(int fd, void *buffer, size_t size) {
  uint8_t *cursor = buffer;
  while (size > 0) {
    const ssize_t got = read(fd, cursor, size);
    if (got <= 0) return 1;
    cursor += got;
    size -= (size_t)got;
  }
  return 0;
}

static int write_exact(int fd, const void *buffer, size_t size) {
  const uint8_t *cursor = buffer;
  while (size > 0) {
    const ssize_t written = write(fd, cursor, size);
    if (written <= 0) return 1;
    cursor += written;
    size -= (size_t)written;
  }
  return 0;
}

static uint32_t checksum_of(uint32_t hash, const void *data, size_t size) {
  const uint8_t *bytes = data;
  for (size_t i = 0; i < size; i++) hash = (hash ^ bytes[i]) * FNV_PRIME;
  return hash;
}

static long monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long)now.tv_sec;
}

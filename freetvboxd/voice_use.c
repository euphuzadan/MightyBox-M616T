#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "durable_save.h"
#include "voice_use.h"

#define SAVE_DELAY_MS 1000

static struct voice_use kept[VOICE_USE_KEPT];
static int kept_count;
static const char *store_path;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static int take_out(uint32_t key);
static void put_last(uint32_t key, int points);
static int place_of(uint32_t key);
static void save(void);
static void fill(FILE *file);

void voice_use_load(const char *path) {
  store_path = path;
  kept_count = 0;
  FILE *file = path ? fopen(path, "r") : NULL;
  if (!file) return;
  char line[128];
  while (fgets(line, sizeof line, file)) {
    unsigned key = 0;
    int points = 0;
    if (sscanf(line, "%8x %d", &key, &points) != 2) continue;
    if (key && points > 0 && points <= VOICE_RANK_POINTS) put_last(key, points);
  }
  fclose(file);
}

void voice_use_note(uint32_t key) {
  if (!key) return;
  pthread_mutex_lock(&lock);
  const int points = take_out(key);
  put_last(key, points < VOICE_RANK_POINTS ? points + 1 : points);
  pthread_mutex_unlock(&lock);
  save();
}

int voice_use_copy(struct voice_use *out, int room) {
  pthread_mutex_lock(&lock);
  const int count = kept_count < room ? kept_count : room;
  memcpy(out, kept + kept_count - count, sizeof *out * (size_t)count);
  pthread_mutex_unlock(&lock);
  return count;
}

static int take_out(uint32_t key) {
  const int place = place_of(key);
  if (place < 0) return 0;
  const int points = kept[place].points;
  kept_count--;
  memmove(kept + place, kept + place + 1, sizeof *kept * (size_t)(kept_count - place));
  return points;
}

static void put_last(uint32_t key, int points) {
  take_out(key);
  if (kept_count == VOICE_USE_KEPT) take_out(kept[0].key);
  kept[kept_count++] = (struct voice_use){key, (unsigned char)points};
}

static int place_of(uint32_t key) {
  for (int i = 0; i < kept_count; i++) {
    if (kept[i].key == key) return i;
  }
  return -1;
}

static void save(void) {
  if (store_path) durable_save_later(store_path, fill, SAVE_DELAY_MS);
}

static void fill(FILE *file) {
  struct voice_use saved[VOICE_USE_KEPT];
  const int count = voice_use_copy(saved, VOICE_USE_KEPT);
  for (int i = 0; i < count; i++) {
    fprintf(file, "%08x %d\n", (unsigned)saved[i].key, saved[i].points);
  }
}

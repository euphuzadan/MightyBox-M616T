#include <pthread.h>
#include <stdio.h>
#include "durable_save.h"
#include "volume.h"

int yhw_aout_setVolume(int level);
int yhw_aout_setMute(int muted);

#define VOLUME_STEP 5
#define VOLUME_MAX 100
#define VOLUME_DEFAULT 70
#define VOLUME_SAVE_DELAY_MS 1000

static int volume_level = VOLUME_DEFAULT;
static int volume_muted;
static volatile int volume_silenced;
static const char *volume_path;
static pthread_mutex_t volume_lock = PTHREAD_MUTEX_INITIALIZER;

static void fill_volume(FILE *file);
static int clamp(int level);

void volume_load(const char *path) {
  volume_path = path;
  FILE *file = fopen(path, "r");
  if (file) {
    int level = VOLUME_DEFAULT;
    int muted = 0;
    if (fscanf(file, "%d %d", &level, &muted) == 2) {
      volume_level = clamp(level);
      volume_muted = muted != 0;
    }
    fclose(file);
  }
  volume_apply();
}

void volume_apply(void) {
  const int level_rc = yhw_aout_setVolume(volume_level);
  const int mute_rc = yhw_aout_setMute(volume_muted || volume_silenced);
  printf("FREETVBOXD VOLUME LEVEL=%d MUTED=%d SILENCED=%d RC=%d/%d\n", volume_level, volume_muted,
    volume_silenced, level_rc, mute_rc);
}

void volume_silence(int silent) {
  volume_silenced = silent;
  const int rc = yhw_aout_setMute(volume_muted || silent);
  printf("FREETVBOXD VOLUME SILENCED=%d MUTED=%d RC=%d\n", silent, volume_muted, rc);
}

void volume_read(int *level, int *muted, int *silenced) {
  pthread_mutex_lock(&volume_lock);
  *level = volume_level;
  *muted = volume_muted;
  pthread_mutex_unlock(&volume_lock);
  *silenced = volume_silenced;
}

int volume_handles(enum ui_key key) {
  return key == UI_KEY_VOLUME_UP || key == UI_KEY_VOLUME_DOWN || key == UI_KEY_MUTE;
}

void volume_press(enum ui_key key, int *level, int *muted) {
  pthread_mutex_lock(&volume_lock);
  if (key == UI_KEY_MUTE) volume_muted = !volume_muted;
  if (key == UI_KEY_VOLUME_UP || key == UI_KEY_VOLUME_DOWN) {
    const int step = key == UI_KEY_VOLUME_UP ? VOLUME_STEP : -VOLUME_STEP;
    volume_level = clamp(volume_level + step);
    volume_muted = 0;
  }
  pthread_mutex_unlock(&volume_lock);
  volume_apply();
  if (volume_path) durable_save_later(volume_path, fill_volume, VOLUME_SAVE_DELAY_MS);
  *level = volume_level;
  *muted = volume_muted;
}

static void fill_volume(FILE *file) {
  int level, muted, silenced;
  volume_read(&level, &muted, &silenced);
  fprintf(file, "%d %d\n", level, muted);
}

static int clamp(int level) {
  return level < 0 ? 0 : level > VOLUME_MAX ? VOLUME_MAX : level;
}

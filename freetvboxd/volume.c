#include <pthread.h>
#include <stdio.h>
#include "durable_save.h"
#include "monotonic.h"
#include "volume.h"

int yhw_aout_setVolume(int level);
int yhw_aout_setMute(int muted);

#define VOLUME_STEP 5
#define VOLUME_MAX 100
#define VOLUME_DEFAULT 70
#define VOLUME_QUIET_BELOW 40
#define VOLUME_SAVE_DELAY_MS 1000
#define VOLUME_FALL_GAP_MS 10000

static int volume_level = VOLUME_DEFAULT;
static int volume_usual = VOLUME_DEFAULT;
static int volume_own_choice = VOLUME_DEFAULT;
static int volume_before_fall = VOLUME_DEFAULT;
static int64_t volume_own_press_ms;
static int volume_falling;
static int volume_muted;
static volatile int volume_silenced;
static const char *volume_path;
static pthread_mutex_t volume_lock = PTHREAD_MUTEX_INITIALIZER;

static void fill_volume(FILE *file);
static void change(enum volume_order order);
static void choose_usual(enum volume_order order, int level_before);
static void raise_quiet_usual(enum volume_order order);
static void lower_raised_usual(enum volume_order order);
static void apply_sound(void);
static void bring_sound_back(void);
static int end_silence(void);
static int sound_off(void);
static void save_soon(void);
static int clamp(int level);

void volume_load(const char *path) {
  volume_path = path;
  FILE *file = fopen(path, "r");
  if (file) {
    int level = VOLUME_DEFAULT;
    int muted = 0;
    int usual = 0;
    int own_choice = 0;
    const int found = fscanf(file, "%d %d %d %d", &level, &muted, &usual, &own_choice);
    if (found >= 2) {
      volume_level = clamp(level);
      volume_muted = muted != 0;
      volume_usual = clamp(found >= 3 ? usual : level);
      if (!volume_usual) volume_usual = VOLUME_DEFAULT;
      const int was_raised = own_choice > 0 && own_choice < volume_usual;
      volume_own_choice = was_raised ? own_choice : volume_usual;
    }
    fclose(file);
  }
  volume_return_to_usual();
}

void volume_apply(void) {
  pthread_mutex_lock(&volume_lock);
  apply_sound();
  pthread_mutex_unlock(&volume_lock);
}

static void apply_sound(void) {
  const int level_rc = yhw_aout_setVolume(volume_level);
  const int mute_rc = yhw_aout_setMute(volume_muted || volume_silenced);
  printf("FREETVBOXD VOLUME LEVEL=%d MUTED=%d SILENCED=%d RC=%d/%d\n", volume_level, volume_muted,
    volume_silenced, level_rc, mute_rc);
}

void volume_silence(int silent) {
  pthread_mutex_lock(&volume_lock);
  volume_silenced = silent;
  const int rc = yhw_aout_setMute(volume_muted || silent);
  printf("FREETVBOXD VOLUME SILENCED=%d MUTED=%d RC=%d\n", silent, volume_muted, rc);
  pthread_mutex_unlock(&volume_lock);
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

int volume_box_first(enum volume_order order) {
  pthread_mutex_lock(&volume_lock);
  const int wanted_level = volume_usual < VOLUME_QUIET_BELOW ? VOLUME_QUIET_BELOW : volume_usual;
  const int first = sound_off() || (order == VOLUME_ORDER_UP && volume_level < wanted_level) ||
    (order == VOLUME_ORDER_DOWN && volume_level > volume_own_choice);
  pthread_mutex_unlock(&volume_lock);
  return first;
}

void volume_press(enum ui_key key, int *level, int *muted) {
  const enum volume_order order = key == UI_KEY_VOLUME_UP ? VOLUME_ORDER_UP
    : key == UI_KEY_VOLUME_DOWN ? VOLUME_ORDER_DOWN
    : key == UI_KEY_MUTE ? VOLUME_ORDER_MUTE
    : VOLUME_ORDER_NONE;
  pthread_mutex_lock(&volume_lock);
  const int level_before = volume_level;
  change(order);
  choose_usual(order, level_before);
  apply_sound();
  *level = volume_level;
  *muted = volume_muted;
  pthread_mutex_unlock(&volume_lock);
  save_soon();
}

void volume_stand_in(enum volume_order order, int *level, int *muted) {
  pthread_mutex_lock(&volume_lock);
  change(order);
  raise_quiet_usual(order);
  lower_raised_usual(order);
  apply_sound();
  *level = volume_level;
  *muted = volume_muted;
  pthread_mutex_unlock(&volume_lock);
  save_soon();
}

void volume_return_to_usual(void) {
  pthread_mutex_lock(&volume_lock);
  const int away = volume_muted || volume_level != volume_usual;
  volume_muted = 0;
  volume_level = volume_usual;
  volume_falling = 0;
  apply_sound();
  pthread_mutex_unlock(&volume_lock);
  if (!away) return;
  printf("FREETVBOXD VOLUME BACK_TO_USUAL\n");
  save_soon();
}

int volume_enter_places(int in_game, int in_locked_kids) {
  static int was_in_game;
  static int was_in_locked_kids;
  const int entered = (in_game && !was_in_game) || (in_locked_kids && !was_in_locked_kids);
  was_in_game = in_game;
  was_in_locked_kids = in_locked_kids;
  if (entered && end_silence()) printf("FREETVBOXD VOLUME SILENCE_ENDED GAME=%d KIDS=%d\n",
    in_game, in_locked_kids);
  return entered;
}

static int end_silence(void) {
  pthread_mutex_lock(&volume_lock);
  const int was_off = sound_off();
  if (was_off) {
    bring_sound_back();
    apply_sound();
  }
  pthread_mutex_unlock(&volume_lock);
  if (was_off) save_soon();
  return was_off;
}

static void change(enum volume_order order) {
  const int turns_sound_on = order == VOLUME_ORDER_UNMUTE ||
    (order == VOLUME_ORDER_MUTE && sound_off());
  if (turns_sound_on) bring_sound_back();
  else if (order == VOLUME_ORDER_MUTE) volume_muted = 1;
  if (order == VOLUME_ORDER_UP || order == VOLUME_ORDER_DOWN) {
    const int step = order == VOLUME_ORDER_UP ? VOLUME_STEP : -VOLUME_STEP;
    volume_level = clamp(volume_level + step);
    volume_muted = 0;
  }
}

static void choose_usual(enum volume_order order, int level_before) {
  const int64_t now_ms = monotonic_ms();
  const int goes_on_falling = volume_falling && now_ms - volume_own_press_ms < VOLUME_FALL_GAP_MS;
  volume_own_press_ms = now_ms;
  volume_falling = order == VOLUME_ORDER_DOWN;
  if (volume_falling && !goes_on_falling) {
    volume_before_fall = level_before ? level_before : volume_usual;
  }
  if (order != VOLUME_ORDER_UP && order != VOLUME_ORDER_DOWN) return;
  volume_usual = volume_level ? volume_level : volume_before_fall;
  volume_own_choice = volume_usual;
}

static void raise_quiet_usual(enum volume_order order) {
  const int raises = order == VOLUME_ORDER_UP && volume_usual < VOLUME_QUIET_BELOW &&
    volume_level > volume_usual;
  if (raises) volume_usual = volume_level;
  if (raises && volume_usual >= VOLUME_QUIET_BELOW) volume_own_choice = volume_usual;
}

static void lower_raised_usual(enum volume_order order) {
  const int lowest = volume_level > volume_own_choice ? volume_level : volume_own_choice;
  if (order == VOLUME_ORDER_DOWN && volume_usual > lowest) volume_usual = lowest;
}

static void bring_sound_back(void) {
  volume_muted = 0;
  if (!volume_level) volume_level = volume_usual;
}

static int sound_off(void) {
  return volume_muted || !volume_level;
}

static void save_soon(void) {
  if (volume_path) durable_save_later(volume_path, fill_volume, VOLUME_SAVE_DELAY_MS);
}

static void fill_volume(FILE *file) {
  pthread_mutex_lock(&volume_lock);
  const int usual = volume_usual;
  const int own_choice = volume_own_choice;
  pthread_mutex_unlock(&volume_lock);
  fprintf(file, "%d 0 %d %d\n", usual, usual, own_choice);
}

static int clamp(int level) {
  return level < 0 ? 0 : level > VOLUME_MAX ? VOLUME_MAX : level;
}

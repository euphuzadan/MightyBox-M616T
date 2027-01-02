#ifndef FREETVBOX_WEB_GAME_CORES_H
#define FREETVBOX_WEB_GAME_CORES_H

#include <stddef.h>
#include <stdint.h>

int game_check_players(void);
void game_second_buttons(uint32_t buttons);
struct game_frame_shape {
  uint32_t width;
  uint32_t height;
  uint32_t pixel_width;
  uint32_t pixel_height;
};

struct game_core {
  int (*load)(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
  void (*unload)(void);
  void (*run_frame)(void);
  void (*reset)(void);
  void (*set_buttons)(uint32_t first_player, uint32_t second_player);
  size_t (*state_size)(void);
  int (*save_state)(uint8_t *out, size_t size);
  int (*load_state)(const uint8_t *data, size_t size);
  const uint8_t *(*battery)(size_t *size);
  void (*restore_battery)(const uint8_t *data, size_t size);
  void (*frame_shape)(struct game_frame_shape *shape);
  uint32_t (*frame_millihertz)(void);
};

void game_cores_construct(int argc, char **argv, char **environment);
const struct game_core *game_core_for(const char *system);
void game_audio_set_rate(uint32_t frames_per_second);
void game_audio_write(const int16_t *stereo_frames, size_t count);

#endif

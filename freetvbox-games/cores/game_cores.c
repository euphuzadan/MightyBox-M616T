#define _LARGEFILE64_SOURCE
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "libretro.h"
#include "Core/gb.h"
#include "../../freetvboxd/game_shared.h"
#include "../game_cores.h"

#define GB_WIDTH 160
#define GB_HEIGHT 144
#define GB_MILLIHERTZ 59727
#define OPAQUE 0xff000000U
#define OPTIONS_VARIABLE "FREETVBOX_GAME_OPTIONS"
#define OPTION_TEXT_LIMIT 1024
#define VIDEO_AND_AUDIO 3
#define GB_SAMPLE_RATE 48000
#define GB_AUDIO_FRAMES_LIMIT 2048
#define OLD_GLIBC_STAT_VERSION 3

#define RETRO_FUNCTIONS(core) \
  void core##_retro_set_controller_port_device(unsigned,unsigned); \
  void core##_retro_init(void); \
  void core##_retro_deinit(void); \
  void core##_retro_set_environment(retro_environment_t); \
  void core##_retro_set_video_refresh(retro_video_refresh_t); \
  void core##_retro_set_audio_sample(retro_audio_sample_t); \
  void core##_retro_set_audio_sample_batch(retro_audio_sample_batch_t); \
  void core##_retro_set_input_poll(retro_input_poll_t); \
  void core##_retro_set_input_state(retro_input_state_t); \
  void core##_retro_get_system_av_info(struct retro_system_av_info *); \
  bool core##_retro_load_game(const struct retro_game_info *); \
  void core##_retro_unload_game(void); \
  void core##_retro_run(void); \
  void core##_retro_reset(void); \
  size_t core##_retro_serialize_size(void); \
  bool core##_retro_serialize(void *, size_t); \
  bool core##_retro_unserialize(const void *, size_t); \
  void *core##_retro_get_memory_data(unsigned); \
  size_t core##_retro_get_memory_size(unsigned);

#define MIGHTY_CORE_API(core) { \
  core##_retro_set_controller_port_device, core##_retro_init, core##_retro_deinit, core##_retro_set_environment, \
  core##_retro_set_video_refresh, core##_retro_set_audio_sample, \
  core##_retro_set_audio_sample_batch, core##_retro_set_input_poll, \
  core##_retro_set_input_state, core##_retro_get_system_av_info, core##_retro_load_game, \
  core##_retro_unload_game, core##_retro_run, core##_retro_reset, core##_retro_serialize_size, \
  core##_retro_serialize, core##_retro_unserialize, core##_retro_get_memory_data, \
  core##_retro_get_memory_size, }

RETRO_FUNCTIONS(fceumm)
RETRO_FUNCTIONS(supafaust)
RETRO_FUNCTIONS(mgba)
RETRO_FUNCTIONS(clownmdemu)
RETRO_FUNCTIONS(gearsystem)
RETRO_FUNCTIONS(pcsx)
RETRO_FUNCTIONS(stella)

struct retro_api {
  void (*controller)(unsigned,unsigned);
  void (*init)(void);
  void (*deinit)(void);
  void (*set_environment)(retro_environment_t);
  void (*set_video_refresh)(retro_video_refresh_t);
  void (*set_audio_sample)(retro_audio_sample_t);
  void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
  void (*set_input_poll)(retro_input_poll_t);
  void (*set_input_state)(retro_input_state_t);
  void (*get_system_av_info)(struct retro_system_av_info *);
  bool (*load_game)(const struct retro_game_info *);
  void (*unload_game)(void);
  void (*run)(void);
  void (*reset)(void);
  size_t (*serialize_size)(void);
  bool (*serialize)(void *, size_t);
  bool (*unserialize)(const void *, size_t);
  void *(*get_memory_data)(unsigned);
  size_t (*get_memory_size)(unsigned);
};

struct core_option {
  const char *key;
  const char *value;
};

struct retro_core {
  struct retro_api api;
  const struct core_option *options;
  bool loads_from_path;
};

struct button_map {
  uint32_t button;
  unsigned retro_id;
};

int __xstat(int version, const char *path, struct stat *info);
int __fxstat(int version, int fd, struct stat *info);
int __lxstat(int version, const char *path, struct stat *info);
int stat(const char *path, struct stat *info);
int fstat(int fd, struct stat *info);
int lstat(const char *path, struct stat *info);
int __xstat64(int version, const char *path, struct stat64 *info);
int __fxstat64(int version, int fd, struct stat64 *info);
int stat64(const char *path, struct stat64 *info);
int fstat64(int fd, struct stat64 *info);
char __libc_single_threaded;
extern void (*__init_array_start[])(int, char **, char **);
extern void (*__init_array_end[])(int, char **, char **);

extern const unsigned char sameboy_dmg_boot[];
extern const unsigned int sameboy_dmg_boot_len;
extern const unsigned char sameboy_cgb_boot[];
extern const unsigned int sameboy_cgb_boot_len;

static const struct core_option no_options[] = {{NULL, NULL}};
static const struct core_option supafaust_options[] = {
  {"supafaust_renderer", "mt"}, {"supafaust_frame_begin_vblank", "enabled"},
  {"supafaust_thread_affinity_emu", "0x0"}, {"supafaust_thread_affinity_ppu", "0x0"}, {NULL, NULL},
};
static const struct core_option pcsx_options[] = {
  {"pcsx_rearmed_drc", "enabled"}, {"pcsx_rearmed_bios", "HLE"}, {"pcsx_rearmed_frameskip_type",
    "disabled"}, {"pcsx_rearmed_memcard2", "disabled"}, {NULL, NULL},
};

static const struct retro_core nes_retro = {MIGHTY_CORE_API(fceumm), no_options, false};
static const struct retro_core snes_retro = {MIGHTY_CORE_API(supafaust), supafaust_options, false};
static const struct retro_core gba_retro = {MIGHTY_CORE_API(mgba), no_options, false};
static const struct retro_core mega_drive_retro = {MIGHTY_CORE_API(clownmdemu), no_options, false};
static const struct retro_core sega_8_bit_retro = {MIGHTY_CORE_API(gearsystem), no_options, false};
static const struct retro_core playstation_retro = {MIGHTY_CORE_API(pcsx), pcsx_options, true};
static const struct retro_core atari_retro = {MIGHTY_CORE_API(stella), no_options, false};

static const struct button_map button_maps[] = {
  {GAME_BUTTON_UP, RETRO_DEVICE_ID_JOYPAD_UP}, {GAME_BUTTON_DOWN, RETRO_DEVICE_ID_JOYPAD_DOWN},
  {GAME_BUTTON_LEFT, RETRO_DEVICE_ID_JOYPAD_LEFT}, {GAME_BUTTON_RIGHT, RETRO_DEVICE_ID_JOYPAD_RIGHT},
  {GAME_BUTTON_A, RETRO_DEVICE_ID_JOYPAD_A}, {GAME_BUTTON_B, RETRO_DEVICE_ID_JOYPAD_B},
  {GAME_BUTTON_X, RETRO_DEVICE_ID_JOYPAD_X}, {GAME_BUTTON_Y, RETRO_DEVICE_ID_JOYPAD_Y},
  {GAME_BUTTON_L, RETRO_DEVICE_ID_JOYPAD_L}, {GAME_BUTTON_R, RETRO_DEVICE_ID_JOYPAD_R},
  {GAME_BUTTON_L2, RETRO_DEVICE_ID_JOYPAD_L2}, {GAME_BUTTON_R2, RETRO_DEVICE_ID_JOYPAD_R2},
  {GAME_BUTTON_START, RETRO_DEVICE_ID_JOYPAD_START},
  {GAME_BUTTON_SELECT, RETRO_DEVICE_ID_JOYPAD_SELECT},
};
#define BUTTON_MAP_COUNT (sizeof button_maps / sizeof button_maps[0])

static const struct {
  GB_key_t key;
  uint32_t button;
} gb_keys[] = {
  {GB_KEY_UP, GAME_BUTTON_UP}, {GB_KEY_DOWN, GAME_BUTTON_DOWN}, {GB_KEY_LEFT, GAME_BUTTON_LEFT},
  {GB_KEY_RIGHT, GAME_BUTTON_RIGHT}, {GB_KEY_A, GAME_BUTTON_A}, {GB_KEY_B, GAME_BUTTON_B},
  {GB_KEY_START, GAME_BUTTON_START}, {GB_KEY_SELECT, GAME_BUTTON_SELECT},
};
#define GB_KEY_COUNT (sizeof gb_keys / sizeof gb_keys[0])

static int constructors_ran;
static const struct retro_core *active;
static enum retro_pixel_format pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;
static uint32_t *frame_pixels;
static struct game_frame_shape shape;
static float aspect_ratio;
static uint32_t millihertz;
static uint32_t held_buttons[GAME_PLAYERS];
static char option_text[OPTION_TEXT_LIMIT];
static GB_gameboy_t *gameboy;
static uint8_t *battery_copy;
static size_t battery_copy_size;
static int16_t gb_audio[GB_AUDIO_FRAMES_LIMIT * 2];
static size_t gb_audio_frames;

static int retro_start(const struct retro_core *core, const char *path, const uint8_t *game,
  size_t size, uint32_t *pixels);
static bool retro_environment(unsigned command, void *data);
static bool retro_option(struct retro_variable *variable);
static const char *environment_option(const char *key);
static void retro_log(enum retro_log_level level, const char *format, ...);
static void retro_video(const void *pixels, unsigned width, unsigned height, size_t pitch);
static uint32_t pixel_at(const uint8_t *row, unsigned x);
static void note_geometry(const struct retro_game_geometry *geometry);
static void update_pixel_shape(void);
static uint32_t repeat_for(float ratio);
static void retro_sample(int16_t left, int16_t right);
static size_t retro_samples(const int16_t *samples, size_t frames);
static void retro_poll(void);
static int16_t retro_input(unsigned port, unsigned device, unsigned index, unsigned id);
static void retro_unload(void);
static void retro_run_frame(void);
static void retro_reset_game(void);
static void retro_set_buttons(uint32_t first_player, uint32_t second_player);
static size_t retro_state_size(void);
static int retro_save_state(uint8_t *out, size_t size);
static int retro_load_state(const uint8_t *data, size_t size);
static const uint8_t *retro_battery(size_t *size);
static void retro_restore_battery(const uint8_t *data, size_t size);
static void current_shape(struct game_frame_shape *out);
static uint32_t current_millihertz(void);
static int nes_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int snes_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int gba_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int mega_drive_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int sega_8_bit_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int playstation_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int atari_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int gb_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int gbc_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels);
static int gb_start(GB_model_t model, const unsigned char *boot, unsigned boot_size,
  const uint8_t *game, size_t size, uint32_t *pixels);
static uint32_t gb_colour(GB_gameboy_t *gb, uint8_t red, uint8_t green, uint8_t blue);
static void gb_sample(GB_gameboy_t *gb, GB_sample_t *sample);
static void gb_unload(void);
static void gb_run_frame(void);
static void gb_reset(void);
static void gb_set_buttons(uint32_t first_player, uint32_t second_player);
static size_t gb_state_size(void);
static int gb_save_state(uint8_t *out, size_t size);
static int gb_load_state(const uint8_t *data, size_t size);
static const uint8_t *gb_battery(size_t *size);
static void gb_restore_battery(const uint8_t *data, size_t size);
static void gb_shape(struct game_frame_shape *out);
static uint32_t gb_millihertz(void);

#define RETRO_GAME_CORE(load) { \
  load, retro_unload, retro_run_frame, retro_reset_game, retro_set_buttons, retro_state_size, \
  retro_save_state, retro_load_state, retro_battery, retro_restore_battery, current_shape, \
  current_millihertz, }
#define GB_GAME_CORE(load) { \
  load, gb_unload, gb_run_frame, gb_reset, gb_set_buttons, gb_state_size, gb_save_state, \
  gb_load_state, gb_battery, gb_restore_battery, gb_shape, gb_millihertz, }

static const struct {
  const char *system;
  struct game_core core;
} cores[] = {
  {"nes", RETRO_GAME_CORE(nes_load)},
  {"snes", RETRO_GAME_CORE(snes_load)},
  {"gb", GB_GAME_CORE(gb_load)},
  {"gbc", GB_GAME_CORE(gbc_load)},
  {"gba", RETRO_GAME_CORE(gba_load)},
  {"md", RETRO_GAME_CORE(mega_drive_load)},
  {"sms", RETRO_GAME_CORE(sega_8_bit_load)},
  {"gg", RETRO_GAME_CORE(sega_8_bit_load)},
  {"ps1", RETRO_GAME_CORE(playstation_load)},
  {"a26", RETRO_GAME_CORE(atari_load)},
};
#define CORE_COUNT (sizeof cores / sizeof cores[0])

__attribute__((constructor)) static void note_constructors_ran(void) {
  constructors_ran = 1;
}

void game_cores_construct(int argc, char **argv, char **environment) {
  if (constructors_ran) return;
  const size_t count = (size_t)(__init_array_end - __init_array_start);
  for (size_t i = 0; i < count; i++) __init_array_start[i](argc, argv, environment);
}

const struct game_core *game_core_for(const char *system) {
  for (size_t i = 0; system && i < CORE_COUNT; i++) {
    if (!strcmp(cores[i].system, system)) return &cores[i].core;
  }
  return NULL;
}

static int nes_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  return retro_start(&nes_retro, path, game, size, pixels);
}

static int snes_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  return retro_start(&snes_retro, path, game, size, pixels);
}

static int gba_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  return retro_start(&gba_retro, path, game, size, pixels);
}

static int mega_drive_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  return retro_start(&mega_drive_retro, path, game, size, pixels);
}

static int sega_8_bit_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  return retro_start(&sega_8_bit_retro, path, game, size, pixels);
}

static int playstation_load(const char *path, const uint8_t *game, size_t size,
  uint32_t *pixels) {
  return retro_start(&playstation_retro, path, game, size, pixels);
}

static int atari_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  return retro_start(&atari_retro, path, game, size, pixels);
}

static int retro_start(const struct retro_core *core, const char *path, const uint8_t *game,
  size_t size, uint32_t *pixels) {
  active = core;
  frame_pixels = pixels;
  memset(frame_pixels, 0, sizeof(uint32_t) * GAME_FRAME_WIDTH * GAME_FRAME_HEIGHT);
  const struct retro_api *api = &core->api;
  api->set_environment(retro_environment);
  api->set_video_refresh(retro_video);
  api->set_audio_sample(retro_sample);
  api->set_audio_sample_batch(retro_samples);
  api->set_input_poll(retro_poll);
  api->set_input_state(retro_input);
  api->init();
  const struct retro_game_info info = {path, core->loads_from_path ? NULL : game,
    core->loads_from_path ? 0 : size, NULL};
  if (!api->load_game(&info)) {
    api->deinit();
    return 1;
  }
  if (api->controller != mgba_retro_set_controller_port_device)
    api->controller(1, RETRO_DEVICE_JOYPAD);
  struct retro_system_av_info av = {0};
  api->get_system_av_info(&av);
  note_geometry(&av.geometry);
  millihertz = av.timing.fps > 0 ? (uint32_t)(av.timing.fps * 1000.0 + 0.5) : 60000;
  game_audio_set_rate((uint32_t)(av.timing.sample_rate + 0.5));
  return 0;
}

static bool retro_environment(unsigned command, void *data) {
  if (command == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT) {
    const enum retro_pixel_format wanted = *(const enum retro_pixel_format *)data;
    const bool known = wanted == RETRO_PIXEL_FORMAT_XRGB8888 ||
      wanted == RETRO_PIXEL_FORMAT_RGB565 || wanted == RETRO_PIXEL_FORMAT_0RGB1555;
    if (known) pixel_format = wanted;
    return known;
  }
  if (command == RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY ||
    command == RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY) {
    *(const char **)data = "/tmp";
    return true;
  }
  if (command == RETRO_ENVIRONMENT_GET_VARIABLE) return retro_option(data);
  if (command == RETRO_ENVIRONMENT_GET_CAN_DUPE) {
    *(bool *)data = true;
    return true;
  }
  if (command == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) {
    ((struct retro_log_callback *)data)->log = retro_log;
    return true;
  }
  if (command == RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE) {
    *(int *)data = VIDEO_AND_AUDIO;
    return true;
  }
  if (command == RETRO_ENVIRONMENT_SET_GEOMETRY) {
    note_geometry(data);
    return true;
  }
  if (command == RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO) {
    const struct retro_system_av_info *av = data;
    note_geometry(&av->geometry);
    if (av->timing.fps > 0) millihertz = (uint32_t)(av->timing.fps * 1000.0 + 0.5);
    if (av->timing.sample_rate > 0) game_audio_set_rate((uint32_t)(av->timing.sample_rate + 0.5));
    return true;
  }
  return false;
}

static bool retro_option(struct retro_variable *variable) {
  const char *chosen = environment_option(variable->key);
  for (const struct core_option *option = active->options; !chosen && option->key; option++) {
    if (!strcmp(option->key, variable->key)) chosen = option->value;
  }
  variable->value = chosen;
  return chosen != NULL;
}

static const char *environment_option(const char *key) {
  const char *all = getenv(OPTIONS_VARIABLE);
  if (!all) return NULL;
  const size_t key_length = strlen(key);
  for (const char *at = all; *at; ) {
    const char *end = strchr(at, ';');
    const size_t length = end ? (size_t)(end - at) : strlen(at);
    const int matches = length > key_length && !strncmp(at, key, key_length) &&
      at[key_length] == '=';
    if (matches && length - key_length - 1 < OPTION_TEXT_LIMIT) {
      memcpy(option_text, at + key_length + 1, length - key_length - 1);
      option_text[length - key_length - 1] = 0;
      return option_text;
    }
    at += length + (end ? 1 : 0);
  }
  return NULL;
}

static void retro_log(enum retro_log_level level, const char *format, ...) {
  if (level < RETRO_LOG_WARN) return;
  va_list arguments;
  va_start(arguments, format);
  fputs("GAMES CORE ", stderr);
  vfprintf(stderr, format, arguments);
  va_end(arguments);
}

static void retro_video(const void *pixels, unsigned width, unsigned height, size_t pitch) {
  if (!pixels) return;
  const unsigned columns = width < GAME_FRAME_WIDTH ? width : GAME_FRAME_WIDTH;
  const unsigned rows = height < GAME_FRAME_HEIGHT ? height : GAME_FRAME_HEIGHT;
  for (unsigned y = 0; y < rows; y++) {
    const uint8_t *from = (const uint8_t *)pixels + (size_t)y * pitch;
    uint32_t *to = frame_pixels + (size_t)y * columns;
    if (pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
      const uint32_t *wide = (const uint32_t *)from;
      for (unsigned x = 0; x < columns; x++) to[x] = wide[x] | OPAQUE;
      continue;
    }
    for (unsigned x = 0; x < columns; x++) to[x] = pixel_at(from, x);
  }
  if (columns != shape.width || rows != shape.height) {
    shape.width = columns;
    shape.height = rows;
    update_pixel_shape();
  }
}

static uint32_t pixel_at(const uint8_t *row, unsigned x) {
  const uint16_t packed = ((const uint16_t *)row)[x];
  const int rgb565 = pixel_format == RETRO_PIXEL_FORMAT_RGB565;
  const uint32_t red = rgb565 ? packed >> 11 : (packed >> 10) & 0x1f;
  const uint32_t green = rgb565 ? (packed >> 5) & 0x3f : ((packed >> 5) & 0x1f) << 1;
  const uint32_t blue = packed & 0x1f;
  return OPAQUE | (red << 19 | (red >> 2) << 16) | (green << 10 | (green >> 4) << 8) |
    (blue << 3 | blue >> 2);
}

static void note_geometry(const struct retro_game_geometry *geometry) {
  aspect_ratio = geometry->aspect_ratio;
  if (!shape.width) {
    shape.width = geometry->base_width;
    shape.height = geometry->base_height;
  }
  update_pixel_shape();
}

static void update_pixel_shape(void) {
  shape.pixel_width = 1;
  shape.pixel_height = 1;
  if (aspect_ratio <= 0 || !shape.width || !shape.height) return;
  const float square = (float)shape.width / (float)shape.height;
  shape.pixel_width = repeat_for(aspect_ratio / square);
  shape.pixel_height = repeat_for(square / aspect_ratio);
}

static uint32_t repeat_for(float ratio) {
  const uint32_t rounded = (uint32_t)(ratio + 0.5f);
  return rounded > 1 ? rounded : 1;
}

static void retro_sample(int16_t left, int16_t right) {
  const int16_t frame[2] = {left, right};
  game_audio_write(frame, 1);
}

static size_t retro_samples(const int16_t *samples, size_t frames) {
  game_audio_write(samples, frames);
  return frames;
}

static void retro_poll(void) {
}

static int16_t retro_input(unsigned port, unsigned device, unsigned index, unsigned id) {
  if (port >= GAME_PLAYERS || device != RETRO_DEVICE_JOYPAD || index != 0) return 0;
  for (size_t i = 0; i < BUTTON_MAP_COUNT; i++) {
    if (button_maps[i].retro_id == id) return (held_buttons[port] & button_maps[i].button) != 0;
  }
  return 0;
}

int game_check_players(void) {
  retro_set_buttons(GAME_BUTTON_A,GAME_BUTTON_B);
  if (!retro_input(0,1,0,RETRO_DEVICE_ID_JOYPAD_A) ||
      retro_input(1,1,0,RETRO_DEVICE_ID_JOYPAD_A) ||
      retro_input(0,1,0,RETRO_DEVICE_ID_JOYPAD_B) ||
      !retro_input(1,1,0,RETRO_DEVICE_ID_JOYPAD_B) ||
      retro_input(2,1,0,RETRO_DEVICE_ID_JOYPAD_B)) return 1;
  return 0;
}

static void retro_unload(void) {
  active->api.unload_game();
  active->api.deinit();
}

static void retro_run_frame(void) {
  active->api.run();
}

static void retro_reset_game(void) {
  active->api.reset();
}

static void retro_set_buttons(uint32_t first_player, uint32_t second_player) {
  held_buttons[0] = first_player;
  held_buttons[1] = second_player;
}

static size_t retro_state_size(void) {
  return active->api.serialize_size();
}

static int retro_save_state(uint8_t *out, size_t size) {
  return !active->api.serialize(out, size);
}

static int retro_load_state(const uint8_t *data, size_t size) {
  return !active->api.unserialize(data, size);
}

static const uint8_t *retro_battery(size_t *size) {
  *size = active->api.get_memory_size(RETRO_MEMORY_SAVE_RAM);
  return active->api.get_memory_data(RETRO_MEMORY_SAVE_RAM);
}

static void retro_restore_battery(const uint8_t *data, size_t size) {
  uint8_t *battery = active->api.get_memory_data(RETRO_MEMORY_SAVE_RAM);
  const size_t room = active->api.get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (battery && room == size) memcpy(battery, data, size);
}

static void current_shape(struct game_frame_shape *out) {
  *out = shape;
}

static uint32_t current_millihertz(void) {
  return millihertz;
}

static int gb_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  (void)path;
  return gb_start(GB_MODEL_DMG_B, sameboy_dmg_boot, sameboy_dmg_boot_len, game, size, pixels);
}

static int gbc_load(const char *path, const uint8_t *game, size_t size, uint32_t *pixels) {
  (void)path;
  return gb_start(GB_MODEL_CGB_E, sameboy_cgb_boot, sameboy_cgb_boot_len, game, size, pixels);
}

static int gb_start(GB_model_t model, const unsigned char *boot, unsigned boot_size,
  const uint8_t *game, size_t size, uint32_t *pixels) {
  gameboy = GB_init(GB_alloc(), model);
  if (!gameboy) return 1;
  frame_pixels = pixels;
  memset(frame_pixels, 0, sizeof(uint32_t) * GB_WIDTH * GB_HEIGHT);
  GB_load_boot_rom_from_buffer(gameboy, boot, boot_size);
  GB_load_rom_from_buffer(gameboy, game, size);
  GB_set_rgb_encode_callback(gameboy, gb_colour);
  GB_set_pixels_output(gameboy, frame_pixels);
  GB_set_sample_rate(gameboy, GB_SAMPLE_RATE);
  GB_set_highpass_filter_mode(gameboy, GB_HIGHPASS_ACCURATE);
  GB_apu_set_sample_callback(gameboy, gb_sample);
  gb_audio_frames = 0;
  game_audio_set_rate(GB_SAMPLE_RATE);
  return 0;
}

static uint32_t gb_colour(GB_gameboy_t *gb, uint8_t red, uint8_t green, uint8_t blue) {
  (void)gb;
  return OPAQUE | (uint32_t)red << 16 | (uint32_t)green << 8 | blue;
}

static void gb_sample(GB_gameboy_t *gb, GB_sample_t *sample) {
  (void)gb;
  if (gb_audio_frames == GB_AUDIO_FRAMES_LIMIT) return;
  gb_audio[gb_audio_frames * 2] = sample->left;
  gb_audio[gb_audio_frames * 2 + 1] = sample->right;
  gb_audio_frames++;
}

static void gb_unload(void) {
  if (!gameboy) return;
  GB_free(gameboy);
  GB_dealloc(gameboy);
  gameboy = NULL;
  free(battery_copy);
  battery_copy = NULL;
}

static void gb_run_frame(void) {
  GB_run_frame(gameboy);
  game_audio_write(gb_audio, gb_audio_frames);
  gb_audio_frames = 0;
}

static void gb_reset(void) {
  GB_reset(gameboy);
}

static void gb_set_buttons(uint32_t first_player, uint32_t second_player) {
  (void)second_player;
  for (size_t i = 0; i < GB_KEY_COUNT; i++) {
    GB_set_key_state(gameboy, gb_keys[i].key, (first_player & gb_keys[i].button) != 0);
  }
}

static size_t gb_state_size(void) {
  return GB_get_save_state_size(gameboy);
}

static int gb_save_state(uint8_t *out, size_t size) {
  if (size < GB_get_save_state_size(gameboy)) return 1;
  GB_save_state_to_buffer(gameboy, out);
  return 0;
}

static int gb_load_state(const uint8_t *data, size_t size) {
  return GB_load_state_from_buffer(gameboy, data, size) != 0;
}

static const uint8_t *gb_battery(size_t *size) {
  const int wanted = GB_save_battery_size(gameboy);
  *size = 0;
  if (wanted <= 0) return NULL;
  if ((size_t)wanted != battery_copy_size) {
    free(battery_copy);
    battery_copy = malloc((size_t)wanted);
    battery_copy_size = battery_copy ? (size_t)wanted : 0;
  }
  if (!battery_copy || GB_save_battery_to_buffer(gameboy, battery_copy, battery_copy_size) < 0) {
    return NULL;
  }
  *size = battery_copy_size;
  return battery_copy;
}

static void gb_restore_battery(const uint8_t *data, size_t size) {
  GB_load_battery_from_buffer(gameboy, data, size);
}

static void gb_shape(struct game_frame_shape *out) {
  *out = (struct game_frame_shape){GB_WIDTH, GB_HEIGHT, 1, 1};
}

static uint32_t gb_millihertz(void) {
  return GB_MILLIHERTZ;
}

int stat(const char *path, struct stat *info) {
  return __xstat(OLD_GLIBC_STAT_VERSION, path, info);
}

int fstat(int fd, struct stat *info) {
  return __fxstat(OLD_GLIBC_STAT_VERSION, fd, info);
}

int lstat(const char *path, struct stat *info) {
  return __lxstat(OLD_GLIBC_STAT_VERSION, path, info);
}

int stat64(const char *path, struct stat64 *info) {
  return __xstat64(OLD_GLIBC_STAT_VERSION, path, info);
}

int fstat64(int fd, struct stat64 *info) {
  return __fxstat64(OLD_GLIBC_STAT_VERSION, fd, info);
}

#include <stddef.h>
#include <string.h>
#include "bt_pad_report.h"
#include "game_screen.h"
#include "game_shared.h"

#define LAYOUT_LIMIT 16
#define BACKDROP_SAMPLES 4
#define BLUR_PASSES 3
#define BLUR_REACH 2
#define BACKDROP_KEEP 115
#define BACKDROP_HISTORY 3
#define BLEND_ONE 128

struct blend_step {
  int index;
  int weight;
};

struct key_button {
  enum ui_key key;
  uint32_t button;
};

struct key_layout {
  enum game_system system;
  struct key_button keys[LAYOUT_LIMIT];
};

struct pad_button {
  enum bt_pad_button position;
  uint32_t button;
};

struct pad_layout {
  enum game_system system;
  struct pad_button buttons[LAYOUT_LIMIT];
};

static const enum ui_key comfortable_keys[] = {
  UI_KEY_UP, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT, UI_KEY_OK, UI_KEY_GREEN, UI_KEY_YELLOW,
  UI_KEY_PLAY_PAUSE,
};
#define COMFORTABLE_KEY_COUNT (sizeof comfortable_keys / sizeof comfortable_keys[0])

#define DPAD_KEYS {UI_KEY_UP, GAME_BUTTON_UP}, {UI_KEY_DOWN, GAME_BUTTON_DOWN}, \
  {UI_KEY_LEFT, GAME_BUTTON_LEFT}, {UI_KEY_RIGHT, GAME_BUTTON_RIGHT}
#define NINTENDO_KEYS DPAD_KEYS, {UI_KEY_OK, GAME_BUTTON_A}, {UI_KEY_GREEN, GAME_BUTTON_B}, \
  {UI_KEY_PLAY_PAUSE, GAME_BUTTON_START}, {UI_KEY_YELLOW, GAME_BUTTON_SELECT}, \
  {UI_KEY_DIGIT_1, GAME_BUTTON_B}, {UI_KEY_DIGIT_3, GAME_BUTTON_A}
#define SHOULDER_KEYS {UI_KEY_RED, GAME_BUTTON_L}, {UI_KEY_BLUE, GAME_BUTTON_R}, \
  {UI_KEY_DIGIT_4, GAME_BUTTON_Y}, {UI_KEY_DIGIT_6, GAME_BUTTON_X}
#define SEGA_KEYS DPAD_KEYS, {UI_KEY_OK, GAME_BUTTON_B}, {UI_KEY_GREEN, GAME_BUTTON_A}, \
  {UI_KEY_PLAY_PAUSE, GAME_BUTTON_START}, {UI_KEY_DIGIT_1, GAME_BUTTON_B}, \
  {UI_KEY_DIGIT_2, GAME_BUTTON_A}

static const struct key_layout layouts[] = {
  {GAME_SYSTEM_NES, {NINTENDO_KEYS}},
  {GAME_SYSTEM_GB, {NINTENDO_KEYS}},
  {GAME_SYSTEM_GBC, {NINTENDO_KEYS}},
  {GAME_SYSTEM_SNES, {NINTENDO_KEYS, SHOULDER_KEYS}},
  {GAME_SYSTEM_GBA, {NINTENDO_KEYS, SHOULDER_KEYS}},
  {GAME_SYSTEM_MEGA_DRIVE, {DPAD_KEYS, {UI_KEY_OK, GAME_BUTTON_B}, {UI_KEY_GREEN, GAME_BUTTON_A},
    {UI_KEY_YELLOW, GAME_BUTTON_Y}, {UI_KEY_PLAY_PAUSE, GAME_BUTTON_START},
    {UI_KEY_DIGIT_1, GAME_BUTTON_Y}, {UI_KEY_DIGIT_2, GAME_BUTTON_B},
    {UI_KEY_DIGIT_3, GAME_BUTTON_A}}},
  {GAME_SYSTEM_MASTER_SYSTEM, {SEGA_KEYS}},
  {GAME_SYSTEM_GAME_GEAR, {SEGA_KEYS}},
  {GAME_SYSTEM_PLAYSTATION, {DPAD_KEYS, {UI_KEY_OK, GAME_BUTTON_B}, {UI_KEY_GREEN, GAME_BUTTON_A},
    {UI_KEY_PLAY_PAUSE, GAME_BUTTON_START}, {UI_KEY_YELLOW, GAME_BUTTON_SELECT},
    {UI_KEY_DIGIT_1, GAME_BUTTON_B}, {UI_KEY_DIGIT_3, GAME_BUTTON_A}, SHOULDER_KEYS,
    {UI_KEY_DIGIT_7, GAME_BUTTON_L2}, {UI_KEY_DIGIT_9, GAME_BUTTON_R2}}},
  {GAME_SYSTEM_ATARI_2600, {DPAD_KEYS, {UI_KEY_OK, GAME_BUTTON_B}, {UI_KEY_GREEN, GAME_BUTTON_B},
    {UI_KEY_PLAY_PAUSE, GAME_BUTTON_START}, {UI_KEY_YELLOW, GAME_BUTTON_SELECT}}},
};
#define LAYOUT_COUNT (sizeof layouts / sizeof layouts[0])

#define PAD_DPAD {BT_PAD_UP, GAME_BUTTON_UP}, {BT_PAD_DOWN, GAME_BUTTON_DOWN}, \
  {BT_PAD_LEFT, GAME_BUTTON_LEFT}, {BT_PAD_RIGHT, GAME_BUTTON_RIGHT}
#define PAD_TWO_FACE {BT_PAD_SOUTH, GAME_BUTTON_B}, {BT_PAD_EAST, GAME_BUTTON_A}, \
  {BT_PAD_WEST, GAME_BUTTON_B}, {BT_PAD_NORTH, GAME_BUTTON_A}
#define PAD_FOUR_FACE {BT_PAD_SOUTH, GAME_BUTTON_B}, {BT_PAD_EAST, GAME_BUTTON_A}, \
  {BT_PAD_WEST, GAME_BUTTON_Y}, {BT_PAD_NORTH, GAME_BUTTON_X}
#define PAD_SHOULDERS {BT_PAD_L1, GAME_BUTTON_L}, {BT_PAD_R1, GAME_BUTTON_R}
#define PAD_START_SELECT {BT_PAD_START, GAME_BUTTON_START}, {BT_PAD_SELECT, GAME_BUTTON_SELECT}
#define PAD_NINTENDO PAD_DPAD, PAD_TWO_FACE, PAD_START_SELECT
#define PAD_SEGA_8_BIT PAD_DPAD, PAD_TWO_FACE, {BT_PAD_START, GAME_BUTTON_START}

static const struct pad_layout pad_layouts[] = {
  {GAME_SYSTEM_NES, {PAD_NINTENDO}},
  {GAME_SYSTEM_GB, {PAD_NINTENDO}},
  {GAME_SYSTEM_GBC, {PAD_NINTENDO}},
  {GAME_SYSTEM_SNES, {PAD_DPAD, PAD_FOUR_FACE, PAD_SHOULDERS, PAD_START_SELECT}},
  {GAME_SYSTEM_GBA, {PAD_NINTENDO, PAD_SHOULDERS}},
  {GAME_SYSTEM_MEGA_DRIVE, {PAD_DPAD, PAD_FOUR_FACE, PAD_SHOULDERS, PAD_START_SELECT}},
  {GAME_SYSTEM_MASTER_SYSTEM, {PAD_SEGA_8_BIT}},
  {GAME_SYSTEM_GAME_GEAR, {PAD_SEGA_8_BIT}},
  {GAME_SYSTEM_PLAYSTATION, {PAD_DPAD, PAD_FOUR_FACE, PAD_SHOULDERS, {BT_PAD_L2, GAME_BUTTON_L2},
    {BT_PAD_R2, GAME_BUTTON_R2}, PAD_START_SELECT}},
  {GAME_SYSTEM_ATARI_2600, {PAD_DPAD, {BT_PAD_SOUTH, GAME_BUTTON_B}, {BT_PAD_EAST, GAME_BUTTON_B},
    {BT_PAD_WEST, GAME_BUTTON_B}, {BT_PAD_NORTH, GAME_BUTTON_B}, PAD_START_SELECT}},
};
#define PAD_LAYOUT_COUNT (sizeof pad_layouts / sizeof pad_layouts[0])

static const struct key_layout *layout_of(enum game_system system);
static const struct pad_layout *pad_layout_of(enum game_system system);
static int comfortable(enum ui_key key);
static int repeat_of(int value);
static int smaller(int one, int other);
static void sample_cells(int cells[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3],
  const uint32_t *pixels, int frame_width, int frame_height);
static void blur_cells(int cells[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3]);
static int clamped(int value, int limit);
static struct blend_step blend_step_of(int position, int size, int cells);
static int add_edge(struct game_rect *edges, int count, int x, int y, int width, int height);
static int cell_start(int position, int cells, int size);
static int cell_end(int position, int cells, int size);

uint32_t game_button_of(enum game_system system, enum ui_key key) {
  const struct key_layout *layout = layout_of(system);
  for (size_t i = 0; layout && i < LAYOUT_LIMIT && layout->keys[i].key; i++) {
    if (layout->keys[i].key == key) return layout->keys[i].button;
  }
  return 0;
}

uint32_t game_pad_buttons(enum game_system system, uint32_t pad_buttons) {
  const struct pad_layout *layout = pad_layout_of(system);
  uint32_t buttons = 0;
  for (size_t i = 0; layout && i < LAYOUT_LIMIT && layout->buttons[i].button; i++) {
    if (pad_buttons & (1u << layout->buttons[i].position)) buttons |= layout->buttons[i].button;
  }
  return buttons;
}

int game_pad_newly_pressed(uint32_t pad_buttons, uint32_t *held_before) {
  const uint32_t added = pad_buttons & ~*held_before;
  *held_before = pad_buttons;
  return added != 0;
}

uint32_t game_remote_buttons(enum game_system system) {
  const struct key_layout *layout = layout_of(system);
  uint32_t buttons = 0;
  for (size_t i = 0; layout && i < LAYOUT_LIMIT && layout->keys[i].key; i++) {
    if (comfortable(layout->keys[i].key)) buttons |= layout->keys[i].button;
  }
  return buttons;
}

uint32_t game_controller_buttons_missing(enum game_system system) {
  const struct game_system_info *info = game_system_info(system);
  return info ? info->minimum_buttons & ~game_remote_buttons(system) : 0;
}

int game_needs_controller(enum game_system system) {
  return game_controller_buttons_missing(system) != 0;
}

struct game_rect game_screen_rect(int screen_width, int screen_height, int frame_width,
  int frame_height, int pixel_width, int pixel_height) {
  if (frame_width <= 0 || frame_height <= 0) return (struct game_rect){0};
  const int wide = repeat_of(pixel_width);
  const int tall = repeat_of(pixel_height);
  const int across = screen_width / (frame_width * wide);
  const int down = screen_height / (frame_height * tall);
  const int factor = across < down ? across : down;
  if (factor < 1) return (struct game_rect){0};
  const int width = frame_width * wide * factor;
  const int height = frame_height * tall * factor;
  return (struct game_rect){(screen_width - width) / 2, (screen_height - height) / 2, width,
    height, factor, wide * factor, tall * factor};
}

struct game_rect game_screen_fill_rect(int screen_width, int screen_height, int frame_width,
  int frame_height, int pixel_width, int pixel_height) {
  if (frame_width <= 0 || frame_height <= 0 || screen_width <= 0 || screen_height <= 0) {
    return (struct game_rect){0};
  }
  const int wide = repeat_of(pixel_width);
  const int tall = repeat_of(pixel_height);
  const long long source_width = (long long)frame_width * wide;
  const long long source_height = (long long)frame_height * tall;
  const int width_limited = source_width * screen_height > source_height * screen_width;
  const int width = width_limited ? screen_width :
    (int)((source_width * screen_height * 2 + source_height) / (source_height * 2));
  const int height = width_limited ?
    (int)((source_height * screen_width * 2 + source_width) / (source_width * 2)) : screen_height;
  const int factor = repeat_of(smaller(width / (int)source_width, height / (int)source_height));
  return (struct game_rect){(screen_width - width) / 2, (screen_height - height) / 2, width,
    height, factor, wide * factor, tall * factor};
}

struct game_rect game_screen_prescale(const struct game_rect *shown, int frame_width,
  int frame_height) {
  if (!shown->factor) return (struct game_rect){0};
  return (struct game_rect){0, 0, frame_width * shown->across, frame_height * shown->down,
    shown->factor, shown->across, shown->down};
}

int game_screen_edges(const struct game_rect *shown, int screen_width, int screen_height,
  struct game_rect edges[GAME_EDGE_LIMIT]) {
  const int right = shown->x + shown->width;
  const int bottom = shown->y + shown->height;
  int count = add_edge(edges, 0, 0, 0, screen_width, shown->y);
  count = add_edge(edges, count, 0, bottom, screen_width, screen_height - bottom);
  count = add_edge(edges, count, 0, shown->y, shown->x, shown->height);
  return add_edge(edges, count, right, shown->y, screen_width - right, shown->height);
}

struct game_rect game_backdrop_source(const struct game_rect *edge, int screen_width,
  int screen_height) {
  const int left = cell_start(edge->x, GAME_BACKDROP_SURFACE_WIDTH, screen_width);
  const int top = cell_start(edge->y, GAME_BACKDROP_SURFACE_HEIGHT, screen_height);
  const int right = cell_end(edge->x + edge->width, GAME_BACKDROP_SURFACE_WIDTH, screen_width);
  const int bottom = cell_end(edge->y + edge->height, GAME_BACKDROP_SURFACE_HEIGHT,
    screen_height);
  return (struct game_rect){left, top, right - left, bottom - top, 0, 0, 0};
}

void game_backdrop_update(struct game_backdrop *backdrop, const uint32_t *pixels, int frame_width,
  int frame_height) {
  if (frame_width <= 0 || frame_height <= 0) return;
  int fresh[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3];
  sample_cells(fresh, pixels, frame_width, frame_height);
  blur_cells(fresh);
  for (int y = 0; y < GAME_BACKDROP_HEIGHT; y++) {
    for (int x = 0; x < GAME_BACKDROP_WIDTH; x++) {
      for (int c = 0; c < 3; c++) {
        const int dark = fresh[y][x][c] * BACKDROP_KEEP / 256;
        int *cell = &backdrop->cells[y][x][c];
        *cell = backdrop->ready ?
          (*cell * BACKDROP_HISTORY + dark + (BACKDROP_HISTORY + 1) / 2) / (BACKDROP_HISTORY + 1) :
          dark;
      }
    }
  }
  backdrop->ready = 1;
}

void game_backdrop_paint(const struct game_backdrop *backdrop, uint8_t *memory, uint32_t pitch) {
  struct blend_step across[GAME_BACKDROP_SURFACE_WIDTH];
  for (int x = 0; x < GAME_BACKDROP_SURFACE_WIDTH; x++) {
    across[x] = blend_step_of(x, GAME_BACKDROP_SURFACE_WIDTH, GAME_BACKDROP_WIDTH);
  }
  for (int y = 0; y < GAME_BACKDROP_SURFACE_HEIGHT; y++) {
    const struct blend_step down = blend_step_of(y, GAME_BACKDROP_SURFACE_HEIGHT,
      GAME_BACKDROP_HEIGHT);
    int column[GAME_BACKDROP_WIDTH][3];
    for (int x = 0; x < GAME_BACKDROP_WIDTH; x++) {
      for (int c = 0; c < 3; c++) {
        column[x][c] = backdrop->cells[down.index][x][c] * (BLEND_ONE - down.weight) +
          backdrop->cells[down.index + 1][x][c] * down.weight;
      }
    }
    uint32_t *row = (uint32_t *)(memory + (size_t)y * pitch);
    for (int x = 0; x < GAME_BACKDROP_SURFACE_WIDTH; x++) {
      const int *left = column[across[x].index];
      const int *right = column[across[x].index + 1];
      uint32_t pixel = 0xff000000U;
      for (int c = 0; c < 3; c++) {
        const int value = (left[c] * (BLEND_ONE - across[x].weight) + right[c] * across[x].weight +
          BLEND_ONE * BLEND_ONE / 2) / (BLEND_ONE * BLEND_ONE);
        pixel |= (uint32_t)value << (16 - 8 * c);
      }
      row[x] = pixel;
    }
  }
}

void game_screen_blend(uint32_t *out, const uint32_t *previous, const uint32_t *current,
  size_t count) {
  for (size_t i = 0; i < count; i++) {
    const uint32_t one = previous[i];
    const uint32_t other = current[i];
    out[i] = (one & other) + (((one ^ other) & 0xfefefefeU) >> 1);
  }
}

void game_screen_scale(uint8_t *layer, uint32_t pitch, const struct game_rect *rect,
  const uint32_t *pixels, int frame_width, int frame_height) {
  if (!rect->factor) return;
  for (int y = 0; y < frame_height; y++) {
    const uint32_t *from = pixels + (size_t)y * (size_t)frame_width;
    uint8_t *first = layer + (size_t)(rect->y + y * rect->down) * pitch;
    uint32_t *row = (uint32_t *)first + rect->x;
    for (int x = 0; x < frame_width; x++) {
      uint32_t *wide = row + x * rect->across;
      for (int repeat = 0; repeat < rect->across; repeat++) wide[repeat] = from[x];
    }
    for (int copy = 1; copy < rect->down; copy++) {
      memcpy(first + (size_t)copy * pitch + (size_t)rect->x * 4, row, (size_t)rect->width * 4);
    }
  }
}

static const struct key_layout *layout_of(enum game_system system) {
  for (size_t i = 0; i < LAYOUT_COUNT; i++) {
    if (layouts[i].system == system) return &layouts[i];
  }
  return NULL;
}

static const struct pad_layout *pad_layout_of(enum game_system system) {
  for (size_t i = 0; i < PAD_LAYOUT_COUNT; i++) {
    if (pad_layouts[i].system == system) return &pad_layouts[i];
  }
  return NULL;
}

static int comfortable(enum ui_key key) {
  for (size_t i = 0; i < COMFORTABLE_KEY_COUNT; i++) {
    if (comfortable_keys[i] == key) return 1;
  }
  return 0;
}

static int repeat_of(int value) {
  return value > 1 ? value : 1;
}

static int smaller(int one, int other) {
  return one < other ? one : other;
}

static void sample_cells(int cells[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3],
  const uint32_t *pixels, int frame_width, int frame_height) {
  const int crop_height = smaller(frame_width * 9 / 16, frame_height);
  const int crop_width = smaller(crop_height * 16 / 9, frame_width);
  const int left = (frame_width - crop_width) / 2;
  const int top = (frame_height - crop_height) / 2;
  const int across = GAME_BACKDROP_WIDTH * BACKDROP_SAMPLES;
  const int down = GAME_BACKDROP_HEIGHT * BACKDROP_SAMPLES;
  for (int y = 0; y < GAME_BACKDROP_HEIGHT; y++) {
    for (int x = 0; x < GAME_BACKDROP_WIDTH; x++) {
      int sum[3] = {0};
      for (int sy = 0; sy < BACKDROP_SAMPLES; sy++) {
        const int row = top + (y * BACKDROP_SAMPLES + sy) * crop_height / down;
        for (int sx = 0; sx < BACKDROP_SAMPLES; sx++) {
          const int column = left + (x * BACKDROP_SAMPLES + sx) * crop_width / across;
          const uint32_t pixel = pixels[(size_t)row * (size_t)frame_width + (size_t)column];
          sum[0] += (int)(pixel >> 16 & 0xff);
          sum[1] += (int)(pixel >> 8 & 0xff);
          sum[2] += (int)(pixel & 0xff);
        }
      }
      for (int c = 0; c < 3; c++) cells[y][x][c] = sum[c] / (BACKDROP_SAMPLES * BACKDROP_SAMPLES);
    }
  }
}

static void blur_cells(int cells[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3]) {
  const int taps = BLUR_REACH * 2 + 1;
  int across[GAME_BACKDROP_HEIGHT][GAME_BACKDROP_WIDTH][3];
  for (int pass = 0; pass < BLUR_PASSES; pass++) {
    for (int y = 0; y < GAME_BACKDROP_HEIGHT; y++) {
      for (int x = 0; x < GAME_BACKDROP_WIDTH; x++) {
        for (int c = 0; c < 3; c++) {
          int sum = 0;
          for (int d = -BLUR_REACH; d <= BLUR_REACH; d++) {
            sum += cells[y][clamped(x + d, GAME_BACKDROP_WIDTH)][c];
          }
          across[y][x][c] = sum / taps;
        }
      }
    }
    for (int y = 0; y < GAME_BACKDROP_HEIGHT; y++) {
      for (int x = 0; x < GAME_BACKDROP_WIDTH; x++) {
        for (int c = 0; c < 3; c++) {
          int sum = 0;
          for (int d = -BLUR_REACH; d <= BLUR_REACH; d++) {
            sum += across[clamped(y + d, GAME_BACKDROP_HEIGHT)][x][c];
          }
          cells[y][x][c] = sum / taps;
        }
      }
    }
  }
}

static struct blend_step blend_step_of(int position, int size, int cells) {
  const int place = (position * 2 + 1) * cells * BLEND_ONE / (size * 2) - BLEND_ONE / 2;
  if (place <= 0) return (struct blend_step){0, 0};
  const int index = place / BLEND_ONE;
  if (index >= cells - 1) return (struct blend_step){cells - 2, BLEND_ONE};
  return (struct blend_step){index, place % BLEND_ONE};
}

static int add_edge(struct game_rect *edges, int count, int x, int y, int width, int height) {
  if (width <= 0 || height <= 0) return count;
  edges[count] = (struct game_rect){x, y, width, height, 0, 0, 0};
  return count + 1;
}

static int cell_start(int position, int cells, int size) {
  const int cell = (int)((long long)position * cells / size);
  return clamped(cell, cells);
}

static int cell_end(int position, int cells, int size) {
  const int cell = (int)(((long long)position * cells + size - 1) / size);
  return cell < 1 ? 1 : cell > cells ? cells : cell;
}

static int clamped(int value, int limit) {
  if (value < 0) return 0;
  return value >= limit ? limit - 1 : value;
}

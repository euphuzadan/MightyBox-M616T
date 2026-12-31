#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "lvgl.h"
#include "disk_screen.h"
#include "display.h"
#include "monotonic.h"
#include "ui_disk_screen.h"

#define FALLBACK_WIDTH 1280
#define FALLBACK_HEIGHT 720
#define LARGEST_WIDTH 1920
#define DRAW_LINES 60
#define SCREEN_FILE_VARIABLE "FREETVBOX_SCREEN_FILE"
#define SCREEN_FILE_TEXT 1024
#define POLL_SECONDS 1

typedef uint32_t word;

int ygp_layer_getScreenSize(int *width, int *height);
int ygp_layer_createGraphics(int width, int height, int flags, word *layer);
int ygp_layer_getMemory(word layer, void **buffer, word *pitch);
int ygp_layer_setShow(word layer, int show);
int ygp_layer_updateScreen(void);

static uint32_t draw_buffer[LARGEST_WIDTH * DRAW_LINES];
static uint8_t *layer_memory;
static word layer_pitch;

static int open_layer(int *width, int *height);
static lv_display_t *render(int width, int height);
static void follow_screen_file(lv_display_t *display, const char *path);
static int read_screen_file(const char *path, char *text, size_t size);
static void flush_to_layer(lv_display_t *display, const lv_area_t *area, uint8_t *pixels);

int disk_screen_main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  const int board = display_board_init();
  printf("DISK_SCREEN BOARD_INIT RC=%d\n", board);
  if (board) return 10;
  int width = 0;
  int height = 0;
  const int layer = open_layer(&width, &height);
  printf("DISK_SCREEN LAYER %dx%d RC=%d\n", width, height, layer);
  if (layer) return 20 + layer;
  lv_display_t *display = render(width, height);
  printf("DISK_SCREEN SHOWN\n");
  const char *screen_file = getenv(SCREEN_FILE_VARIABLE);
  if (screen_file && screen_file[0]) follow_screen_file(display, screen_file);
  for (;;) pause();
}

static void follow_screen_file(lv_display_t *display, const char *path) {
  char shown[SCREEN_FILE_TEXT] = "";
  char text[SCREEN_FILE_TEXT];
  for (;;) {
    if (!read_screen_file(path, text, sizeof text) && strcmp(text, shown)) {
      snprintf(shown, sizeof shown, "%s", text);
      char *title = strchr(text, '\n');
      char *body = title ? strchr(title + 1, '\n') : NULL;
      if (title && body) {
        *body++ = 0;
        body[strcspn(body, "\n")] = 0;
        ui_disk_screen_set_text(title + 1, body);
        lv_refr_now(display);
        printf("DISK_SCREEN TEXT %s\n", title + 1);
      }
    }
    sleep(POLL_SECONDS);
  }
}

static int read_screen_file(const char *path, char *text, size_t size) {
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  const size_t got = fread(text, 1, size - 1, file);
  fclose(file);
  text[got] = 0;
  return got ? 0 : -1;
}

static int open_layer(int *width, int *height) {
  const int reported = ygp_layer_getScreenSize(width, height) == 0 && *width > 0 &&
    *width <= LARGEST_WIDTH && *height > 0;
  if (!reported) {
    *width = FALLBACK_WIDTH;
    *height = FALLBACK_HEIGHT;
  }
  word layer = 0;
  if (ygp_layer_createGraphics(*width, *height, 0, &layer) != 0 || !layer) return 1;
  void *memory = NULL;
  if (ygp_layer_getMemory(layer, &memory, &layer_pitch) != 0 || !memory) return 2;
  if (layer_pitch < (word)*width * 4) return 3;
  layer_memory = memory;
  ygp_layer_setShow(layer, 1);
  return 0;
}

static lv_display_t *render(int width, int height) {
  lv_init();
  lv_tick_set_cb(monotonic_lvgl_tick);
  lv_display_t *display = lv_display_create(width, height);
  lv_display_set_color_format(display, LV_COLOR_FORMAT_ARGB8888);
  lv_display_set_buffers(display, draw_buffer, NULL, (uint32_t)(width * DRAW_LINES * 4),
    LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(display, flush_to_layer);
  ui_disk_screen_create(lv_screen_active(), height);
  if (getenv(SCREEN_FILE_VARIABLE)) ui_disk_screen_set_text("Uninstalling MightyBox",
    "Don't unplug the box.");
  lv_refr_now(display);
  return display;
}

static void flush_to_layer(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
  const int width = lv_area_get_width(area);
  for (int y = area->y1; y <= area->y2; y++) {
    uint32_t *target = (uint32_t *)(layer_memory + (size_t)y * layer_pitch) + area->x1;
    const uint32_t *source = (const uint32_t *)(pixels + (size_t)(y - area->y1) * width * 4);
    for (int x = 0; x < width; x++) target[x] = source[x] | 0xff000000U;
  }
  if (lv_display_flush_is_last(display)) ygp_layer_updateScreen();
  lv_display_flush_ready(display);
}

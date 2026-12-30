#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_kids.h"
#include "ui_kids_art.h"
#include "ui_kids_still.h"

#define WIDTH MENU_PANEL_WIDTH
#define HEIGHT MENU_PANEL_HEIGHT
#define CORNER MENU_PANEL_CORNER
#define BAR_HEIGHT ui_px(72)
#define BAR_PAD ui_px(30)
#define WORD_GAP ui_px(12)
#define KEY_CORNER ui_px(8)
#define KEY_PAD_X ui_px(13)
#define KEY_PAD_Y ui_px(3)
#define LINE_GAP ui_px(8)
#define SPAN_LIMIT 4
#define WHOLE_WEIGHT 256

struct span {
  int first;
  int count;
  uint32_t weights[SPAN_LIMIT];
};

static uint32_t *pixels;
static lv_image_dsc_t image;
static lv_obj_t *picture;
static lv_obj_t *bar;
static lv_obj_t *nothing;

static void build_bar(lv_obj_t *panel);
static void build_nothing(lv_obj_t *panel);
static uint32_t *photograph(lv_obj_t *screen);
static int shrink(const uint32_t *whole, uint32_t *small, int tint_percent);
static struct span *spans_between(int from, int to);
static struct span span_of(int index, int from, int to);
static void shrink_row(const uint32_t *row, const struct span *columns, uint32_t *red_blue,
  uint32_t *green);
static void fill_shades(uint8_t shades[3][256], int tint_percent);
static void set_shown(lv_obj_t *object, int shown);

void ui_kids_still_create(lv_obj_t *panel) {
  lv_obj_set_size(panel, WIDTH, HEIGHT);
  lv_obj_set_style_radius(panel, CORNER, 0);
  picture = lv_image_create(panel);
  ui_menu_frame(panel, HEIGHT);
  build_bar(panel);
  build_nothing(panel);
  ui_kids_still_say(UI_KIDS_STILL_OPENS);
}

int ui_kids_still_take(lv_obj_t *screen, int tint_percent) {
  const uint32_t begun = lv_tick_get();
  uint32_t *whole = photograph(screen);
  const uint32_t drawn = lv_tick_get();
  uint32_t *small = malloc((size_t)WIDTH * (size_t)HEIGHT * sizeof *small);
  const int failed = !whole || !small || shrink(whole, small, tint_percent);
  free(whole);
  ui_kids_still_forget();
  if (failed) {
    free(small);
    return 1;
  }
  ui_kids_round_corners(small, WIDTH, HEIGHT, CORNER);
  pixels = small;
  ui_describe_argb(&image, pixels, WIDTH, HEIGHT);
  lv_image_set_src(picture, &image);
  printf("FREETVBOXD KIDS PICTURE_BESIDE_MENU MS=%u DRAWN_MS=%u SIZE=%dx%d\n",
    (unsigned)(lv_tick_get() - begun), (unsigned)(drawn - begun), WIDTH, HEIGHT);
  return 0;
}

void ui_kids_still_say(enum ui_kids_still_words words) {
  set_shown(bar, words == UI_KIDS_STILL_OPENS);
  set_shown(nothing, words == UI_KIDS_STILL_NOTHING);
}

void ui_kids_still_forget(void) {
  if (!pixels) return;
  lv_image_set_src(picture, NULL);
  lv_image_cache_drop(&image);
  free(pixels);
  pixels = NULL;
}

int ui_kids_still_held(void) {
  return pixels != NULL;
}

static void build_bar(lv_obj_t *panel) {
  bar = lv_obj_create(panel);
  lv_obj_remove_style_all(bar);
  lv_obj_set_size(bar, LV_SIZE_CONTENT, BAR_HEIGHT);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_90, 0);
  lv_obj_set_style_pad_hor(bar, BAR_PAD, 0);
  lv_obj_set_style_pad_column(bar, WORD_GAP, 0);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_text(bar, ui_fonts.section, COLOUR_TEXT_1, "Press");
  lv_obj_t *key = lv_obj_create(bar);
  lv_obj_remove_style_all(key);
  lv_obj_set_size(key, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(key, lv_color_hex(COLOUR_MENU_FRAME), 0);
  lv_obj_set_style_bg_opa(key, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(key, KEY_CORNER, 0);
  lv_obj_set_style_pad_hor(key, KEY_PAD_X, 0);
  lv_obj_set_style_pad_ver(key, KEY_PAD_Y, 0);
  ui_text(key, ui_fonts.section, COLOUR_TEXT_1, "OK");
  ui_text(bar, ui_fonts.section, COLOUR_TEXT_1, "to open Kids");
  lv_obj_center(bar);
}

static void build_nothing(lv_obj_t *panel) {
  nothing = lv_obj_create(panel);
  lv_obj_remove_style_all(nothing);
  lv_obj_set_size(nothing, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(nothing, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(nothing, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(nothing, LINE_GAP, 0);
  ui_text(nothing, ui_fonts.title, COLOUR_TEXT_1, UI_KIDS_NOTHING_CHOSEN " for Kids");
  ui_text(nothing, ui_fonts.body, COLOUR_TEXT_2, UI_KIDS_WHERE_TO_CHOOSE);
  lv_obj_center(nothing);
}

static uint32_t *photograph(lv_obj_t *screen) {
  const uint32_t row_bytes = (uint32_t)SCREEN_WIDTH * sizeof(uint32_t);
  const uint32_t size = row_bytes * (uint32_t)SCREEN_HEIGHT;
  uint32_t *whole = malloc(size);
  if (!whole) return NULL;
  lv_draw_buf_t buffer;
  lv_draw_buf_init(&buffer, (uint32_t)SCREEN_WIDTH, (uint32_t)SCREEN_HEIGHT,
    LV_COLOR_FORMAT_ARGB8888, row_bytes, whole, size);
  if (lv_snapshot_take_to_draw_buf(screen, LV_COLOR_FORMAT_ARGB8888, &buffer) == LV_RESULT_OK) {
    return whole;
  }
  free(whole);
  return NULL;
}

static int shrink(const uint32_t *whole, uint32_t *small, int tint_percent) {
  uint8_t shades[3][256];
  struct span *columns = spans_between(SCREEN_WIDTH, WIDTH);
  uint32_t *sums = malloc((size_t)WIDTH * 4 * sizeof *sums);
  const int failed = !columns || !sums;
  fill_shades(shades, tint_percent);
  for (int y = 0; !failed && y < HEIGHT; y++) {
    const struct span rows = span_of(y, SCREEN_HEIGHT, HEIGHT);
    uint32_t *red_blue = sums;
    uint32_t *green = sums + WIDTH;
    uint32_t *row_red_blue = green + WIDTH;
    uint32_t *row_green = row_red_blue + WIDTH;
    memset(sums, 0, (size_t)WIDTH * 2 * sizeof *sums);
    for (int i = 0; i < rows.count; i++) {
      shrink_row(whole + (size_t)(rows.first + i) * (size_t)SCREEN_WIDTH, columns, row_red_blue,
        row_green);
      for (int x = 0; x < WIDTH; x++) {
        red_blue[x] += row_red_blue[x] * rows.weights[i];
        green[x] += row_green[x] * rows.weights[i];
      }
    }
    for (int x = 0; x < WIDTH; x++) {
      small[y * WIDTH + x] = 0xff000000U | (uint32_t)shades[2][red_blue[x] >> 24] << 16 |
        (uint32_t)shades[1][green[x] >> 8 & 0xff] << 8 | shades[0][red_blue[x] >> 8 & 0xff];
    }
  }
  free(columns);
  free(sums);
  return failed;
}

static struct span *spans_between(int from, int to) {
  struct span *spans = malloc((size_t)to * sizeof *spans);
  for (int i = 0; spans && i < to; i++) spans[i] = span_of(i, from, to);
  return spans;
}

static struct span span_of(int index, int from, int to) {
  const int start = index * from;
  const int end = start + from;
  struct span span = {.first = start / to};
  uint32_t given = 0;
  for (int at = span.first; at * to < end && span.count < SPAN_LIMIT; at++) {
    const int covered = LV_MIN(end, (at + 1) * to) - start;
    const uint32_t until = (uint32_t)((covered * WHOLE_WEIGHT + from / 2) / from);
    span.weights[span.count++] = until - given;
    given = until;
  }
  return span;
}

static void shrink_row(const uint32_t *row, const struct span *columns, uint32_t *red_blue,
  uint32_t *green) {
  for (int x = 0; x < WIDTH; x++) {
    const struct span *span = &columns[x];
    uint32_t both = 0;
    uint32_t middle = 0;
    for (int i = 0; i < span->count; i++) {
      const uint32_t pixel = row[span->first + i];
      both += (pixel & 0xff00ffU) * span->weights[i];
      middle += (pixel >> 8 & 0xffU) * span->weights[i];
    }
    red_blue[x] = both >> 8 & 0xff00ffU;
    green[x] = middle >> 8;
  }
}

static void fill_shades(uint8_t shades[3][256], int tint_percent) {
  for (int part = 0; part < 3; part++) {
    const int dark = COLOUR_BG >> (8 * part) & 0xff;
    for (int lit = 0; lit < 256; lit++) {
      shades[part][lit] = (uint8_t)((lit * (100 - tint_percent) + dark * tint_percent + 50) / 100);
    }
  }
}

static void set_shown(lv_obj_t *object, int shown) {
  if (shown) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

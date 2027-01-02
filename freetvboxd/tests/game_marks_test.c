#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define COUNT(list) ((int)(sizeof(list) / sizeof *(list)))
#define NAME_TEXT 32
#define OPAQUE 0xff000000U
#define FENCE_PARTS UI_FENCE_MARKS_PER_KIND

struct wanted {
  enum ui_game_mark mark;
  const char *cell;
};

static const struct atlas {
  const char *game;
  struct wanted wanted[8];
} atlases[] = {
  {"snake", {{UI_MARK_LIFE, "snake-life"}, {UI_MARK_LIFE_LOST, "snake-life-used"},
    {UI_MARK_CHIP, "snake-rival"}, {UI_MARK_BUMPER, "snake-bumper"},
    {UI_MARK_BUMPER_USED, "snake-bumper-used"}, {UI_MARK_UNLIMITED, "snake-unlimited"}}},
  {"tennis", {{UI_MARK_LIFE, "tennis-smash"}, {UI_MARK_LIFE_LOST, "tennis-smash-used"},
    {UI_MARK_CHIP, "tennis-ball"}, {UI_MARK_UNLIMITED, "tennis-unlimited"}}},
  {"bricks", {{UI_MARK_LIFE, "bricks-life"}, {UI_MARK_LIFE_LOST, "bricks-life-used"},
    {UI_MARK_CHIP, "bricks-ball"}, {UI_MARK_UNLIMITED, "bricks-unlimited"}}},
  {"runner", {{UI_MARK_SHIELD, "shield-mark"}, {UI_MARK_LIFE, "runner-life"},
    {UI_MARK_LIFE_LOST, "runner-life-used"}, {UI_MARK_UNLIMITED, "runner-unlimited"}}},
  {"golf", {{UI_MARK_STAR, "golf-star"}, {UI_MARK_STAR_EMPTY, "golf-star-used"},
    {UI_MARK_GAUGE_FRAME, "golf-gauge-frame"}, {UI_MARK_GAUGE_FILL, "golf-gauge-fill"},
    {UI_MARK_GAUGE_MARKER, "golf-gauge-marker"}}},
  {"racer", {{UI_MARK_LIFE, "racer-life"}, {UI_MARK_LIFE_LOST, "racer-life-used"},
    {UI_MARK_SHIELD, "racer-shield"}, {UI_MARK_UNLIMITED, "racer-unlimited"}}},
};
static const char *const fence_kinds[UI_FENCE_KINDS] = {"electric", "fire", "stone"};
static const char *const fence_parts[FENCE_PARTS] = {
  "hud", "hud-warn", "post-live", "post-warn", "live-1", "live-2", "live-3", "live-4",
  "live-1v", "live-2v", "live-3v", "live-4v", "warn-1", "warn-2", "warn-1v", "warn-2v",
};
static char names[UI_COVER_IMAGES][NAME_TEXT];
static uint32_t pixels[UI_COVER_IMAGES];
static struct ui_game_cover sprites;
static int failures;

static void check_atlas(int game);
static int read_cells(const char *game);
static void check_fences(void);
static void check_mark(enum ui_game_mark mark, const char *cell);
static int marks_kept(void);

int main(void) {
  for (int game = 0; game < COUNT(atlases); game++) check_atlas(game);
  ui_game_marks_forget();
  if (!failures) printf("game_marks_test: all passed\n");
  return failures ? 1 : 0;
}

static void check_atlas(int game) {
  const struct wanted *const wanted = atlases[game].wanted;
  const int fences = game ? 0 : UI_FENCE_KINDS * FENCE_PARTS;
  int count = 0;
  if (read_cells(atlases[game].game)) {
    printf("FAIL game marks: no cells for %s\n", atlases[game].game);
    failures++;
    return;
  }
  ui_game_marks_keep(game, &sprites);
  for (; count < COUNT(atlases[game].wanted) && wanted[count].cell; count++) {
    check_mark(wanted[count].mark, wanted[count].cell);
  }
  if (fences) check_fences();
  if (marks_kept() == count + fences) return;
  printf("FAIL game marks: %s keeps %d marks, not %d\n", atlases[game].game, marks_kept(),
    count + fences);
  failures++;
}

static int read_cells(const char *game) {
  char path[64];
  char line[128];
  snprintf(path, sizeof path, "ui/art/sprites/%s.txt", game);
  memset(&sprites, 0, sizeof sprites);
  FILE *file = fopen(path, "r");
  if (!file) return 1;
  while (fgets(line, sizeof line, file) && sprites.image_count < UI_COVER_IMAGES) {
    const int cell = sprites.image_count;
    if (sscanf(line, "%31s", names[cell]) != 1 || !strcmp(names[cell], "alpha")) continue;
    pixels[cell] = OPAQUE | (uint32_t)cell;
    sprites.images[cell].pixels = &pixels[cell];
    sprites.images[cell].width = 1;
    sprites.images[cell].height = 1;
    sprites.image_count++;
  }
  fclose(file);
  return !sprites.image_count;
}

static void check_fences(void) {
  for (int kind = 0; kind < UI_FENCE_KINDS; kind++) {
    for (int part = 0; part < FENCE_PARTS; part++) {
      char cell[NAME_TEXT];
      snprintf(cell, sizeof cell, "snake-%s-%s", fence_kinds[kind], fence_parts[part]);
      check_mark(UI_FENCE_MARK(kind, part), cell);
    }
  }
}

static void check_mark(enum ui_game_mark mark, const char *cell) {
  const lv_image_dsc_t *const image = ui_game_mark(mark);
  const char *const taken = image ? names[*(const uint32_t *)(const void *)image->data & ~OPAQUE]
    : "no cell";
  if (!strcmp(taken, cell)) return;
  printf("FAIL game marks: %s takes %s\n", cell, taken);
  failures++;
}

static int marks_kept(void) {
  int kept = 0;
  for (int mark = 0; mark < UI_MARKS; mark++) kept += ui_game_mark((enum ui_game_mark)mark) != NULL;
  return kept;
}

void ui_describe_argb(lv_image_dsc_t *image, const uint32_t *source, int width, int height) {
  image->header.w = (uint32_t)width;
  image->header.h = (uint32_t)height;
  image->data = (const uint8_t *)source;
}

void lv_image_cache_drop(const void *source) {
  (void)source;
}

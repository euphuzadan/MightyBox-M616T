#include "racer_effects.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg_decode.h"
#include "sprite_sheet.h"

#define BLACK 0x000000U
#define WHITE 0xffffffU
#define FULL_TURN 6.2831853f
#define HALF_TURN 3.1415927f
#define GRAIN_CORNERS 5
#define WALL_SHARE 0.7f
#define WALL_REACH 1.1f
#define WALL_TINT 70
#define WALL_SHADE 60
#define WALL_LIT_SHARE 0.6f
#define STREAKS 24
#define ASPHALT_SHARE 0.035f
#define CRUMBS 10
#define ROCKS 18
#define TOOTH_UNITS 0.09f
#define TOOTH_REACH 3.4f
#define ROAD_UNITS 1.12f
#define DROP_BITS 12
#define MASK_MOST 64
#define PEBBLE_PX 32
#define PEBBLE_LOOKS 6
#define TOOTH_WIDE 48
#define TOOTH_TALL 24
#define TOOTH_LOOKS 4
#define PUFF_PX 64
#define DROP_PX 16
#define LIGHT_SHARE 90
#define ALPHA_ONE 0x1000000U
#define NAME_LIMIT 24
#define PUFF_LOOKS 3
#define CHUNK_LOOKS 8
#define PUFF_SPAWN_MS 110
#define PUFF_FRAME_MS 140
#define PUFF_CAR_SHARE 0.65f
#define WALL_TILE_UNITS 2.4f
#define WALL_LIT_DEPTH 0.05f
#define WALL_LIT_KEEP 190
#define WALL_SHADOW_KEEP 150.0f
#define WALL_SHADOW_DEPTH 0.5f
#define LIP_UNITS 0.08f
#define LIP_SIZE 0.04f
#define GRAIN_CHUNK_SCALE 1.4f
#define DOME_HALF 0.4527f
#define DOME_BASE 0.884f
#define DOME_RISE 0.804f
#define DOME_WIDER 1.025f
#define DOME_TALLER 1.171f
#define DOME_LIFT 1.194f
#define DOME_SQUARENESS 2.8f

struct grit_style {
  int puffs;
  int grains;
  int life_ms;
  float lift;
  float reach;
  int dust_opacity;
  float fleck_share;
  int round;
};

enum chunk_kind { CHUNK_ROCK, CHUNK_ASPHALT, CHUNK_EARTH, CHUNK_GRANITE, CHUNK_KINDS };

struct painted {
  int ready;
  struct sprite_sheet sheet;
  const struct sprite_image *domes[RACER_DOME_LOOKS];
  struct sprite_image fitted_domes[RACER_DOME_LOOKS];
  const struct sprite_image *dome_breaks[RACER_DOME_BREAK_LOOKS];
  const struct sprite_image *puffs[RACER_GRITS][PUFF_LOOKS];
  const struct sprite_image *chunks[CHUNK_KINDS][CHUNK_LOOKS];
  const struct sprite_image *strips[2];
  const struct sprite_image *walls[2];
  const struct sprite_image *dives[RACER_DIVE_FRAMES];
  float puff_widest;
};

struct cell_place {
  struct sprite_area area;
  int mirror;
  int shade;
};

struct mask {
  int width;
  int height;
  uint8_t alpha[MASK_MOST * MASK_MOST];
};

struct mask_place {
  struct sprite_area area;
  uint32_t colour;
  int opacity;
  int flip;
};

struct bit {
  float x;
  float y;
  float radius;
  float turn;
  uint32_t seed;
};

const struct racer_grit_colours racer_grit_looks[RACER_GRITS] = {
  [RACER_GRIT_SAND] = {0xe2c08a, 0xc79a5c, 0xf3ddb0, 0x9c7444},
  [RACER_GRIT_SPRAY] = {0xdff1fb, 0xb9e2f6, 0xffffff, 0x8cc8ea},
  [RACER_GRIT_DIRT] = {0x9a7a58, 0x6b4a2e, 0xa7865c, 0x4f7a32},
  [RACER_GRIT_GRAVEL] = {0xa4a8ad, 0x6d7278, 0xc4c8cc, 0x4c5157},
  [RACER_GRIT_SNOW] = {0xf2f7fb, 0xdde8f1, 0xffffff, 0xb8c9d8},
  [RACER_GRIT_SMOKE] = {0xe4e7ea, 0xe4e7ea, 0xe4e7ea, 0xe4e7ea},
};

static const struct grit_style styles[RACER_GRITS] = {
  [RACER_GRIT_SAND] = {4, 12, 520, 1.0f, 1.0f, 200, 0.25f, 0},
  [RACER_GRIT_SPRAY] = {3, 16, 440, 1.8f, 1.3f, 150, 0.35f, 1},
  [RACER_GRIT_DIRT] = {4, 12, 500, 1.0f, 0.9f, 190, 0.4f, 0},
  [RACER_GRIT_GRAVEL] = {3, 12, 440, 0.8f, 0.9f, 170, 0.3f, 0},
  [RACER_GRIT_SNOW] = {4, 12, 540, 1.2f, 1.1f, 210, 0.3f, 1},
  [RACER_GRIT_SMOKE] = {9, 0, 540, 1.0f, 1.0f, 230, 0.0f, 0},
};

static const char *const puff_names[RACER_GRITS] = {
  [RACER_GRIT_SAND] = "sand", [RACER_GRIT_SPRAY] = "spray", [RACER_GRIT_DIRT] = "dirt",
  [RACER_GRIT_GRAVEL] = "gravel", [RACER_GRIT_SNOW] = "snow",
  [RACER_GRIT_SMOKE] = "gravel"};
static const char *const chunk_names[CHUNK_KINDS] = {"rock", "asphalt", "earth", "granite"};
static struct painted painted;
static struct mask pebbles[PEBBLE_LOOKS];
static struct mask pebble_lights[PEBBLE_LOOKS];
static struct mask teeth[TOOTH_LOOKS];
static struct mask puff_mask;
static struct mask drop_mask;
static int masks_ready;

static int cut_painted(const uint8_t *bytes, size_t size, const char *cells);
static int find_painted(void);
static void find_shields(void);
static void fit_domes(void);
static struct sprite_point dome_source(const struct sprite_image *from, struct sprite_point at);
static float dome_bulge(float across, float up);
static void kick_painted(const struct sprite_frame *frame, const struct racer_kick *kick);
static int draw_painted_wall(const struct sprite_frame *frame, const struct racer_pit *pit);
static void lip_painted(const struct sprite_frame *frame, const struct racer_pit *pit);
static void chunk_painted(const struct sprite_frame *frame, const struct bit *bit, int kind,
  int shade);
static void draw_cell(const struct sprite_frame *frame, const struct sprite_image *image,
  const struct cell_place *place);
static uint32_t darker(uint32_t pixel, uint32_t keep);
static uint32_t wall_light(float down);
static int grit_chunk(enum racer_grit grit);
static int pit_painted(const struct racer_pit *pit);
static void kick_puff(const struct sprite_frame *frame, const struct racer_kick *kick,
  uint32_t seed, float t);
static void kick_grain(const struct sprite_frame *frame, const struct racer_kick *kick,
  uint32_t seed, float t);
static void draw_wall(const struct sprite_frame *frame, const struct racer_pit *pit);
static void draw_streaks(const struct sprite_frame *frame, const struct racer_pit *pit);
static void draw_overhang(const struct sprite_frame *frame, const struct racer_pit *pit,
  float top);
static void draw_rocks(const struct sprite_frame *frame, const struct racer_pit *pit);
static void draw_crumbs(const struct sprite_frame *frame, const struct racer_pit *pit);
static void draw_lip(const struct sprite_frame *frame, const struct racer_pit *pit);
static void draw_bit(const struct sprite_frame *frame, const struct bit *bit, uint32_t colour,
  int opacity, int detailed);
static void draw_drop(const struct sprite_frame *frame, const struct bit *bit,
  const float tail[2], uint32_t colour, uint32_t light, int opacity, int detailed);
static void draw_puff(const struct sprite_frame *frame, float x, float y, float radius,
  uint32_t colour, int opacity, int detailed);
static void fill_rows(const struct sprite_frame *frame, float from, float to, float left,
  float right, uint32_t colour, int opacity);
static void make_masks(void);
static void shape_mask(struct mask *mask, int width, int height,
  void (*shape)(const struct sprite_frame *frame, int look), int look);
static void pebble_shape(const struct sprite_frame *frame, int look);
static void pebble_light_shape(const struct sprite_frame *frame, int look);
static void tooth_shape(const struct sprite_frame *frame, int look);
static void puff_shape(const struct sprite_frame *frame, int look);
static void drop_shape(const struct sprite_frame *frame, int look);
static void draw_mask(const struct sprite_frame *frame, const struct mask *mask,
  const struct mask_place *place);
static int clamp_to(int value, int most);
static float cycle_share(int clock_ms, int period_ms, uint32_t seed, uint32_t *cycle);
static float noise(uint32_t seed);
static uint32_t mix(uint32_t colour, uint32_t toward, int share);

int racer_effects_load(const uint8_t *bytes, size_t size, const char *cells) {
  racer_effects_free();
  const int failed = !bytes || !cells || cut_painted(bytes, size, cells) || find_painted();
  if (!failed) find_shields();
  if (!failed) fit_domes();
  if (failed) racer_effects_free();
  painted.ready = !failed;
  return failed;
}

void racer_effects_free(void) {
  for (int look = 0; look < RACER_DOME_LOOKS; look++) {
    sprite_image_free(&painted.fitted_domes[look]);
  }
  sprite_sheet_free(&painted.sheet);
  memset(&painted, 0, sizeof painted);
}

int racer_effects_dive(const struct sprite_frame *frame, const struct racer_dive *dive) {
  if (!painted.ready) return 0;
  const int look = dive->look < 0 ? 0 : dive->look >= RACER_DIVE_FRAMES ? RACER_DIVE_FRAMES - 1
    : dive->look;
  const struct sprite_image *image = painted.dives[look];
  const float scale = dive->car_width / (float)painted.dives[0]->width;
  const float wide = (float)image->width * scale;
  const float tall = (float)image->height * scale;
  const struct cell_place place = {{dive->centre - wide / 2, dive->bottom - tall, wide, tall}, 0,
    dive->dim};
  draw_cell(frame, image, &place);
  return 1;
}

const struct sprite_image *racer_effects_strip(int ice) {
  return painted.ready ? painted.strips[ice ? 1 : 0] : NULL;
}

static int cut_painted(const uint8_t *bytes, size_t size, const char *cells) {
  static struct sprite_layout layout;
  if (sprite_layout_parse(cells, &layout)) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(&painted.sheet, atlas, width, height, &layout, 1.0f);
  free(atlas);
  return failed;
}

static int find_painted(void) {
  char name[NAME_LIMIT];
  for (int grit = 0; grit < RACER_GRITS; grit++) {
    for (int look = 0; look < PUFF_LOOKS; look++) {
      snprintf(name, sizeof name, "puff-%s-%d", puff_names[grit], look + 1);
      painted.puffs[grit][look] = sprite_sheet_find(&painted.sheet, name);
      if (!painted.puffs[grit][look]) return 1;
      painted.puff_widest = fmaxf(painted.puff_widest, (float)painted.puffs[grit][look]->width);
    }
  }
  for (int kind = 0; kind < CHUNK_KINDS; kind++) {
    for (int look = 0; look < CHUNK_LOOKS; look++) {
      snprintf(name, sizeof name, "chunk-%s-%d", chunk_names[kind], look + 1);
      painted.chunks[kind][look] = sprite_sheet_find(&painted.sheet, name);
      if (!painted.chunks[kind][look]) return 1;
    }
  }
  painted.strips[0] = sprite_sheet_find(&painted.sheet, "strip-sand");
  painted.strips[1] = sprite_sheet_find(&painted.sheet, "strip-ice");
  painted.walls[0] = sprite_sheet_find(&painted.sheet, "wall-earth");
  painted.walls[1] = sprite_sheet_find(&painted.sheet, "wall-rock");
  for (int look = 0; look < RACER_DIVE_FRAMES; look++) {
    snprintf(name, sizeof name, "dive-%d", look + 1);
    painted.dives[look] = sprite_sheet_find(&painted.sheet, name);
    if (!painted.dives[look]) return 1;
  }
  return !painted.strips[0] || !painted.strips[1] || !painted.walls[0] || !painted.walls[1];
}

static void find_shields(void) {
  char name[NAME_LIMIT];
  for (int look = 0; look < RACER_DOME_LOOKS; look++) {
    snprintf(name, sizeof name, "shield-dome-%d", look + 1);
    painted.domes[look] = sprite_sheet_find(&painted.sheet, name);
  }
  for (int look = 0; look < RACER_DOME_BREAK_LOOKS; look++) {
    snprintf(name, sizeof name, "shield-break-%d", look + 1);
    painted.dome_breaks[look] = sprite_sheet_find(&painted.sheet, name);
  }
}

static void fit_domes(void) {
  for (int look = 0; look < RACER_DOME_LOOKS; look++) {
    const struct sprite_image *dome = painted.domes[look];
    struct sprite_image *fitted = &painted.fitted_domes[look];
    if (!dome) continue;
    const int width = (int)lroundf((float)dome->width * DOME_WIDER);
    const int height = (int)lroundf((float)dome->height * DOME_TALLER);
    if (!sprite_image_warp(fitted, dome, width, height, dome_source)) painted.domes[look] = fitted;
  }
}

static struct sprite_point dome_source(const struct sprite_image *from, struct sprite_point at) {
  const float across = (at.x - 0.5f) / DOME_HALF;
  const float below_top = at.y * DOME_TALLER;
  const float base = DOME_BASE * DOME_LIFT;
  const float up = (base - below_top) / (DOME_RISE * DOME_LIFT);
  const float bulge = up > 0 ? dome_bulge(fabsf(across), up) : 1.0f;
  const float down = up > 0 ? DOME_BASE - up * bulge * DOME_RISE : DOME_BASE + below_top - base;
  return (struct sprite_point){(0.5f + across * bulge * DOME_HALF) * (float)from->width - 0.5f,
    down * (float)from->height - 0.5f};
}

static float dome_bulge(float across, float up) {
  const float squared = powf(powf(across, DOME_SQUARENESS) + powf(up, DOME_SQUARENESS),
    1.0f / DOME_SQUARENESS);
  return squared / hypotf(across, up);
}

int racer_effects_piece(const struct sprite_frame *frame, const struct racer_piece *piece) {
  if (!painted.ready) return 0;
  const int kinds[RACER_PIECE_KINDS] = {CHUNK_EARTH, CHUNK_ASPHALT};
  const int kind = piece->kind >= 0 && piece->kind < RACER_PIECE_KINDS ? kinds[piece->kind]
    : CHUNK_EARTH;
  const struct sprite_image *image = painted.chunks[kind][(uint32_t)piece->look % CHUNK_LOOKS];
  const float tall = piece->size * (float)image->height / (float)image->width;
  const struct cell_place place = {{piece->x - piece->size / 2, piece->y - tall / 2, piece->size,
    tall}, piece->look & 1, piece->dim};
  draw_cell(frame, image, &place);
  return 1;
}

const struct sprite_image *racer_effects_dome(int look) {
  return painted.ready ? painted.domes[look % RACER_DOME_LOOKS] : NULL;
}

const struct sprite_image *racer_effects_dome_break(int look) {
  if (!painted.ready || look < 0 || look >= RACER_DOME_BREAK_LOOKS) return NULL;
  return painted.dome_breaks[look];
}

static void kick_painted(const struct sprite_frame *frame, const struct racer_kick *kick) {
  const int life = PUFF_LOOKS * PUFF_FRAME_MS;
  const int since = kick->clock_ms - kick->since_ms;
  if (since < 0) return;
  const float scale = kick->size * PUFF_CAR_SHARE / painted.puff_widest;
  for (int back = life / PUFF_SPAWN_MS; back >= 0; back--) {
    const int born = (since / PUFF_SPAWN_MS - back) * PUFF_SPAWN_MS;
    const int age = since - born;
    if (born < 0 || age >= life || kick->since_ms + born > kick->until_ms) continue;
    const uint32_t seed = (uint32_t)(born / PUFF_SPAWN_MS) * 2654435761u ^
      (kick->side > 0 ? 0x9e37u : 0u);
    const float t = (float)age / (float)life;
    const struct sprite_image *image = painted.puffs[kick->grit][age / PUFF_FRAME_MS];
    const float wide = (float)image->width * scale;
    const float tall = (float)image->height * scale;
    const float ground = kick->x + kick->side * kick->size * (0.04f + 0.22f * t +
      0.08f * noise(seed));
    const float left = kick->side > 0 ? ground - wide * 0.25f : ground - wide * 0.75f;
    const float bottom = kick->y + kick->size * 0.08f * t;
    const struct cell_place place = {{left, bottom - tall, wide, tall}, kick->side < 0, kick->dim};
    draw_cell(frame, image, &place);
  }
}

static int draw_painted_wall(const struct sprite_frame *frame, const struct racer_pit *pit) {
  if (!painted.ready || !pit->detailed) return 0;
  const struct sprite_image *wall = painted.walls[pit->rock ? 1 : 0];
  const int first = (int)floorf(pit->far_y);
  const int rows = (int)ceilf(pit->wall_rows);
  const float tile = pit->far_half * WALL_TILE_UNITS;
  if (rows < 1 || tile < 1.0f) return 1;
  const float texels = (float)wall->width / tile;
  const int32_t step = (int32_t)lroundf(texels * 65536.0f);
  const float shift = fmodf(-pit->far_centre / tile, 1.0f);
  const int32_t start = (int32_t)lroundf((shift < 0 ? shift + 1.0f : shift) *
    (float)wall->width * 65536.0f);
  const int32_t span = wall->width * 65536;
  const float natural = tile * (float)wall->height / (float)wall->width;
  for (int r = 0; r < rows; r++) {
    const int y = first + r;
    if (y < 0 || y >= frame->height) continue;
    const int row = (int)((float)r * texels);
    if (row >= wall->height) break;
    const uint32_t keep = wall_light((float)r / natural) * (uint32_t)(SPRITE_FULL_OPACITY -
      pit->dim) / SPRITE_FULL_OPACITY;
    const uint32_t *source = wall->pixels + (size_t)row * (size_t)wall->width;
    uint32_t *line = frame->pixels + (size_t)y * (size_t)frame->stride;
    int32_t place = start;
    for (int x = 0; x < frame->width; x++) {
      line[x] = darker(source[place >> 16], keep) | SPRITE_OPAQUE;
      place += step;
      if (place >= span) place -= span;
    }
  }
  return 1;
}

static uint32_t wall_light(float down) {
  if (down < WALL_LIT_DEPTH) return WALL_LIT_KEEP;
  const float left = 1.0f - (down - WALL_LIT_DEPTH) / WALL_SHADOW_DEPTH;
  if (left <= 0) return 0;
  return (uint32_t)lroundf(WALL_SHADOW_KEEP * left * left);
}

static void lip_painted(const struct sprite_frame *frame, const struct racer_pit *pit) {
  const int first = (int)floorf(-TOOTH_REACH / LIP_UNITS);
  const int last = (int)ceilf(TOOTH_REACH / LIP_UNITS);
  const float room = pit->near_y - pit->far_y;
  for (int j = first; j <= last; j++) {
    const uint32_t seed = (uint32_t)(j - first) * 1543u + 71u;
    const float across = (float)j * LIP_UNITS;
    const float side = fminf(room, pit->near_half * (LIP_SIZE + LIP_SIZE * noise(seed)));
    const float x = pit->near_centre + across * pit->near_half;
    if (x + side < 0 || x - side > (float)frame->width) continue;
    const int kind = fabsf(across) <= ROAD_UNITS ? CHUNK_ASPHALT : pit->rock ? CHUNK_GRANITE
      : CHUNK_EARTH;
    const struct sprite_image *image = painted.chunks[kind][seed % CHUNK_LOOKS];
    const float tall = side * (float)image->height / (float)image->width;
    const struct cell_place place = {{x - side / 2, pit->near_y - tall * 0.55f, side, tall},
      (int)(seed >> 3 & 1u), pit->dim};
    draw_cell(frame, image, &place);
  }
}

static void chunk_painted(const struct sprite_frame *frame, const struct bit *bit, int kind,
  int shade) {
  const struct sprite_image *image = painted.chunks[kind][(uint32_t)((int)floorf(bit->turn /
    FULL_TURN * CHUNK_LOOKS) + (int)(bit->seed % CHUNK_LOOKS)) % CHUNK_LOOKS];
  const float side = bit->radius * 2.4f;
  const float tall = side * (float)image->height / (float)image->width;
  const struct cell_place place = {{bit->x - side / 2, bit->y - tall / 2, side, tall},
    (int)(bit->seed >> 5 & 1u), shade};
  draw_cell(frame, image, &place);
}

static void draw_cell(const struct sprite_frame *frame, const struct sprite_image *image,
  const struct cell_place *place) {
  const struct sprite_area area = place->area;
  if (area.width < 0.5f || area.height < 0.5f || place->shade >= SPRITE_FULL_OPACITY) return;
  const int left = clamp_to((int)floorf(area.x), frame->width);
  const int top = clamp_to((int)floorf(area.y), frame->height);
  const int right = clamp_to((int)ceilf(area.x + area.width), frame->width);
  const int bottom = clamp_to((int)ceilf(area.y + area.height), frame->height);
  const float step_x = (float)image->width / area.width;
  const float step_y = (float)image->height / area.height;
  const uint32_t keep = (uint32_t)(SPRITE_FULL_OPACITY - place->shade);
  for (int y = top; y < bottom; y++) {
    const int row = (int)(((float)y + 0.5f - area.y) * step_y);
    if (row < 0 || row >= image->height) continue;
    const uint32_t *source = image->pixels + (size_t)row * (size_t)image->width;
    uint32_t *line = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = left; x < right; x++) {
      const int column = (int)(((float)x + 0.5f - area.x) * step_x);
      if (column < 0 || column >= image->width) continue;
      const uint32_t pixel = source[place->mirror ? image->width - 1 - column : column];
      if (!pixel) continue;
      const uint32_t shaded = darker(pixel, keep) | (pixel & SPRITE_OPAQUE);
      line[x] = pixel >= SPRITE_OPAQUE ? shaded : sprite_mix(line[x], shaded);
    }
  }
}

static uint32_t darker(uint32_t pixel, uint32_t keep) {
  if (keep >= SPRITE_FULL_OPACITY) return pixel & 0x00ffffffU;
  const uint32_t red_blue = ((pixel & 0x00ff00ffU) * keep >> 8) & 0x00ff00ffU;
  const uint32_t green = ((pixel & 0x0000ff00U) * keep >> 8) & 0x0000ff00U;
  return red_blue | green;
}

int racer_effects_kick_ms(enum racer_grit grit) {
  const int splash = PUFF_LOOKS * PUFF_FRAME_MS;
  return painted.ready && styles[grit].life_ms < splash ? splash : styles[grit].life_ms;
}

void racer_effects_kick(const struct sprite_frame *frame, const struct racer_kick *kick) {
  const int splash = painted.ready && kick->detailed && kick->grit == RACER_GRIT_SPRAY;
  if (splash) kick_painted(frame, kick);
  make_masks();
  const struct grit_style *style = &styles[kick->grit];
  const int count = style->puffs + style->grains;
  const int life = style->life_ms;
  for (int i = 0; i < count; i++) {
    const int offset = (int)(((float)i + noise((uint32_t)i * 31u + 7u)) * (float)life / count);
    const int since = kick->clock_ms - kick->since_ms - offset;
    if (since < 0) continue;
    const int age = since % life;
    if (kick->clock_ms - age > kick->until_ms) continue;
    const uint32_t seed = (uint32_t)i * 2654435761u ^ (uint32_t)(since / life) * 40503u ^
      (kick->side > 0 ? 0x9e37u : 0u);
    const float t = (float)age / (float)life;
    if (i < style->puffs) kick_puff(frame, kick, seed, t);
    else if (splash) continue;
    else kick_grain(frame, kick, seed, t);
  }
}

float racer_effects_wall_rows(float far_y, float near_y, float far_half, int detailed) {
  if (painted.ready && detailed) {
    const struct sprite_image *wall = painted.walls[0];
    const float natural = far_half * WALL_TILE_UNITS * (float)wall->height / (float)wall->width;
    return fmaxf(0.0f, fminf(near_y - far_y, natural * (WALL_LIT_DEPTH + WALL_SHADOW_DEPTH)));
  }
  return fmaxf(0.0f, fminf((near_y - far_y) * WALL_SHARE, far_half * WALL_REACH));
}

void racer_effects_pit(const struct sprite_frame *frame, const struct racer_pit *pit) {
  make_masks();
  if (pit->near_y <= pit->far_y) return;
  fill_rows(frame, pit->far_y + pit->wall_rows, pit->near_y, 0, (float)frame->width, BLACK,
    SPRITE_FULL_OPACITY);
  if (draw_painted_wall(frame, pit)) {
    draw_crumbs(frame, pit);
    if (pit->near_y <= (float)frame->height + pit->near_half * 0.1f) lip_painted(frame, pit);
    return;
  }
  draw_wall(frame, pit);
  draw_rocks(frame, pit);
  draw_crumbs(frame, pit);
  draw_lip(frame, pit);
}

void racer_effects_drop(const struct sprite_frame *frame, const struct racer_drop *drop) {
  make_masks();
  const float spent = drop->spent;
  const int opacity = SPRITE_FULL_OPACITY;
  for (int i = 0; i < DROP_BITS; i++) {
    const uint32_t seed = (uint32_t)i * 7919u + 13u;
    const float side = i % 2 ? 1.0f : -1.0f;
    const float across = side * (0.4f + 0.35f * noise(seed));
    const float lag = 0.15f + 0.6f * noise(seed + 1u);
    const struct bit bit = {drop->x + across * drop->size * (1.0f + 0.3f * spent),
      drop->y - drop->size * (0.05f + 0.3f * noise(seed + 2u)) + drop->size * lag * spent,
      fmaxf(1.0f, drop->size * (0.018f + 0.022f * noise(seed + 3u))),
      noise(seed + 4u) * FULL_TURN + spent * 9.0f * (noise(seed + 5u) - 0.5f), seed};
    const uint32_t colour = noise(seed + 6u) < 0.3f ? drop->edge : drop->ground;
    if (painted.ready && drop->detailed) {
      const int kind = drop->rock ? CHUNK_GRANITE : i % 2 ? CHUNK_ROCK : CHUNK_EARTH;
      chunk_painted(frame, &bit, kind, drop->dim);
      continue;
    }
    draw_bit(frame, &bit, colour, opacity, drop->detailed);
  }
}

static void kick_puff(const struct sprite_frame *frame, const struct racer_kick *kick,
  uint32_t seed, float t) {
  const struct grit_style *style = &styles[kick->grit];
  const float size = kick->size;
  const float x = kick->x + kick->side * size * (0.06f + style->reach * 0.42f * t *
    (0.6f + 0.8f * noise(seed + 1u)));
  const float y = kick->y - size * (0.04f + 0.16f * noise(seed + 4u)) * sinf(HALF_TURN * t * 0.8f)
    + size * 0.2f * t * (0.4f + noise(seed + 2u));
  const float radius = size * (0.06f + 0.12f * sqrtf(t) * (0.7f + 0.6f * noise(seed + 3u)));
  const int opacity = style->dust_opacity;
  draw_puff(frame, x, y, radius, kick->colours.dust, opacity, kick->detailed);
}

static void kick_grain(const struct sprite_frame *frame, const struct racer_kick *kick,
  uint32_t seed, float t) {
  const struct grit_style *style = &styles[kick->grit];
  const float size = kick->size;
  const float across = kick->side * size * style->reach * (0.15f + 0.6f * noise(seed + 1u));
  const float rise = size * style->lift * (0.15f + 0.35f * noise(seed + 2u));
  const struct bit bit = {kick->x + across * t,
    kick->y - rise * 4.0f * t * (1.0f - t) + size * 0.28f * t,
    fmaxf(1.0f, size * (0.014f + 0.02f * noise(seed + 3u)) * (1.0f + 0.5f * t)),
    noise(seed + 4u) * FULL_TURN + t * 6.0f * (noise(seed + 5u) - 0.5f), seed};
  const int fleck = noise(seed + 6u) < style->fleck_share;
  const uint32_t colour = fleck ? kick->colours.fleck : kick->colours.grain;
  const int opacity = SPRITE_FULL_OPACITY;
  if (painted.ready && kick->detailed && grit_chunk(kick->grit) >= 0) {
    const struct bit chunk = {bit.x, bit.y, bit.radius * GRAIN_CHUNK_SCALE, bit.turn, bit.seed};
    chunk_painted(frame, &chunk, grit_chunk(kick->grit), kick->dim);
    return;
  }
  if (!style->round) {
    draw_bit(frame, &bit, colour, opacity, kick->detailed);
    return;
  }
  const float step = 0.04f;
  const float back = fmaxf(0.0f, t - step);
  const float tail[2] = {kick->x + across * back,
    kick->y - rise * 4.0f * back * (1.0f - back) + size * 0.28f * back};
  draw_drop(frame, &bit, tail, colour, kick->colours.light, opacity, kick->detailed);
}

static void draw_wall(const struct sprite_frame *frame, const struct racer_pit *pit) {
  const float wall = pit->wall_rows;
  const int first = (int)floorf(pit->far_y);
  const int rows = (int)ceilf(wall);
  const uint32_t earth = mix(pit->ground, BLACK, WALL_TINT);
  for (int r = 0; r < rows; r++) {
    const float k = powf(fminf(1.0f, (float)r / fmaxf(wall * WALL_LIT_SHARE, 1.0f)), 0.7f);
    const float y = (float)(first + r);
    if (k >= 1.0f) {
      fill_rows(frame, y, y + 1, 0, (float)frame->width, BLACK, SPRITE_FULL_OPACITY);
    } else if (pit->textured) {
      fill_rows(frame, y, y + 1, 0, (float)frame->width, BLACK,
        WALL_SHADE + (int)lroundf((SPRITE_FULL_OPACITY - WALL_SHADE) * k));
    } else {
      fill_rows(frame, y, y + 1, 0, (float)frame->width, mix(earth, BLACK, (int)lroundf(255 * k)),
        SPRITE_FULL_OPACITY);
    }
  }
  if (!pit->textured) draw_streaks(frame, pit);
  const float asphalt = fmaxf(1.0f, pit->far_half * ASPHALT_SHARE);
  const float road = pit->far_half * ROAD_UNITS;
  fill_rows(frame, pit->far_y, pit->far_y + asphalt, 0, (float)frame->width,
    mix(pit->ground, pit->edge, 50), SPRITE_FULL_OPACITY);
  fill_rows(frame, pit->far_y, pit->far_y + asphalt, pit->far_centre - road,
    pit->far_centre + road, pit->road, SPRITE_FULL_OPACITY);
  draw_overhang(frame, pit, pit->far_y + asphalt);
  fill_rows(frame, pit->far_y, pit->far_y + fmaxf(1.0f, asphalt * 0.35f), 0, (float)frame->width,
    pit->edge, 190);
}

static void draw_streaks(const struct sprite_frame *frame, const struct racer_pit *pit) {
  const float wall = pit->wall_rows;
  if (wall < 3) return;
  for (int i = 0; i < STREAKS; i++) {
    const uint32_t seed = (uint32_t)i * 8167u + 5u;
    const float across = -TOOTH_REACH + 2 * TOOTH_REACH * noise(seed);
    const float wide = fmaxf(1.0f, pit->far_half * (0.015f + 0.05f * noise(seed + 1u)));
    const float tall = wall * (0.3f + 0.7f * noise(seed + 2u));
    const int light = noise(seed + 3u) < 0.45f;
    const struct sprite_rect streak = {(int)lroundf(pit->far_centre + across * pit->far_half),
      (int)lroundf(pit->far_y), (int)lroundf(wide), (int)lroundf(tall)};
    const int radius = streak.width / 2;
    if (light) sprite_fill_rounded_blend(frame, streak, radius, pit->edge, 45);
    else sprite_fill_rounded_blend(frame, streak, radius, BLACK, 110);
  }
}

static void draw_overhang(const struct sprite_frame *frame, const struct racer_pit *pit,
  float top) {
  const int first = (int)floorf(-TOOTH_REACH / TOOTH_UNITS);
  const int last = (int)ceilf(TOOTH_REACH / TOOTH_UNITS);
  for (int j = first; j <= last; j++) {
    const uint32_t seed = (uint32_t)(j - first) * 2741u + 19u;
    const float across = (float)j * TOOTH_UNITS;
    const float left = pit->far_centre + (across - TOOTH_UNITS * 0.55f) * pit->far_half;
    const float right = pit->far_centre + (across + TOOTH_UNITS * 0.55f) * pit->far_half;
    if (right < 0 || left > (float)frame->width) continue;
    const float hang = pit->far_half * (0.01f + 0.035f * noise(seed));
    const uint32_t base = fabsf(across) <= ROAD_UNITS ? pit->road : mix(pit->ground, BLACK, 60);
    if (pit->detailed) {
      const struct mask_place place = {{left, top - 1, right - left, hang + 1}, base,
        SPRITE_FULL_OPACITY, 1};
      draw_mask(frame, &teeth[(uint32_t)(j - first) % TOOTH_LOOKS], &place);
    } else {
      const struct sprite_rect block = {(int)lroundf(left), (int)lroundf(top - 1),
        (int)lroundf(right - left), (int)lroundf(hang * 0.6f) + 1};
      sprite_fill_blend(frame, block, base, SPRITE_FULL_OPACITY);
    }
  }
}

static void draw_rocks(const struct sprite_frame *frame, const struct racer_pit *pit) {
  const float wall = pit->wall_rows;
  if (wall < 3) return;
  for (int i = 0; i < ROCKS; i++) {
    const uint32_t seed = (uint32_t)i * 6151u + 101u;
    const float across = -TOOTH_REACH + 2 * TOOTH_REACH * noise(seed);
    const float down = 0.12f + 0.7f * noise(seed + 1u);
    const struct bit bit = {pit->far_centre + across * pit->far_half, pit->far_y + down * wall,
      fmaxf(1.0f, pit->far_half * (0.02f + 0.035f * noise(seed + 2u))),
      noise(seed + 3u) * FULL_TURN, seed};
    const uint32_t base = noise(seed + 4u) < 0.5f ? pit->edge : pit->ground;
    draw_bit(frame, &bit, mix(base, BLACK, 90 + (int)lroundf(150.0f * down)),
      SPRITE_FULL_OPACITY, pit->detailed);
  }
}

static void draw_crumbs(const struct sprite_frame *frame, const struct racer_pit *pit) {
  if (pit->near_y > (float)frame->height + pit->near_half * 0.1f) return;
  const float reach = fminf(pit->near_y - pit->far_y, pit->near_half * 0.08f);
  for (int i = 0; i < CRUMBS; i++) {
    const uint32_t seed = (uint32_t)i * 3307u + 29u;
    uint32_t cycle = 0;
    const float t = cycle_share(pit->clock_ms, 700 + (int)(400.0f * noise(seed)), seed + 1u,
      &cycle);
    const uint32_t crumb_seed = seed ^ cycle * 197u;
    const float across = -TOOTH_REACH + 2 * TOOTH_REACH * noise(crumb_seed + 2u);
    const struct bit bit = {pit->near_centre + across * pit->near_half,
      pit->near_y - reach * (1.0f - t * t),
      fmaxf(1.0f, pit->near_half * (0.008f + 0.01f * noise(crumb_seed + 3u))),
      noise(crumb_seed + 4u) * FULL_TURN + t * 4.0f, crumb_seed};
    if (bit.y + bit.radius >= pit->near_y) continue;
    const uint32_t base = fabsf(across) <= ROAD_UNITS ? pit->road : pit->ground;
    if (pit_painted(pit)) {
      chunk_painted(frame, &bit, fabsf(across) <= ROAD_UNITS ? CHUNK_ASPHALT : CHUNK_EARTH,
        pit->dim);
      continue;
    }
    draw_bit(frame, &bit, mix(base, pit->edge, 60), SPRITE_FULL_OPACITY, pit->detailed);
  }
}

static void draw_lip(const struct sprite_frame *frame, const struct racer_pit *pit) {
  if (pit->near_y > (float)frame->height + pit->near_half * 0.1f) return;
  const int first = (int)floorf(-TOOTH_REACH / TOOTH_UNITS);
  const int last = (int)ceilf(TOOTH_REACH / TOOTH_UNITS);
  const float room = pit->near_y - pit->far_y;
  for (int j = first; j <= last; j++) {
    const uint32_t seed = (uint32_t)(j - first) * 1543u + 71u;
    const float across = (float)j * TOOTH_UNITS;
    const float left = pit->near_centre + (across - TOOTH_UNITS * 0.55f) * pit->near_half;
    const float right = pit->near_centre + (across + TOOTH_UNITS * 0.55f) * pit->near_half;
    if (right < 0 || left > (float)frame->width) continue;
    const float tall = fminf(room, pit->near_half * (0.012f + 0.04f * noise(seed)));
    const float y = pit->near_y;
    const uint32_t base = fabsf(across) <= ROAD_UNITS ? pit->road : pit->ground;
    const uint32_t colour = mix(base, BLACK, 30);
    if (pit->detailed) {
      const struct mask *tooth = &teeth[(uint32_t)(j - first) % TOOTH_LOOKS];
      const struct mask_place rim = {{left, y - tall - 1.5f, right - left, tall + 2.5f},
        mix(base, pit->edge, 120), SPRITE_FULL_OPACITY, 0};
      const struct mask_place body = {{left, y - tall, right - left, tall + 1}, colour,
        SPRITE_FULL_OPACITY, 0};
      draw_mask(frame, tooth, &rim);
      draw_mask(frame, tooth, &body);
    } else {
      const struct sprite_rect block = {(int)lroundf(left), (int)lroundf(y - tall),
        (int)lroundf(right - left), (int)lroundf(tall) + 1};
      sprite_fill_blend(frame, block, colour, SPRITE_FULL_OPACITY);
    }
  }
}

static void draw_bit(const struct sprite_frame *frame, const struct bit *bit, uint32_t colour,
  int opacity, int detailed) {
  if (!detailed) {
    const int side = (int)lroundf(bit->radius * 2.0f);
    const struct sprite_rect block = {(int)lroundf(bit->x - bit->radius),
      (int)lroundf(bit->y - bit->radius), side, side};
    sprite_fill_rounded_blend(frame, block, side / 4, colour, opacity);
    return;
  }
  const int turns = (int)floorf(bit->turn / FULL_TURN * PEBBLE_LOOKS);
  const int look = (int)(((uint32_t)turns + bit->seed) % PEBBLE_LOOKS);
  const float side = bit->radius * 2.4f;
  const struct sprite_area area = {bit->x - side / 2, bit->y - side / 2, side, side};
  const struct mask_place body = {area, colour, opacity, 0};
  draw_mask(frame, &pebbles[look], &body);
  if (bit->radius < 2.0f) return;
  const struct mask_place shine = {area, mix(colour, WHITE, LIGHT_SHARE), opacity * 3 / 5, 0};
  draw_mask(frame, &pebble_lights[look], &shine);
}

static void draw_drop(const struct sprite_frame *frame, const struct bit *bit,
  const float tail[2], uint32_t colour, uint32_t light, int opacity, int detailed) {
  if (!detailed) {
    draw_bit(frame, bit, colour, opacity, 0);
    return;
  }
  for (int k = 1; k >= 0; k--) {
    const float share = (float)k / 2.0f;
    const float x = bit->x + (tail[0] - bit->x) * share;
    const float y = bit->y + (tail[1] - bit->y) * share;
    const float side = bit->radius * (1.6f - 0.5f * (float)k);
    const struct mask_place place = {{x - side / 2, y - side / 2, side, side},
      k ? colour : light, opacity, 0};
    draw_mask(frame, &drop_mask, &place);
  }
}

static void draw_puff(const struct sprite_frame *frame, float x, float y, float radius,
  uint32_t colour, int opacity, int detailed) {
  if (opacity <= 0 || radius < 0.5f) return;
  if (!detailed) {
    const int side = (int)lroundf(radius * 2.0f);
    const struct sprite_rect block = {(int)lroundf(x - radius), (int)lroundf(y - radius), side,
      side};
    sprite_fill_rounded_blend(frame, block, side / 3, colour, opacity);
    return;
  }
  const struct sprite_area area = {x - radius, y - radius, radius * 2, radius * 2};
  const struct mask_place body = {area, colour, opacity * 3 / 4, 0};
  draw_mask(frame, &puff_mask, &body);
}

static void make_masks(void) {
  if (masks_ready) return;
  for (int look = 0; look < PEBBLE_LOOKS; look++) {
    shape_mask(&pebbles[look], PEBBLE_PX, PEBBLE_PX, pebble_shape, look);
    shape_mask(&pebble_lights[look], PEBBLE_PX, PEBBLE_PX, pebble_light_shape, look);
  }
  for (int look = 0; look < TOOTH_LOOKS; look++) {
    shape_mask(&teeth[look], TOOTH_WIDE, TOOTH_TALL, tooth_shape, look);
  }
  shape_mask(&puff_mask, PUFF_PX, PUFF_PX, puff_shape, 0);
  shape_mask(&drop_mask, DROP_PX, DROP_PX, drop_shape, 0);
  masks_ready = 1;
}

static void shape_mask(struct mask *mask, int width, int height,
  void (*shape)(const struct sprite_frame *frame, int look), int look) {
  static uint32_t pixels[MASK_MOST * MASK_MOST];
  memset(pixels, 0, sizeof pixels);
  const struct sprite_frame frame = {pixels, width, height, width};
  shape(&frame, look);
  mask->width = width;
  mask->height = height;
  for (int i = 0; i < width * height; i++) mask->alpha[i] = (uint8_t)(pixels[i] >> 24);
}

static void pebble_shape(const struct sprite_frame *frame, int look) {
  float points[GRAIN_CORNERS + 1][2];
  const float middle = (float)frame->width / 2;
  for (int k = 0; k <= GRAIN_CORNERS; k++) {
    const float angle = (float)look * 0.7f + (float)k * FULL_TURN / (GRAIN_CORNERS + 1);
    const float reach = middle * (0.62f + 0.32f * noise((uint32_t)(look * 17 + k) + 401u));
    points[k][0] = middle + cosf(angle) * reach;
    points[k][1] = middle + sinf(angle) * reach;
  }
  sprite_polygon(frame, points, GRAIN_CORNERS + 1, WHITE, SPRITE_FULL_OPACITY);
}

static void pebble_light_shape(const struct sprite_frame *frame, int look) {
  const float middle = (float)frame->width / 2;
  const float shift = middle * (0.22f + 0.1f * noise((uint32_t)look + 77u));
  sprite_disc(frame, middle - shift, middle - shift, middle * 0.3f, WHITE, SPRITE_FULL_OPACITY);
}

static void tooth_shape(const struct sprite_frame *frame, int look) {
  const float wide = (float)frame->width;
  const float tall = (float)frame->height;
  const float peak = wide * (0.3f + 0.4f * noise((uint32_t)look + 911u));
  const float points[GRAIN_CORNERS][2] = {{0, tall}, {wide * 0.1f,
    tall * (0.4f + 0.3f * noise((uint32_t)look + 912u))}, {peak, 0.5f}, {wide * 0.86f,
    tall * (0.3f + 0.4f * noise((uint32_t)look + 913u))}, {wide, tall}};
  sprite_polygon(frame, points, GRAIN_CORNERS, WHITE, SPRITE_FULL_OPACITY);
}

static void puff_shape(const struct sprite_frame *frame, int look) {
  (void)look;
  const float side = (float)frame->width;
  sprite_disc(frame, side * 0.5f, side * 0.56f, side * 0.36f, WHITE, SPRITE_FULL_OPACITY);
  sprite_disc(frame, side * 0.3f, side * 0.48f, side * 0.24f, WHITE, SPRITE_FULL_OPACITY);
  sprite_disc(frame, side * 0.68f, side * 0.42f, side * 0.26f, WHITE, SPRITE_FULL_OPACITY);
  sprite_disc(frame, side * 0.5f, side * 0.3f, side * 0.22f, WHITE, SPRITE_FULL_OPACITY);
}

static void drop_shape(const struct sprite_frame *frame, int look) {
  (void)look;
  const float side = (float)frame->width;
  sprite_disc(frame, side / 2, side / 2, side * 0.45f, WHITE, SPRITE_FULL_OPACITY);
}

static void draw_mask(const struct sprite_frame *frame, const struct mask *mask,
  const struct mask_place *place) {
  const struct sprite_area area = place->area;
  if (place->opacity <= 0 || area.width < 0.5f || area.height < 0.5f) return;
  const int left = clamp_to((int)floorf(area.x), frame->width);
  const int top = clamp_to((int)floorf(area.y), frame->height);
  const int right = clamp_to((int)ceilf(area.x + area.width), frame->width);
  const int bottom = clamp_to((int)ceilf(area.y + area.height), frame->height);
  const float step_x = (float)mask->width / area.width;
  const float step_y = (float)mask->height / area.height;
  const uint32_t colour = place->colour & 0x00ffffffU;
  for (int y = top; y < bottom; y++) {
    const int row = (int)(((float)y + 0.5f - area.y) * step_y);
    if (row < 0 || row >= mask->height) continue;
    const int kept = place->flip ? mask->height - 1 - row : row;
    const uint8_t *alpha = mask->alpha + (size_t)kept * (size_t)mask->width;
    uint32_t *line = frame->pixels + (size_t)y * (size_t)frame->stride;
    for (int x = left; x < right; x++) {
      const int column = (int)(((float)x + 0.5f - area.x) * step_x);
      if (column < 0 || column >= mask->width || !alpha[column]) continue;
      const uint32_t cover = (uint32_t)(alpha[column] * place->opacity / SPRITE_FULL_OPACITY);
      if (cover >= SPRITE_FULL_OPACITY) line[x] = colour | SPRITE_OPAQUE;
      else if (cover) line[x] = sprite_mix(line[x], sprite_premultiply(colour | cover * ALPHA_ONE));
    }
  }
}

static int grit_chunk(enum racer_grit grit) {
  if (grit == RACER_GRIT_GRAVEL) return CHUNK_ROCK;
  if (grit == RACER_GRIT_SAND || grit == RACER_GRIT_DIRT) return CHUNK_EARTH;
  return -1;
}

static int pit_painted(const struct racer_pit *pit) {
  return painted.ready && pit->detailed;
}

static int clamp_to(int value, int most) {
  return value < 0 ? 0 : value > most ? most : value;
}

static void fill_rows(const struct sprite_frame *frame, float from, float to, float left,
  float right, uint32_t colour, int opacity) {
  const int top = (int)lroundf(from);
  const int bottom = (int)lroundf(to);
  const int x = (int)lroundf(left);
  const int end = (int)lroundf(right);
  if (bottom <= top || end <= x || opacity <= 0) return;
  sprite_fill_blend(frame, (struct sprite_rect){x, top, end - x, bottom - top}, colour, opacity);
}

static float cycle_share(int clock_ms, int period_ms, uint32_t seed, uint32_t *cycle) {
  const int shifted = clock_ms + (int)(noise(seed) * (float)period_ms);
  *cycle = (uint32_t)(shifted / period_ms);
  return (float)(shifted % period_ms) / (float)period_ms;
}

static float noise(uint32_t seed) {
  seed ^= seed >> 16;
  seed *= 0x7feb352dU;
  seed ^= seed >> 15;
  seed *= 0x846ca68bU;
  seed ^= seed >> 16;
  return (float)(seed & 0xffffffU) / 16777216.0f;
}

static uint32_t mix(uint32_t colour, uint32_t toward, int share) {
  return sprite_mix_colour(colour, toward, share);
}

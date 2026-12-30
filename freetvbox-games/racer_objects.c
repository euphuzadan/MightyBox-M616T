#include "racer_objects.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg_decode.h"
#include "sprite_sheet.h"
#include "ui_racer_look.h"
#include "ui_racer_rules.h"

#define NAME_LIMIT 32
#define CARS 2
#define LAMP_MARGIN 40
#define NEAREST_FROM_PX 100.0f
#define GLOW_STEP 4
#define GLOW_SIZES 40
#define GLOW_COLOUR 0xff3a2aU
#define GLOW_PEAK 170.0f
#define RIM_COLOUR 0x8fd0ffU
#define RIM_SHARE 90
#define RIM_DEPTH 2
#define CHARGED_POSES (2 * RACER_LEAN_STEPS + 1)
#define CHARGE_COLOUR 0x4fb8ffU
#define CHARGE_SHARE 26
#define CHARGE_EDGE 0xd4f8ffU
#define CHARGE_EDGE_SHARE 235
#define CHARGE_VIVID 1.8f
#define CHARGE_GREEN 0.75f

struct shadow_shelf {
  struct racer_shadow objects[RACER_OBJECTS];
  struct racer_shadow player;
  struct racer_shadow leans[2][RACER_LEAN_STEPS];
  struct racer_shadow crashes[RACER_CRASH_LOOKS][RACER_CRASH_FRAMES];
  struct racer_shadow prizes[2][RACER_PRIZE_FRAMES];
};

struct object_art {
  int ready;
  struct sprite_sheet sheet;
  const struct sprite_image *levels[RACER_OBJECTS][RACER_OBJECT_LEVELS];
  int level_counts[RACER_OBJECTS];
  struct sprite_image shaded[RACER_SHADES][RACER_OBJECTS][RACER_OBJECT_LEVELS];
  const struct sprite_image *player;
  const struct sprite_image *flames[RACER_FLAME_PHASES][RACER_FLAME_BURN_FRAMES];
  const struct sprite_image *leans[2][RACER_LEAN_STEPS];
  const struct sprite_image *crashes[RACER_CRASH_LOOKS][RACER_CRASH_FRAMES];
  const struct sprite_image *stars[RACER_STAR_LOOKS];
  const struct sprite_image *bodies[RACER_LIGHTS];
  const struct sprite_image *prizes[2][RACER_PRIZE_FRAMES][RACER_OBJECT_LEVELS];
  int prize_levels;
  const struct sprite_image *gear_keys[RACER_GEARS];
  const struct sprite_image *gate;
  const struct sprite_image *knob;
  const struct sprite_image *speed_frame;
  struct sprite_image speed_frame_used;
  struct shadow_shelf shadows;
  int lit_ready;
  int paints_ready;
  struct sprite_image lit_cars[RACER_PAINTS][RACER_LIGHTS][CARS][RACER_OBJECT_LEVELS];
  struct sprite_image lit_player[RACER_LIGHTS];
  struct sprite_image lit_leans[RACER_LIGHTS][2][RACER_LEAN_STEPS];
  struct sprite_image charged[RACER_LIGHTS][CHARGED_POSES];
  struct sprite_image lit_crashes[RACER_LIGHTS][RACER_CRASH_LOOKS][RACER_CRASH_FRAMES];
  struct sprite_image glows[GLOW_SIZES];
};

struct wreck_ground {
  float foot;
  float lift;
  int painted;
};

#define SHADOW_COUNT (sizeof(struct shadow_shelf) / sizeof(struct racer_shadow))

struct car_light {
  uint32_t colour;
  int share;
};

static const char *const object_names[RACER_OBJECTS] = {"car-blue", "car-orange", "sand", "ice",
  "log", "cone", "barrier", "chip", "ramp", "chevron"};
static const char *const crash_names[RACER_CRASH_LOOKS] = {"crash-spin", "crash-skid",
  "crash-flip"};
static const char *const lean_sides[2] = {"left", "right"};
static const char *const flame_names[RACER_FLAME_PHASES] = {"", "flame-ignite", "flame-burn",
  "flame-cut"};
static const int flame_frames[RACER_FLAME_PHASES] = {0, RACER_FLAME_IGNITE_FRAMES,
  RACER_FLAME_BURN_FRAMES, RACER_FLAME_CUT_FRAMES};
static const struct racer_exhausts player_exhausts = {0.242f, 0.754f, 0.84f, 0.3f};
static const char *const body_names[RACER_LIGHTS] = {"body-day", "body-dusk", "body-night",
  "body-dawn"};
static const struct car_light car_lights[RACER_LIGHTS] = {{0x000000, 0}, {0x5a2e2a, 95},
  {0x0b1630, 150}, {0x6a4652, 70}};
static const struct racer_lamps player_lamps = {0.05f, 0.29f, 0.63f, 0.88f, 0.43f, 0.56f};
static const struct racer_lamps whole_lamps = {0, 1, 0, 1, 0, 1};
static const struct racer_lamps car_lamps[CARS] = {{0.07f, 0.31f, 0.69f, 0.93f, 0.47f, 0.60f},
  {0.01f, 0.09f, 0.91f, 0.99f, 0.38f, 0.60f}};

static const struct racer_lamps painted_lamps[CARS] = {
  {0.058f, 0.318f, 0.682f, 0.942f, 0.49f, 0.605f}, {0.031f, 0.093f, 0.907f, 0.969f, 0.42f, 0.598f}};

static const struct racer_shadow_form car_form = {.body = RACER_SHADOW_SOLID};
static const struct racer_shadow_form player_form = {.body = RACER_SHADOW_SOLID, .leaps = 1};
static const struct racer_shadow_form pickup_form = {.body = RACER_SHADOW_THIN, .leaps = 1};
static const struct racer_shadow_form thin_form = {.body = RACER_SHADOW_THIN};
static const struct racer_shadow_form *const object_forms[RACER_OBJECTS] = {
  [RACER_OBJECT_BLUE_CAR] = &car_form, [RACER_OBJECT_ORANGE_CAR] = &car_form,
  [RACER_OBJECT_LOG] = &car_form, [RACER_OBJECT_CONE] = &thin_form,
  [RACER_OBJECT_BARRIER] = &thin_form, [RACER_OBJECT_CHIP] = &pickup_form,
  [RACER_OBJECT_RAMP] = &car_form};
static const struct wreck_ground wreck_grounds[RACER_CRASH_LOOKS][RACER_CRASH_FRAMES] = {
  {{0.94f, 0, 1}, {0.90f, 0, 1}, {0.915f, 0, 1}, {0.965f, 0, 1}, {0.93f, 0, 1}},
  {{0.95f, 0, 1}, {0.89f, 0, 1}, {0.895f, 0, 1}, {0.90f, 0, 1}, {0.90f, 0, 1}},
  {{0.985f, 0.1f, 1}, {0.985f, 0.35f, 1}, {0.985f, 0.8f, 1}, {0.985f, 0.3f, 1}, {0.985f, 0, 0}}};

static const float crash_grounds[RACER_CRASH_LOOKS] = {350.0f / 385, 360.0f / 400, 480.0f / 510};

static struct object_art art;

static int cut_sheet(const uint8_t *bytes, size_t size, const char *cells);
static int find_levels(void);
static int find_cars(void);
static void find_flames(void);
static void find_bodies(void);
static void find_hud(void);
static void find_prizes(void);
static int shade_objects(void);
static int make_shadows(void);
static int make_wreck_shadows(void);
static const struct racer_shadow *made(const struct racer_shadow *shadow);
static int light_image(struct sprite_image *out, const struct sprite_image *from, int light,
  const struct racer_lamps *lamps, int rim);
static void add_rim(struct sprite_image *image, const struct sprite_image *from);
static int open_above(const struct sprite_image *image, int x, int y);
static int charge_player(void);
static int charge_image(struct sprite_image *out, const struct sprite_image *from);
static uint32_t charged_paint(uint32_t pixel);
static uint32_t vivid_channel(float value, float mean, uint32_t most);
static int open_beside(const struct sprite_image *image, int x, int y);
static const struct sprite_image *player_pose(int lean, int light);
static int kept_lean(int lean);
static int make_glows(void);
static int make_glow(struct sprite_image *glow, int side);
static void free_lit(void);
static const struct sprite_image *lit_or(const struct sprite_image *lit,
  const struct sprite_image *day, int light);
static int is_car(int object);
static int lamp_lit(uint32_t pixel);
static void keep_lamps(struct sprite_image *shaded, const struct sprite_image *from,
  const struct racer_lamps *lamps);
static void keep_area(struct sprite_image *shaded, const struct sprite_image *from, float from_x,
  float to_x, const struct racer_lamps *lamps);
static const struct sprite_image *find(const char *name);
static const struct sprite_image *level_for(const struct sprite_image *const *levels, int count,
  float width);

int racer_objects_load(const uint8_t *bytes, size_t size, const char *cells) {
  racer_objects_free();
  const int failed = !bytes || !cells || cut_sheet(bytes, size, cells) || find_levels() ||
    find_cars() || shade_objects();
  if (!failed) find_bodies();
  if (!failed) find_hud();
  if (!failed) make_shadows();
  if (failed) racer_objects_free();
  art.ready = !failed;
  return failed;
}

void racer_objects_free(void) {
  free_lit();
  for (int shade = 0; shade < RACER_SHADES; shade++) {
    for (int object = 0; object < RACER_OBJECTS; object++) {
      for (int level = 0; level < RACER_OBJECT_LEVELS; level++) {
        sprite_image_free(&art.shaded[shade][object][level]);
      }
    }
  }
  struct racer_shadow *shadow = (struct racer_shadow *)&art.shadows;
  for (size_t i = 0; i < SHADOW_COUNT; i++) racer_shadow_free(&shadow[i]);
  sprite_image_free(&art.speed_frame_used);
  sprite_sheet_free(&art.sheet);
  memset(&art, 0, sizeof art);
}

int racer_objects_ready(void) {
  return art.ready;
}

float racer_objects_aspect(enum racer_object object) {
  const struct sprite_image *largest = art.levels[object][0];
  return largest ? (float)largest->height / (float)largest->width : 1.0f;
}

void racer_objects_draw(const struct sprite_frame *frame, enum racer_object object,
  struct sprite_area area, enum racer_shade shade, int opacity) {
  if (!art.ready || area.width < 0.5f || area.height < 0.5f) return;
  racer_objects_put(frame, racer_objects_image(object, area.width, shade), area, opacity);
}

const struct sprite_image *racer_objects_image(enum racer_object object, float width,
  enum racer_shade shade) {
  if (!art.ready) return NULL;
  const int count = art.level_counts[object];
  const struct sprite_image *levels[RACER_OBJECT_LEVELS];
  for (int level = 0; level < count; level++) {
    const struct sprite_image *shaded = &art.shaded[shade][object][level];
    levels[level] = shade && shaded->pixels ? shaded : art.levels[object][level];
  }
  return level_for(levels, count, width);
}

void racer_objects_put(const struct sprite_frame *frame, const struct sprite_image *image,
  struct sprite_area area, int opacity) {
  if (area.width > NEAREST_FROM_PX) sprite_draw_nearest(frame, image, area, opacity);
  else sprite_draw_scaled(frame, image, area, opacity);
}

void racer_objects_draw_car(const struct sprite_frame *frame, enum racer_object object,
  struct sprite_area area, struct racer_car_dress dress) {
  if (!art.ready || !is_car((int)object) || area.width < 0.5f || area.height < 0.5f) return;
  const int count = art.level_counts[object];
  const struct sprite_image *levels[RACER_OBJECT_LEVELS];
  for (int level = 0; level < count; level++) {
    const struct sprite_image *plain = lit_or(&art.lit_cars[0][dress.light][object][level],
      art.levels[object][level], dress.light);
    const struct sprite_image *dressed = &art.lit_cars[dress.paint][dress.light][object][level];
    levels[level] = dress.paint && dressed->pixels ? dressed : plain;
  }
  racer_objects_put(frame, level_for(levels, count, area.width), area, SPRITE_FULL_OPACITY);
}

int racer_objects_light(void) {
  if (!art.ready || make_glows()) return 1;
  for (int light = 1; light < RACER_LIGHTS; light++) {
    for (int car = 0; car < CARS; car++) {
      for (int level = 0; level < art.level_counts[car]; level++) {
        if (light_image(&art.lit_cars[0][light][car][level], art.levels[car][level], light,
          &car_lamps[car], 0)) return 1;
      }
    }
    const int rim = light == RACER_NIGHT;
    if (light_image(&art.lit_player[light], art.player, light, &player_lamps, rim)) return 1;
    for (int side = 0; side < 2; side++) {
      for (int step = 0; step < RACER_LEAN_STEPS; step++) {
        if (light_image(&art.lit_leans[light][side][step], art.leans[side][step], light,
          &player_lamps, rim)) return 1;
      }
    }
    for (int look = 0; look < RACER_CRASH_LOOKS; look++) {
      for (int frame = 0; frame < RACER_CRASH_FRAMES; frame++) {
        if (light_image(&art.lit_crashes[light][look][frame], art.crashes[look][frame], light,
          &whole_lamps, 0)) return 1;
      }
    }
  }
  if (charge_player()) return 1;
  __atomic_store_n(&art.lit_ready, 1, __ATOMIC_RELEASE);
  return 0;
}

int racer_objects_paint(void) {
  if (!art.ready) return 1;
  for (int paint = 1; paint < RACER_PAINTS; paint++) {
    for (int light = 0; light < RACER_LIGHTS; light++) {
      for (int car = 0; car < CARS; car++) {
        for (int level = 0; level < art.level_counts[car]; level++) {
          if (racer_objects_dress_car(&art.lit_cars[paint][light][car][level],
            art.levels[car][level], (enum racer_object)car,
            (struct racer_car_dress){paint, light})) return 1;
        }
      }
    }
  }
  __atomic_store_n(&art.paints_ready, 1, __ATOMIC_RELEASE);
  return 0;
}

int racer_objects_paints(void) {
  return __atomic_load_n(&art.paints_ready, __ATOMIC_ACQUIRE) ? RACER_PAINTS : 1;
}

int racer_objects_dress_car(struct sprite_image *out, const struct sprite_image *from,
  enum racer_object object, struct racer_car_dress dress) {
  const struct sprite_image *whole = art.levels[object][0];
  const int damaged = from->width >= whole->width && from != whole;
  const float width = (float)(damaged ? whole->width : from->width);
  const float height = damaged ? (float)whole->height : (float)from->height;
  const struct sprite_area body = {((float)from->width - width) / 2, (float)from->height - height,
    width, height};
  const size_t bytes = (size_t)from->width * (size_t)from->height * sizeof from->pixels[0];
  struct sprite_image painted = *from;
  painted.pixels = malloc(bytes);
  if (!painted.pixels) return 1;
  memcpy(painted.pixels, from->pixels, bytes);
  racer_paint_body(&painted, (enum racer_painted_car)object, dress.paint, body);
  const struct car_light *tone = &car_lights[dress.light];
  const int failed = damaged || !dress.light
    ? sprite_image_shade(out, &painted, tone->colour, tone->share)
    : light_image(out, &painted, dress.light, &painted_lamps[object], 0);
  free(painted.pixels);
  return failed;
}

int racer_objects_whole_width(enum racer_object object) {
  return art.levels[object][0] ? art.levels[object][0]->width : 0;
}

size_t racer_objects_lit_bytes(void) {
  size_t pixels = 0;
  const struct sprite_image *first = &art.lit_cars[0][0][0][0];
  const struct sprite_image *end = art.glows + GLOW_SIZES;
  for (const struct sprite_image *image = first; image < end; image++) {
    pixels += (size_t)image->width * (size_t)image->height;
  }
  return pixels * sizeof(uint32_t);
}

const struct racer_lamps *racer_objects_player_lamps(void) {
  return &player_lamps;
}

const struct sprite_image *racer_objects_glow(float side) {
  if (!__atomic_load_n(&art.lit_ready, __ATOMIC_ACQUIRE)) return NULL;
  const int size = (int)lroundf(side / GLOW_STEP);
  return &art.glows[size < 1 ? 0 : size > GLOW_SIZES ? GLOW_SIZES - 1 : size - 1];
}

const struct racer_lamps *racer_objects_lamps(enum racer_object object) {
  return is_car((int)object) ? &car_lamps[object] : NULL;
}

const struct sprite_image *racer_objects_player(int lean, int light) {
  if (!art.ready) return NULL;
  const int ready = __atomic_load_n(&art.lit_ready, __ATOMIC_ACQUIRE);
  return player_pose(lean, ready ? light : RACER_DAY);
}

const struct sprite_image *racer_objects_charged_player(int lean, int light) {
  if (!art.ready || !__atomic_load_n(&art.lit_ready, __ATOMIC_ACQUIRE)) {
    return racer_objects_player(lean, light);
  }
  return &art.charged[light][kept_lean(lean) + RACER_LEAN_STEPS];
}

static const struct sprite_image *player_pose(int lean, int light) {
  const int kept = kept_lean(lean);
  if (!kept) return light ? &art.lit_player[light] : art.player;
  const int step = abs(kept) - 1;
  return light ? &art.lit_leans[light][kept > 0][step] : art.leans[kept > 0][step];
}

static int kept_lean(int lean) {
  return lean < -RACER_LEAN_STEPS ? -RACER_LEAN_STEPS : lean > RACER_LEAN_STEPS ? RACER_LEAN_STEPS
    : lean;
}

const struct sprite_image *racer_objects_flame(struct racer_flame flame) {
  const int known = flame.phase > RACER_FLAME_OFF && flame.phase < RACER_FLAME_PHASES;
  if (!art.ready || !known) return NULL;
  if (flame.frame < 0 || flame.frame >= flame_frames[flame.phase]) return NULL;
  return art.flames[flame.phase][flame.frame];
}

const struct racer_exhausts *racer_objects_player_exhausts(void) {
  return &player_exhausts;
}

const struct sprite_image *racer_objects_star(int look) {
  return art.ready ? art.stars[look % RACER_STAR_LOOKS] : NULL;
}

const struct sprite_image *racer_objects_sky_body(int light) {
  return art.ready && light >= 0 && light < RACER_LIGHTS ? art.bodies[light] : NULL;
}

const struct sprite_image *racer_objects_crash(enum racer_crash_look look, int frame, int light) {
  if (!art.ready) return NULL;
  const int kept = frame < 0 ? 0 : frame < RACER_CRASH_FRAMES ? frame : RACER_CRASH_FRAMES - 1;
  return lit_or(&art.lit_crashes[light][look][kept], art.crashes[look][kept], light);
}

int racer_objects_crash_ground(enum racer_crash_look look, const struct sprite_image *image) {
  return (int)lroundf((float)image->height * crash_grounds[look]);
}

const struct racer_shadow *racer_objects_shadow(enum racer_object object) {
  return made(&art.shadows.objects[object]);
}

const struct racer_shadow *racer_objects_player_shadow(int lean) {
  if (!lean) return made(&art.shadows.player);
  const int step = abs(lean) < RACER_LEAN_STEPS ? abs(lean) : RACER_LEAN_STEPS;
  return made(&art.shadows.leans[lean > 0][step - 1]);
}

const struct racer_shadow *racer_objects_crash_shadow(enum racer_crash_look look, int frame) {
  const int kept = frame < 0 ? 0 : frame < RACER_CRASH_FRAMES ? frame : RACER_CRASH_FRAMES - 1;
  return made(&art.shadows.crashes[look][kept]);
}

const struct racer_shadow *racer_objects_prize_shadow(int prize, int frame) {
  return made(&art.shadows.prizes[prize == RACER_LIFE_PRIZE][frame % RACER_PRIZE_FRAMES]);
}

size_t racer_objects_shadow_bytes(void) {
  const struct racer_shadow *shadow = (const struct racer_shadow *)&art.shadows;
  size_t bytes = 0;
  for (size_t i = 0; i < SHADOW_COUNT; i++) bytes += racer_shadow_bytes(&shadow[i]);
  return bytes;
}

static int cut_sheet(const uint8_t *bytes, size_t size, const char *cells) {
  static struct sprite_layout layout;
  if (sprite_layout_parse(cells, &layout)) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(&art.sheet, atlas, width, height, &layout, 1.0f);
  free(atlas);
  return failed;
}

static int find_levels(void) {
  char name[NAME_LIMIT];
  for (int object = 0; object < RACER_OBJECTS; object++) {
    int count = 0;
    for (; count < RACER_OBJECT_LEVELS; count++) {
      snprintf(name, sizeof name, "%s-%d", object_names[object], count + 1);
      art.levels[object][count] = find(name);
      if (!art.levels[object][count]) break;
    }
    art.level_counts[object] = count;
    if (!count) return 1;
  }
  return 0;
}

static int find_cars(void) {
  char name[NAME_LIMIT];
  art.player = find("car-player");
  find_flames();
  for (int side = 0; side < 2; side++) {
    for (int step = 0; step < RACER_LEAN_STEPS; step++) {
      snprintf(name, sizeof name, "car-player-%s-%d", lean_sides[side], step + 1);
      art.leans[side][step] = find(name);
      if (!art.leans[side][step]) return 1;
    }
  }
  for (int look = 0; look < RACER_CRASH_LOOKS; look++) {
    for (int frame = 0; frame < RACER_CRASH_FRAMES; frame++) {
      snprintf(name, sizeof name, "%s-%d", crash_names[look], frame + 1);
      art.crashes[look][frame] = find(name);
      if (!art.crashes[look][frame]) return 1;
    }
  }
  for (int look = 0; look < RACER_STAR_LOOKS; look++) {
    snprintf(name, sizeof name, "star-%d", look + 1);
    art.stars[look] = find(name);
    if (!art.stars[look]) return 1;
  }
  return !art.player;
}

static void find_flames(void) {
  char name[NAME_LIMIT];
  for (int phase = RACER_FLAME_IGNITE; phase < RACER_FLAME_PHASES; phase++) {
    for (int frame = 0; frame < flame_frames[phase]; frame++) {
      snprintf(name, sizeof name, "%s-%d", flame_names[phase], frame + 1);
      art.flames[phase][frame] = find(name);
    }
  }
}

const struct sprite_image *racer_objects_prize(int prize, int frame, float width) {
  const int known = prize == RACER_SHIELD_PRIZE || prize == RACER_LIFE_PRIZE;
  if (!art.ready || !art.prize_levels || !known) return NULL;
  const struct sprite_image *const *levels = art.prizes[prize == RACER_LIFE_PRIZE]
    [frame % RACER_PRIZE_FRAMES];
  return level_for(levels, art.prize_levels, width);
}

const struct sprite_image *racer_objects_gear_key(int gear) {
  return art.ready && gear >= 1 && gear <= RACER_GEARS ? art.gear_keys[gear - 1] : NULL;
}

const struct sprite_image *racer_objects_gate(void) {
  return art.ready && art.knob ? art.gate : NULL;
}

const struct sprite_image *racer_objects_knob(void) {
  return art.ready && art.gate ? art.knob : NULL;
}

const struct sprite_image *racer_objects_speed_frame(int used) {
  if (!art.ready || !art.speed_frame) return NULL;
  return used && art.speed_frame_used.pixels ? &art.speed_frame_used : art.speed_frame;
}

static void find_hud(void) {
  char name[NAME_LIMIT];
  for (int gear = 1; gear <= RACER_GEARS; gear++) {
    snprintf(name, sizeof name, "gear-now-%d", gear);
    art.gear_keys[gear - 1] = find(name);
  }
  art.gate = find("gear-gate");
  art.knob = find("gear-knob");
  art.speed_frame = find("speed-frame");
  if (art.speed_frame) {
    sprite_image_shade(&art.speed_frame_used, art.speed_frame, 0x000000, RACER_USED_FRAME_SHARE);
  }
  find_prizes();
}

static void find_prizes(void) {
  static const char *const names[2] = {"prize-shield", "prize-life"};
  char name[NAME_LIMIT];
  int levels = RACER_OBJECT_LEVELS;
  for (int kind = 0; kind < 2; kind++) {
    for (int frame = 0; frame < RACER_PRIZE_FRAMES; frame++) {
      int count = 0;
      for (; count < RACER_OBJECT_LEVELS; count++) {
        snprintf(name, sizeof name, "%s-%d-%d", names[kind], frame + 1, count + 1);
        art.prizes[kind][frame][count] = find(name);
        if (!art.prizes[kind][frame][count]) break;
      }
      levels = count < levels ? count : levels;
    }
  }
  art.prize_levels = levels;
}

static void find_bodies(void) {
  for (int light = 0; light < RACER_LIGHTS; light++) art.bodies[light] = find(body_names[light]);
}

static int shade_objects(void) {
  for (int object = 0; object < RACER_OBJECTS; object++) {
    if (is_car(object)) continue;
    for (int level = 0; level < art.level_counts[object]; level++) {
      struct sprite_image *shaded = &art.shaded[RACER_SHADE_FAR][object][level];
      if (sprite_image_shade(shaded, art.levels[object][level], 0x000000, RACER_FAR_DIM_SHARE)) {
        return 1;
      }
    }
  }
  return 0;
}

static int make_shadows(void) {
  struct shadow_shelf *shelf = &art.shadows;
  int failed = racer_shadow_make(&shelf->player, art.player, &player_form);
  for (int object = 0; object < RACER_OBJECTS; object++) {
    if (!object_forms[object]) continue;
    failed |= racer_shadow_make(&shelf->objects[object], art.levels[object][0],
      object_forms[object]);
  }
  for (int side = 0; side < 2; side++) {
    for (int step = 0; step < RACER_LEAN_STEPS; step++) {
      failed |= racer_shadow_make(&shelf->leans[side][step], art.leans[side][step], &car_form);
    }
    for (int frame = 0; frame < RACER_PRIZE_FRAMES && art.prize_levels; frame++) {
      failed |= racer_shadow_make(&shelf->prizes[side][frame], art.prizes[side][frame][0],
        &pickup_form);
    }
  }
  return failed | make_wreck_shadows();
}

static int make_wreck_shadows(void) {
  int failed = 0;
  for (int look = 0; look < RACER_CRASH_LOOKS; look++) {
    for (int frame = 0; frame < RACER_CRASH_FRAMES; frame++) {
      const struct wreck_ground *ground = &wreck_grounds[look][frame];
      const struct racer_shadow_form form = {.body = RACER_SHADOW_SOLID, .wreck = 1,
        .painted_contact = ground->painted, .foot = ground->foot, .lift = ground->lift};
      struct sprite_image above_ground = *art.crashes[look][frame];
      above_ground.height = racer_objects_crash_ground((enum racer_crash_look)look, &above_ground);
      failed |= racer_shadow_make(&art.shadows.crashes[look][frame], &above_ground, &form);
    }
  }
  return failed;
}

static const struct racer_shadow *made(const struct racer_shadow *shadow) {
  return art.ready && shadow->cast_count ? shadow : NULL;
}

static int is_car(int object) {
  return object == RACER_OBJECT_BLUE_CAR || object == RACER_OBJECT_ORANGE_CAR;
}

static int lamp_lit(uint32_t pixel) {
  const int red = (int)(pixel >> 16 & 0xffU);
  const int green = (int)(pixel >> 8 & 0xffU);
  const int blue = (int)(pixel & 0xffU);
  return red > green + LAMP_MARGIN && red > blue + LAMP_MARGIN;
}

static void keep_lamps(struct sprite_image *shaded, const struct sprite_image *from,
  const struct racer_lamps *lamps) {
  keep_area(shaded, from, lamps->left_from, lamps->left_to, lamps);
  keep_area(shaded, from, lamps->right_from, lamps->right_to, lamps);
}

static void keep_area(struct sprite_image *shaded, const struct sprite_image *from, float from_x,
  float to_x, const struct racer_lamps *lamps) {
  const int left = (int)((float)from->width * from_x);
  const int right = (int)((float)from->width * to_x + 0.999f);
  const int top = (int)((float)from->height * lamps->top);
  const int bottom = (int)((float)from->height * lamps->bottom + 0.999f);
  for (int y = top; y < bottom && y < from->height; y++) {
    for (int x = left; x < right && x < from->width; x++) {
      const size_t at = (size_t)y * (size_t)from->width + (size_t)x;
      if (lamp_lit(from->pixels[at])) shaded->pixels[at] = from->pixels[at];
    }
  }
}

static const struct sprite_image *find(const char *name) {
  return sprite_sheet_find(&art.sheet, name);
}

static const struct sprite_image *level_for(const struct sprite_image *const *levels, int count,
  float width) {
  int chosen = 0;
  for (int level = 1; level < count; level++) {
    if ((float)levels[level]->width >= width) chosen = level;
  }
  return levels[chosen];
}

static int light_image(struct sprite_image *out, const struct sprite_image *from, int light,
  const struct racer_lamps *lamps, int rim) {
  const struct car_light *tone = &car_lights[light];
  if (sprite_image_shade(out, from, tone->colour, tone->share)) return 1;
  keep_lamps(out, from, lamps);
  if (rim) add_rim(out, from);
  return 0;
}

static int charge_player(void) {
  for (int pose = 0; pose < CHARGED_POSES; pose++) {
    const struct sprite_image *day = player_pose(pose - RACER_LEAN_STEPS, RACER_DAY);
    struct sprite_image charged;
    int failed = charge_image(&charged, day);
    for (int light = 0; light < RACER_LIGHTS && !failed; light++) {
      struct sprite_image *out = &art.charged[light][pose];
      const struct car_light *tone = &car_lights[light];
      failed = sprite_image_shade(out, &charged, tone->colour, tone->share / 2);
      if (!failed) keep_lamps(out, day, &player_lamps);
    }
    sprite_image_free(&charged);
    if (failed) return 1;
  }
  return 0;
}

static int charge_image(struct sprite_image *out, const struct sprite_image *from) {
  if (sprite_image_shade(out, from, CHARGE_COLOUR, CHARGE_SHARE)) return 1;
  for (int y = 0; y < from->height; y++) {
    for (int x = 0; x < from->width; x++) {
      const size_t at = (size_t)y * (size_t)from->width + (size_t)x;
      const uint32_t alpha = from->pixels[at] >> 24;
      if (!alpha) continue;
      const uint32_t painted = charged_paint(out->pixels[at]);
      const int share = CHARGE_EDGE_SHARE * open_beside(from, x, y) / SPRITE_FULL_OPACITY;
      const uint32_t edge = sprite_mix_colour(0x000000, CHARGE_EDGE, (int)alpha);
      out->pixels[at] = (painted & SPRITE_OPAQUE) |
        sprite_mix_colour(painted & 0x00ffffffU, edge, share);
    }
  }
  return 0;
}

static uint32_t charged_paint(uint32_t pixel) {
  const float red = (float)(pixel >> 16 & 0xffU);
  const float green = (float)(pixel >> 8 & 0xffU);
  const float blue = (float)(pixel & 0xffU);
  if (red > green) return pixel;
  const float high = fmaxf(green, blue);
  const float cyan = red + (high - red) * CHARGE_GREEN;
  const float mean = (red + cyan + high) / 3;
  const uint32_t most = pixel >> 24;
  return (pixel & SPRITE_OPAQUE) | vivid_channel(red, mean, most) << 16 |
    vivid_channel(cyan, mean, most) << 8 | vivid_channel(high, mean, most);
}

static uint32_t vivid_channel(float value, float mean, uint32_t most) {
  const float vivid = mean + (value - mean) * CHARGE_VIVID;
  return (uint32_t)lroundf(fmaxf(0.0f, fminf((float)most, vivid)));
}

static int open_beside(const struct sprite_image *image, int x, int y) {
  static const int ways[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
  int open = 0;
  for (int i = 0; i < 4; i++) {
    for (int reach = 1; reach <= RIM_DEPTH; reach++) {
      const int column = x + ways[i][0] * reach;
      const int row = y + ways[i][1] * reach;
      const int outside = column < 0 || row < 0 || column >= image->width || row >= image->height;
      const uint32_t alpha = outside ? 0 : image->pixels[(size_t)row * (size_t)image->width +
        (size_t)column] >> 24;
      const int weight = (int)(SPRITE_FULL_OPACITY - alpha) * (RIM_DEPTH + 1 - reach) / RIM_DEPTH;
      open = weight > open ? weight : open;
    }
  }
  return open;
}

static void add_rim(struct sprite_image *image, const struct sprite_image *from) {
  for (int y = 0; y < from->height; y++) {
    for (int x = 0; x < from->width; x++) {
      const size_t at = (size_t)y * (size_t)from->width + (size_t)x;
      const uint32_t alpha = from->pixels[at] >> 24;
      const int share = alpha ? RIM_SHARE * open_above(from, x, y) / SPRITE_FULL_OPACITY : 0;
      if (!share) continue;
      const uint32_t pixel = image->pixels[at];
      const uint32_t rim = sprite_mix_colour(0x000000, RIM_COLOUR, (int)alpha);
      image->pixels[at] = (pixel & SPRITE_OPAQUE) |
        sprite_mix_colour(pixel & 0x00ffffffU, rim, share);
    }
  }
}

static int open_above(const struct sprite_image *image, int x, int y) {
  int open = 0;
  for (int rise = 1; rise <= RIM_DEPTH; rise++) {
    const uint32_t alpha = y >= rise ? image->pixels[(size_t)(y - rise) * (size_t)image->width +
      (size_t)x] >> 24 : 0;
    const int weight = (int)(SPRITE_FULL_OPACITY - alpha) * (RIM_DEPTH + 1 - rise) / RIM_DEPTH;
    open = weight > open ? weight : open;
  }
  return open;
}

static int make_glows(void) {
  for (int size = 0; size < GLOW_SIZES; size++) {
    if (!art.glows[size].pixels && make_glow(&art.glows[size], (size + 1) * GLOW_STEP)) return 1;
  }
  return 0;
}

static int make_glow(struct sprite_image *glow, int side) {
  if (sprite_image_make(glow, side, side)) return 1;
  const float middle = (float)side / 2;
  for (int y = 0; y < side; y++) {
    for (int x = 0; x < side; x++) {
      const float reach = hypotf((float)x + 0.5f - middle, (float)y + 0.5f - middle) / middle;
      const float fall = reach < 1.0f ? (1.0f - reach) * (1.0f - reach) : 0.0f;
      glow->pixels[y * side + x] = (uint32_t)lroundf(GLOW_PEAK * fall) << 24 | GLOW_COLOUR;
    }
  }
  return sprite_image_prepare(glow);
}

static void free_lit(void) {
  struct sprite_image *image = &art.lit_cars[0][0][0][0];
  for (; image < art.glows + GLOW_SIZES; image++) sprite_image_free(image);
  art.lit_ready = 0;
  art.paints_ready = 0;
}

static const struct sprite_image *lit_or(const struct sprite_image *lit,
  const struct sprite_image *day, int light) {
  const int ready = __atomic_load_n(&art.lit_ready, __ATOMIC_ACQUIRE);
  return light && ready && lit->pixels ? lit : day;
}

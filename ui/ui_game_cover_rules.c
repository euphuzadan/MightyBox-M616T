#include <math.h>
#include <string.h>
#include "ui_game_cover_rows.h"
#include "ui_game_cover_rules.h"

#define TAU 6.28318531f
#define PI 3.14159265f
#define HERO_RISE 60.0f
#define HERO_RISE_SECONDS 0.28f
#define HERO_FADE_SECONDS 0.28f
#define LOOP_GATE_SECONDS 0.3f
#define LOGO_FROM 0.25f
#define LOGO_LAND 0.75f
#define LOGO_ABOVE 0.0f
#define BOUNCE_HEIGHT 14.0f
#define BOUNCE_SECONDS 0.22f
#define SQUASH_PEAK_SECONDS 0.04f
#define SQUASH_WIDEN 0.10f
#define SQUASH_FLATTEN 0.16f
#define FLASH_PEAK 0.85f
#define FLASH_DECAY 0.08f
#define BURST_RISE_SECONDS 0.04f
#define BURST_FADE_SECONDS 0.1f
#define BURST_SCALE_PERCENT 300
#define SPRITE_GAIN 1.7f
#define SWEEP_START 1.2f
#define SWEEP_SECONDS 1.1f
#define SWEEP_FROM_X 1500.0f
#define SWEEP_DISTANCE 1900.0f
#define FALL_DISTANCE 160.0f
#define FLICKER_RATE 2.4f
#define FLICKER_THRESHOLD 0.9f
#define SHINE_START 0.4f
#define SHINE_SECONDS 1.1f
#define SHINE_OUTSIDE 260.0f
#define SHINE_MARGIN 70
#define SHINE_SLANT 0.45f
#define SHINE_WIDTH 28.0f
#define SHINE_PEAK 0.8f

#define FLASH(image_index, centre_x, centre_y, wave, sharp) \
  {image_index, centre_x, centre_y, CURVE_FLASH, wave, sharp, 1.0f, 0}
#define GLINTS(image_index, x1, y1, x2, y2) \
  FLASH(image_index, x1, y1, 0.2f, 10.0f), FLASH(image_index, x2, y2, 0.7f, 10.0f)
#define HERO_AND_LOGO {UI_COVER_HERO, 100}, {UI_COVER_LOGO, 100}

static const struct cover_spec specs[COVER_GAMES] = {
  {0, 280, 282, 226, 34, 5, 4, 5, 5, 6,
    {HERO_AND_LOGO, {UI_COVER_SPRITE2, 200}, {UI_COVER_SPRITE3, 200}, {UI_COVER_SPRITE3, 160},
      {UI_COVER_SPRITE1, 180}}, 7,
    {{2, 80, 267, CURVE_FLICKER, 0.0f, 0, 1.0f, 0}, {2, 1200, 267, CURVE_FLICKER, 0.37f, 0, 1.0f, 0},
      FLASH(3, 167, 451, 0.1f, 8.0f), FLASH(3, 1109, 451, 0.45f, 8.0f),
      FLASH(4, 763, 311, 0.75f, 8.0f), GLINTS(5, 287, 40, 1027, 133)}},
  {1, 325, 206, 187, 32, 4, 5, 5, 5, 6,
    {HERO_AND_LOGO, {UI_COVER_SPRITE3, 200}, {UI_COVER_SPRITE2, 200}, {UI_COVER_SPRITE2, 160},
      {UI_COVER_SPRITE1, 180}}, 6,
    {{2, 133, 160, CURVE_SHIMMER, 0.0f, 0, 1.0f, 0}, {2, 1140, 160, CURVE_SHIMMER, 0.5f, 0, 1.0f, 0},
      {3, 560, 420, CURVE_FLASH, 0.3f, 6.0f, 1.0f, 1}, {4, 827, 367, CURVE_FLASH, 0.7f, 6.0f, 1.0f, 1},
      GLINTS(5, 213, 53, 1060, 53)}},
  {0, 429, 322, 227, 20, 4, 4, 5, 4, 5,
    {HERO_AND_LOGO, {UI_COVER_SPRITE3, 180}, {UI_COVER_SPRITE2, 200}, {UI_COVER_SPRITE1, 180}}, 5,
    {{2, 600, 440, CURVE_GLOW, 0.0f, 0, 0.55f, 1}, FLASH(3, 400, 313, 0.2f, 6.0f),
      FLASH(3, 867, 280, 0.6f, 6.0f), GLINTS(4, 280, 40, 1013, 60)}},
  {1, 448, 186, 187, 28, 4, 8, 5, 5, 6,
    {HERO_AND_LOGO, {UI_COVER_SPRITE2, 240}, {UI_COVER_SPRITE3, 200}, {UI_COVER_SPRITE3, 160},
      {UI_COVER_SPRITE1, 180}}, 5,
    {{2, 0, 200, CURVE_SWEEP, 0.0f, 0, 1.0f, 0}, {3, 573, 440, CURVE_FLASH, 0.15f, 6.0f, 1.0f, 1},
      {4, 690, 380, CURVE_FLASH, 0.55f, 6.0f, 1.0f, 1}, GLINTS(5, 247, 53, 1053, 53)}},
  {0, 447, 351, 165, 43, 4, 4, 5, 4, 5,
    {HERO_AND_LOGO, {UI_COVER_SPRITE3, 200}, {UI_COVER_SPRITE2, 200}, {UI_COVER_SPRITE1, 180}}, 5,
    {{2, 387, 300, CURVE_BLOOM, 0.1f, 0, 1.0f, 0}, {2, 1067, 300, CURVE_BLOOM, 0.6f, 0, 1.0f, 0},
      {3, 993, 250, CURVE_FALL, 0.35f, 0, 1.0f, 0}, GLINTS(4, 240, 80, 1093, 80)}},
  {1, 341, 204, 203, 30, 2, 5, 2.5f, 4, 5,
    {HERO_AND_LOGO, {UI_COVER_SPRITE2, 180}, {UI_COVER_SPRITE3, 200}, {UI_COVER_SPRITE1, 180}}, 5,
    {{2, 593, 320, CURVE_GLOW, 0.0f, 0, 1.0f, 1}, {2, 883, 300, CURVE_GLOW, 0.1f, 0, 1.0f, 1},
      {3, 590, 227, CURVE_SHIMMER, 0.25f, 0, 1.0f, 1}, GLINTS(4, 253, 40, 1053, 47)}},
};

static float clip(float value, float low, float high);
static float wave(float loop_seconds, float phase, float rate);
static float cycle(float loop_seconds, float phase);
static float curve_value(const struct cover_sprite *sprite, float loop_seconds);
static float sweep_progress(float loop_seconds);
static float flicker(float loop_seconds, float phase);

const struct cover_spec *cover_spec_of(int game) {
  return game >= 0 && game < COVER_GAMES ? &specs[game] : NULL;
}

int ui_game_cover_needs(int game, struct ui_cover_need *needs) {
  const struct cover_spec *spec = cover_spec_of(game);
  if (!spec) return 0;
  memcpy(needs, spec->images, sizeof spec->images);
  needs[spec->image_count] = (struct ui_cover_need){spec->images[spec->glint_image].cell,
    BURST_SCALE_PERCENT};
  return spec->image_count + 1;
}

int ui_game_end_titles(int game, enum ui_end_title *titles) {
  static const enum ui_end_title golf[] = {UI_END_ROUND_OVER, UI_END_NEW_BEST, UI_END_HOLE_IN_ONE,
    UI_END_EAGLE, UI_END_BIRDIE, UI_END_PAR, UI_END_BOGEY};
  static const enum ui_end_title others[] = {UI_END_GAME_OVER, UI_END_YOU_WIN, UI_END_NEW_BEST,
    UI_END_WELL_PLAYED};
  if (game < 0 || game >= COVER_GAMES) return 0;
  const int is_golf = game == COVER_GOLF;
  const int count = is_golf ? (int)(sizeof golf / sizeof golf[0])
    : (int)(sizeof others / sizeof others[0]);
  memcpy(titles, is_golf ? golf : others, (size_t)count * sizeof *titles);
  return count;
}

float cover_loop_gate(float loop_seconds) {
  return clip(loop_seconds / LOOP_GATE_SECONDS, 0, 1);
}

struct cover_point cover_hero_offset(const struct cover_spec *spec, float seconds) {
  const float loop_seconds = seconds - COVER_ENTRANCE_SECONDS;
  const float gate = cover_loop_gate(loop_seconds);
  const float rise = 1 - clip(seconds / HERO_RISE_SECONDS, 0, 1);
  return (struct cover_point){
    gate * spec->drift_x * sinf(TAU * loop_seconds / COVER_LOOP_SECONDS),
    gate * spec->drift_y * sinf(TAU * loop_seconds / spec->bob_seconds + 1.3f) +
      HERO_RISE * rise * rise * rise,
  };
}

float cover_hero_opacity(float seconds) {
  return clip(seconds / HERO_FADE_SECONDS, 0, 1);
}

struct cover_logo_pose cover_logo_pose(int logo_bottom, float seconds) {
  struct cover_logo_pose pose = {seconds >= LOGO_FROM, 0, 1, 1, 0};
  const float fall = clip((seconds - LOGO_FROM) / (LOGO_LAND - LOGO_FROM), 0, 1);
  pose.drop = ((float)logo_bottom + LOGO_ABOVE) * (1 - fall * fall);
  if (seconds > LOGO_LAND) {
    pose.drop += BOUNCE_HEIGHT * sinf(PI * clip((seconds - LOGO_LAND) / BOUNCE_SECONDS, 0, 1));
    pose.flash = FLASH_PEAK * expf(-(seconds - LOGO_LAND) / FLASH_DECAY);
  }
  const float since_peak = fmaxf(0, seconds - LOGO_LAND) / SQUASH_PEAK_SECONDS;
  const float squash = since_peak * expf(1 - since_peak);
  pose.scale_x = 1 + SQUASH_WIDEN * squash;
  pose.scale_y = 1 - SQUASH_FLATTEN * squash;
  return pose;
}

float cover_burst_opacity(float seconds) {
  const float since = seconds - LOGO_LAND;
  const float fade = fmaxf(0, since - BURST_RISE_SECONDS) / BURST_FADE_SECONDS;
  return clip(since / BURST_RISE_SECONDS, 0, 1) * expf(-fade * fade);
}

float cover_sprite_opacity(const struct cover_sprite *sprite, float loop_seconds) {
  const float value = curve_value(sprite, loop_seconds);
  return clip(cover_loop_gate(loop_seconds) * SPRITE_GAIN * sprite->gain * value, 0, 1);
}

struct cover_point cover_sprite_centre(const struct cover_sprite *sprite, float loop_seconds) {
  struct cover_point centre = {(float)sprite->x, (float)sprite->y};
  if (sprite->curve == CURVE_SWEEP) {
    centre.x = SWEEP_FROM_X - SWEEP_DISTANCE * sweep_progress(loop_seconds);
  }
  if (sprite->curve == CURVE_FALL) centre.y += FALL_DISTANCE * cycle(loop_seconds, sprite->phase);
  return centre;
}

float cover_shine_left(int logo_width, float loop_seconds) {
  const float into_loop = fmodf(loop_seconds, COVER_LOOP_SECONDS);
  const float travel = clip((into_loop - SHINE_START) / SHINE_SECONDS, 0, 1);
  return -SHINE_OUTSIDE + ((float)logo_width + 2 * SHINE_OUTSIDE) * travel - SHINE_MARGIN;
}

int ui_game_cover_band_width(int logo_height, float scale) {
  return (int)ceilf(SHINE_SLANT * (float)logo_height) + 2 * (int)lroundf(SHINE_MARGIN * scale);
}

void ui_game_cover_draw_band(uint32_t *pixels, int width, int height, float scale) {
  const float spread = SHINE_WIDTH * scale;
  const float margin = (float)lroundf(SHINE_MARGIN * scale);
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const float across = ((float)x - margin - SHINE_SLANT * (float)y) / spread;
      const uint32_t alpha = (uint32_t)(255.0f * SHINE_PEAK * expf(-across * across) + 0.5f);
      pixels[y * width + x] = alpha << 24 | 0xffffffu;
    }
  }
}

int ui_game_cover_scrim_top(int height, float scale) {
  return height - (int)lroundf(COVER_SCRIM_HEIGHT * scale);
}

void ui_game_cover_draw_scrim(uint32_t *pixels, int width, int height, float scale) {
  const int top = ui_game_cover_scrim_top(height, scale);
  for (int y = top; y < height; y++) {
    const uint32_t share = (uint32_t)(COVER_SCRIM_SHARE * (y - top) / (height - top));
    uint32_t *row = pixels + y * width;
    for (int x = 0; x < width; x++) row[x] = cover_mix(row[x], COVER_SCRIM_COLOUR, share);
  }
}

static float clip(float value, float low, float high) {
  return value < low ? low : value > high ? high : value;
}

static float wave(float loop_seconds, float phase, float rate) {
  return sinf(TAU * (rate * loop_seconds / COVER_LOOP_SECONDS + phase));
}

static float cycle(float loop_seconds, float phase) {
  const float turns = loop_seconds / COVER_LOOP_SECONDS + phase;
  return turns - floorf(turns);
}

static float curve_value(const struct cover_sprite *sprite, float loop_seconds) {
  const float phase = sprite->phase;
  switch (sprite->curve) {
  case CURVE_FLASH:
    return powf(fmaxf(0, wave(loop_seconds, phase, 1)), sprite->sharpness);
  case CURVE_FLICKER:
    return flicker(loop_seconds, phase);
  case CURVE_SHIMMER:
    return 0.6f + 0.4f * wave(loop_seconds, phase, 1);
  case CURVE_GLOW:
    return 0.6f + 0.4f * wave(loop_seconds, phase, 2);
  case CURVE_SWEEP: {
    const float into_loop = fmodf(loop_seconds, COVER_LOOP_SECONDS);
    const int sweeping = into_loop >= SWEEP_START && into_loop <= SWEEP_START + SWEEP_SECONDS;
    return sweeping ? sinf(PI * sweep_progress(loop_seconds)) : 0;
  }
  case CURVE_BLOOM: {
    const float turn = cycle(loop_seconds, phase);
    return turn < 0.5f ? sinf(PI * turn * 2) : 0;
  }
  case CURVE_FALL:
    return sinf(PI * cycle(loop_seconds, phase));
  }
  return 0;
}

static float sweep_progress(float loop_seconds) {
  const float into_loop = fmodf(loop_seconds, COVER_LOOP_SECONDS);
  return clip((into_loop - SWEEP_START) / SWEEP_SECONDS, 0, 1);
}

static float flicker(float loop_seconds, float phase) {
  const float sparkle = sinf(TAU * (FLICKER_RATE * loop_seconds / COVER_LOOP_SECONDS + phase) * 3);
  return 0.5f + 0.2f * wave(loop_seconds, phase, 1) + (sparkle > FLICKER_THRESHOLD ? 0.3f : 0);
}

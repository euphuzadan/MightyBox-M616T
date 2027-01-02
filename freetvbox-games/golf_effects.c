#include "golf_effects.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_golf_look.h"
#include "ui_golf_roll.h"

#define PI_F 3.14159265f
#define BALL_INSET 0.9f
#define PIT_DARK 0.1f
#define PIT_WALL 0.34f
#define PLAIN_PIT_DARK 0.24f
#define PLAIN_PIT_FROM 0.4f
#define PLAIN_PIT_SOFT 0.15f
#define HIGHLIGHT_FROM 226.0f
#define HIGHLIGHT_REACH 24.0f
#define RIM_FADE 2.5f
#define BALL_WHITE 0xf2f5f7U
#define TINT_FULL_FROM 235.0f
#define TINT_SHINE_FROM 240.0f
#define TINT_SHINE_REACH 15.0f
#define TINT_SHINE 0.75f
#define GROOVE_HALF 5.0f
#define RIDGE_REACH 8.5f
#define GROOVE_CODE 100
#define GROOVE_SHADE 0.36f
#define RIDGE_LIFT 0.14f
#define GROOVE_HOLD_MS 2600
#define PUFFS 8
#define SPRAY_EVERY_MS 90
#define SPRAY_MS 280
#define DUST_MS 420
#define SPRAY_FAST 12.0f
#define SPRAY_SLOW 3.0f
#define SPRAY_SMALLEST 0.7f
#define SPRAY_SPREAD 10.0f
#define SPRAY_SIDE 38.0f
#define SPRAY_SLIDE 12.0f
#define SPRAY_START 6.0f
#define SPRAY_FIRST 0.4f
#define SPRAY_GROWTH 0.25f
#define SINK_MS 450
#define ENTRY_INSET (0.8f * GOLF_BALL_RADIUS)
#define SINK_CARRY 12.0f
#define SINK_SMALLEST 0.5f
#define SINK_FRAMES 3
#define DEEP_WATER 0x0b3550U
#define CUP_DARK 0x0b1117U
#define CROWN_FRAMES 4
#define CROWN_FRAME_MS 90
#define CROWN_ANCHOR 0.3125f
#define BUBBLE_FRAMES 3
#define BUBBLE_START_MS 380
#define BUBBLE_FRAME_MS 190
#define RIPPLE_START_MS 60
#define RIPPLE_OPA 170
#define WAKE_OPA 170
#define SHADOW_SIZE 1.3f
#define SHADOW_OPA 0.36f
#define SHADOW_ACROSS 0.22f
#define SHADOW_DOWN 0.3f
#define PLAIN_CROWN_RADIUS 16.0f
#define PLAIN_BUBBLES 4
#define PLAIN_BUBBLE_RADIUS 2.6f
#define DROPLET_SPREAD 70.0f
#define RIPPLES 4
#define RIPPLE_GAP_MS 200
#define RIPPLE_MS 1100
#define RIPPLE_FIRST 0.15f
#define WAKE_HOLD_MS 1400
#define WATER_MS (RIPPLE_START_MS + (RIPPLES - 1) * RIPPLE_GAP_MS + RIPPLE_MS)
#define GRAINS 6
#define DUST_GRAINS 8
#define GRAIN_RADIUS 1.6f
#define DROPLETS 10
#define DROPLET_RADIUS 2.2f
#define PLAIN_RIPPLE_RADIUS 64.0f
#define PLAIN_WAKE_LENGTH 30.0f
#define WAKE_FIRST 0.4f
#define WAKE_SPREAD_MS 450
#define PLAIN_WAKE_DEGREES 24.0f
#define PLAIN_LINE 2.0f
#define SAND_GRAIN 0xb8893aU
#define WATER_FOAM 0x8fcfffU
#define WATER_DROP 0xbfe4ffU
#define FOAM_OPA 190
#define SEED_STRIDE 0x9e3779b9u
#define SEED_MIX 0x85ebca6bu
#define UNITS_WIDE 1000.0f
#define UI_WIDE 900.0f

enum puff_kind { PUFF_SPRAY, PUFF_DUST };

struct puff {
  float x;
  float y;
  float degrees;
  float size;
  int age_ms;
  int life_ms;
  enum puff_kind kind;
  uint32_t seed;
};

struct ball_look {
  struct golf_roll roll;
  struct sprite_image base;
  struct sprite_image ball;
  struct sprite_image rolled;
  int dirty;
};

struct effects {
  struct golf_effects_view view;
  struct ball_look looks[GAME_PLAYERS_MOST];
  int used;
  struct golf_spot ball_at;
  struct golf_spot ball_before;
  struct sprite_image sink[SINK_FRAMES];
  struct sprite_image shadow;
  int rolls;
  uint8_t *groove;
  struct sprite_rect groove_area;
  int grooved;
  int groove_ms;
  int in_sand;
  struct golf_spot sand_last;
  struct puff puffs[PUFFS];
  int next_puff;
  int spray_ms;
  uint32_t puffs_made;
  int water_ms;
  struct golf_spot water_at;
  struct golf_spot water_heading;
};

struct seg {
  float x1;
  float y1;
  float x2;
  float y2;
};

static const float sink_shares[SINK_FRAMES] = {0.3f, 0.55f, 0.8f};
static const float drop_shares[SINK_FRAMES] = {0.2f, 0.4f, 0.55f};
static struct effects fx = {.water_ms = -1};
static struct ball_look *look = &fx.looks[0];

static int make_looks(void);
static int make_look(const struct sprite_image *painted);
static void tint_base(uint32_t colour);
static uint32_t tinted(uint32_t pixel, uint32_t colour);
static int make_plain_base(int size);
static int copy_painted_base(const struct sprite_image *painted);
static void render_ball(void);
static int make_shadow(void);
static void make_sink_frames(uint32_t colour, const float *shares);
static void free_sink_frames(void);
static void draw_sinking_ball(const struct sprite_frame *frame);
static void draw_bubbles(const struct sprite_frame *frame);
static void draw_plain_crown(const struct sprite_frame *frame);
static struct golf_spot heading_between(struct golf_spot from, struct golf_spot to);
static struct golf_spot water_point(float ahead);
static uint32_t dimpled(uint32_t pixel, float u, float v);
static uint32_t lit_share(uint32_t pixel, float share);
static int start_groove(const struct golf_hole *hole);
static int zone_at(struct golf_spot spot);
static void roll_ball(const struct golf_game *game, int elapsed_ms, int rolling);
static void track_sand(const struct golf_game *game, int elapsed_ms, int rolling);
static void age_effects(int elapsed_ms);
static void stamp_groove(struct golf_spot from, struct golf_spot to);
static void clear_groove(void);
static void kick_sand(float heading);
static void add_puff(enum puff_kind kind, struct golf_spot at, float degrees, float size);
static void draw_groove(const struct sprite_frame *frame);
static void draw_water(const struct sprite_frame *frame);
static void draw_ripples(const struct sprite_frame *frame);
static void draw_wake(const struct sprite_frame *frame);
static void draw_puff(const struct sprite_frame *frame, const struct puff *puff);
static void draw_painted_puff(const struct sprite_frame *frame, const struct puff *puff, float t,
  int opacity);
static void draw_grains(const struct sprite_frame *frame, const struct puff *puff, float t,
  int opacity);
static void draw_splash(const struct sprite_frame *frame);
static void ring_within(const struct sprite_frame *frame, struct golf_spot centre, float radius,
  float width, uint32_t colour, int opacity);
static void segment_within(const struct sprite_frame *frame, struct seg seg, float width,
  uint32_t colour, int opacity);
static void blend_at(uint32_t *pixel, uint32_t colour, int opacity);
static float segment_distance(struct seg seg, float x, float y);
static int shown_until(int age_ms, int life_ms);
static const struct sprite_image *cell(const char *name);
static float field_at(float units);
static float line_px(float design_px);
static float ease_out(float t);
static float share_of(int elapsed_ms, int duration_ms);
static float hashed(uint32_t seed, int index);

int golf_effects_start(const struct golf_effects_view *view, const struct golf_hole *hole) {
  golf_effects_stop();
  fx.view = *view;
  fx.water_ms = -1;
  return make_looks() || start_groove(hole);
}

void golf_effects_use_ball(int ball) {
  look = &fx.looks[ball];
}

void golf_effects_draw_resting(const struct sprite_frame *frame, int ball, float x, float y) {
  struct ball_look *used = look;
  golf_effects_use_ball(ball);
  golf_effects_draw_shadow(frame, x, y, 1);
  golf_effects_draw_ball(frame, x, y, 1, SPRITE_FULL_OPACITY);
  look = used;
}

void golf_effects_hit(const struct golf_game *game) {
  fx.ball_at = (struct golf_spot){game->ball_x, game->ball_y};
}

void golf_effects_advance(const struct golf_game *game, int elapsed_ms, int rolling) {
  fx.ball_before = fx.ball_at;
  fx.ball_at = (struct golf_spot){game->ball_x, game->ball_y};
  roll_ball(game, elapsed_ms, rolling);
  track_sand(game, elapsed_ms, rolling);
  age_effects(elapsed_ms);
}

void golf_effects_splash(const struct golf_game *game) {
  const struct golf_spot impact = {game->impact_x, game->impact_y};
  fx.water_heading = heading_between(fx.ball_at, impact);
  fx.water_at = (struct golf_spot){impact.x + fx.water_heading.x * ENTRY_INSET,
    impact.y + fx.water_heading.y * ENTRY_INSET};
  fx.water_ms = 0;
  make_sink_frames(DEEP_WATER, sink_shares);
}

void golf_effects_draw_shadow(const struct sprite_frame *frame, float x, float y, float scale) {
  if (!fx.shadow.pixels) return;
  const float radius = (float)look->ball.width / 2 * scale;
  const struct sprite_turn turn = {x + radius * SHADOW_ACROSS, y + radius * SHADOW_DOWN, scale,
    0};
  sprite_draw_turned(frame, &fx.shadow, turn, SPRITE_FULL_OPACITY);
}

int golf_effects_ball_sinking(void) {
  return fx.water_ms >= 0 && fx.water_ms < GOLF_WATER_RESET_MS;
}

int golf_effects_reset_age_ms(void) {
  return fx.water_ms >= GOLF_WATER_RESET_MS ? fx.water_ms - GOLF_WATER_RESET_MS : -1;
}

void golf_effects_draw_ground(const struct sprite_frame *frame) {
  draw_groove(frame);
  draw_water(frame);
}

void golf_effects_draw_air(const struct sprite_frame *frame) {
  for (int i = 0; i < PUFFS; i++) draw_puff(frame, &fx.puffs[i]);
  draw_splash(frame);
}

void golf_effects_draw_ball(const struct sprite_frame *frame, float x, float y, float scale,
  int opacity) {
  if (!look->ball.pixels) return;
  if (look->dirty) render_ball();
  if (scale == 1.0f) {
    sprite_draw(frame, &look->ball, (int)lroundf(x - (float)look->ball.width / 2),
      (int)lroundf(y - (float)look->ball.height / 2), opacity);
    return;
  }
  sprite_draw_turned(frame, &look->ball, (struct sprite_turn){x, y, scale, 0}, opacity);
}

void golf_effects_stop(void) {
  for (int ball = 0; ball < GAME_PLAYERS_MOST; ball++) {
    sprite_image_free(&fx.looks[ball].base);
    sprite_image_free(&fx.looks[ball].ball);
    sprite_image_free(&fx.looks[ball].rolled);
  }
  sprite_image_free(&fx.shadow);
  free_sink_frames();
  free(fx.groove);
  memset(&fx, 0, sizeof fx);
  look = &fx.looks[0];
  fx.water_ms = -1;
}

static int make_looks(void) {
  const struct sprite_image *smooth = cell("ball-smooth");
  const struct sprite_image *painted = smooth ? smooth : cell("ball");
  fx.rolls = !fx.view.sheet || smooth;
  int failed = 0;
  for (int ball = 0; ball < fx.view.balls && !failed; ball++) {
    look = &fx.looks[ball];
    failed = make_look(painted);
    if (!failed && ball) tint_base(GOLF_SECOND_BALL_COLOUR);
  }
  look = &fx.looks[0];
  return failed || make_shadow();
}

static int make_look(const struct sprite_image *painted) {
  const int size = (int)lroundf(field_at(2 * GOLF_BALL_RADIUS));
  const int failed = painted ? copy_painted_base(painted) : make_plain_base(size);
  golf_roll_reset(&look->roll);
  look->dirty = 1;
  return failed || sprite_image_make(&look->ball, look->base.width, look->base.height) ||
    sprite_image_make(&look->rolled, look->base.width, look->base.height);
}

static void tint_base(uint32_t colour) {
  const int count = look->base.width * look->base.height;
  for (int i = 0; i < count; i++) look->base.pixels[i] = tinted(look->base.pixels[i], colour);
}

static uint32_t tinted(uint32_t pixel, uint32_t colour) {
  if (!fx.view.sheet) return (pixel & 0xff000000U) | colour;
  const float bright = (float)((pixel >> 16 & 0xffU) + (pixel >> 8 & 0xffU) + (pixel & 0xffU)) / 3;
  const float shine = fminf(1.0f, fmaxf(0.0f, (bright - TINT_SHINE_FROM) / TINT_SHINE_REACH));
  uint32_t out = pixel & 0xff000000U;
  for (int shift = 0; shift <= 16; shift += 8) {
    const float channel = (float)(colour >> shift & 0xffU) * fminf(1.0f, bright / TINT_FULL_FROM);
    out |= (uint32_t)lroundf(channel + (255 - channel) * shine * TINT_SHINE) << shift;
  }
  return out;
}

static int make_shadow(void) {
  const int size = (int)lroundf((float)look->base.width * SHADOW_SIZE);
  if (sprite_image_make(&fx.shadow, size, size)) return 1;
  const float radius = (float)size / 2;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      const float away = hypotf((float)x + 0.5f - radius, (float)y + 0.5f - radius) / radius;
      const float soft = fminf(1.0f, fmaxf(0.0f, 1 - away));
      const float cover = SHADOW_OPA * soft * soft * (3 - 2 * soft);
      fx.shadow.pixels[y * size + x] = (uint32_t)lroundf(cover * 255) << 24;
    }
  }
  return sprite_image_prepare(&fx.shadow);
}

void golf_effects_drop(void) {
  make_sink_frames(CUP_DARK, drop_shares);
}

void golf_effects_draw_dropped(const struct sprite_frame *frame, float x, float y, float scale,
  int step) {
  const struct sprite_image *image = &fx.sink[step < SINK_FRAMES ? step : SINK_FRAMES - 1];
  if (!image->pixels) return;
  sprite_draw_turned(frame, image, (struct sprite_turn){x, y, scale, 0}, SPRITE_FULL_OPACITY);
}

static void make_sink_frames(uint32_t colour, const float *shares) {
  free_sink_frames();
  if (!look->rolled.pixels) return;
  if (look->dirty) render_ball();
  const size_t count = (size_t)look->rolled.width * (size_t)look->rolled.height;
  for (int i = 0; i < SINK_FRAMES; i++) {
    if (sprite_image_make(&fx.sink[i], look->rolled.width, look->rolled.height)) return;
    const int share = (int)lroundf(shares[i] * SPRITE_FULL_OPACITY);
    for (size_t p = 0; p < count; p++) {
      const uint32_t pixel = look->rolled.pixels[p];
      fx.sink[i].pixels[p] = sprite_mix_colour(pixel, colour, share) | (pixel & 0xff000000U);
    }
    sprite_image_prepare(&fx.sink[i]);
  }
}

static void free_sink_frames(void) {
  for (int i = 0; i < SINK_FRAMES; i++) sprite_image_free(&fx.sink[i]);
}

static int make_plain_base(int size) {
  if (sprite_image_make(&look->base, size, size)) return 1;
  const float radius = (float)size / 2;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      const float away = hypotf((float)x + 0.5f - radius, (float)y + 0.5f - radius);
      const float cover = fminf(1.0f, fmaxf(0.0f, radius - away + 0.5f));
      look->base.pixels[y * size + x] = BALL_WHITE | (uint32_t)lroundf(cover * 255) << 24;
    }
  }
  return 0;
}

static int copy_painted_base(const struct sprite_image *painted) {
  if (sprite_image_make(&look->base, painted->width, painted->height)) return 1;
  const int count = painted->width * painted->height;
  for (int i = 0; i < count; i++) {
    const uint32_t pixel = painted->pixels[i];
    const uint32_t alpha = pixel >> 24;
    uint32_t straight = 0;
    for (int shift = 0; shift <= 16 && alpha; shift += 8) {
      const uint32_t channel = (pixel >> shift & 0xffU) * 255 / alpha;
      straight |= (channel > 255 ? 255 : channel) << shift;
    }
    look->base.pixels[i] = straight | alpha << 24;
  }
  return 0;
}

static void render_ball(void) {
  look->dirty = 0;
  const int width = look->base.width;
  const int height = look->base.height;
  const float half_x = (float)width / 2;
  const float half_y = (float)height / 2;
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const uint32_t pixel = look->base.pixels[y * width + x];
      const float u = ((float)x + 0.5f - half_x) / (half_x * BALL_INSET);
      const float v = ((float)y + 0.5f - half_y) / (half_y * BALL_INSET);
      const uint32_t rolled = pixel >> 24 && fx.rolls ? dimpled(pixel, u, v) : pixel;
      look->ball.pixels[y * width + x] = rolled;
      look->rolled.pixels[y * width + x] = rolled;
    }
  }
  sprite_image_prepare(&look->ball);
}

static uint32_t dimpled(uint32_t pixel, float u, float v) {
  const struct golf_dimple dimple = golf_roll_dimple(&look->roll, u, v);
  if (dimple.depth <= 0) return pixel;
  const float facing = fminf(1.0f, sqrtf(fmaxf(0.0f, 1 - u * u - v * v)) * RIM_FADE);
  if (!fx.view.sheet) {
    const float dot = fminf(1.0f, fmaxf(0.0f, (dimple.depth - PLAIN_PIT_FROM) / PLAIN_PIT_SOFT));
    return lit_share(pixel, 1 - PLAIN_PIT_DARK * dot * facing);
  }
  const float wall = 4 * dimple.depth * (1 - dimple.depth);
  const float share = 1 - (PIT_DARK * dimple.depth + PIT_WALL * dimple.shadow * wall) * facing;
  const float bright = (float)((pixel >> 16 & 0xffU) + (pixel >> 8 & 0xffU) + (pixel & 0xffU)) / 3;
  const float kept = fminf(1.0f, fmaxf(0.0f, (bright - HIGHLIGHT_FROM) / HIGHLIGHT_REACH));
  return lit_share(pixel, share + (1 - share) * kept);
}

static uint32_t lit_share(uint32_t pixel, float share) {
  uint32_t out = pixel & 0xff000000U;
  for (int shift = 0; shift <= 16; shift += 8) {
    const float channel = (float)(pixel >> shift & 0xffU) * share;
    out |= (uint32_t)lroundf(fminf(255.0f, fmaxf(0.0f, channel))) << shift;
  }
  return out;
}

static int start_groove(const struct golf_hole *hole) {
  const int count = golf_sand_count(hole);
  if (!count) return 0;
  float left = INFINITY;
  float top = INFINITY;
  float right = -INFINITY;
  float bottom = -INFINITY;
  for (int i = 0; i < count; i++) {
    const struct golf_zone *sand = &hole->sand[i];
    left = fminf(left, sand->x);
    top = fminf(top, sand->y);
    right = fmaxf(right, sand->x + sand->width);
    bottom = fmaxf(bottom, sand->y + sand->height);
  }
  const int x = (int)floorf(field_at(left)) - 1;
  const int y = (int)floorf(field_at(top)) - 1;
  fx.groove_area = (struct sprite_rect){x, y, (int)ceilf(field_at(right)) + 2 - x,
    (int)ceilf(field_at(bottom)) + 2 - y};
  fx.groove = calloc((size_t)fx.groove_area.width * (size_t)fx.groove_area.height, 1);
  return !fx.groove;
}

static int zone_at(struct golf_spot spot) {
  const int x = (int)field_at(spot.x);
  const int y = (int)field_at(spot.y);
  if (!fx.view.zones || x < 0 || y < 0 || x >= fx.view.board_px || y >= fx.view.board_tall) {
    return 0;
  }
  return fx.view.zones[(size_t)y * (size_t)fx.view.board_px + (size_t)x];
}

static void roll_ball(const struct golf_game *game, int elapsed_ms, int rolling) {
  if (!rolling) return;
  const float frames = (float)elapsed_ms / GOLF_FRAME_MS;
  golf_roll_turn(&look->roll, game->speed_x * frames, game->speed_y * frames);
  look->dirty = fx.rolls;
}

static void track_sand(const struct golf_game *game, int elapsed_ms, int rolling) {
  if (!rolling || zone_at(fx.ball_at) != GOLF_ZONE_SAND || !fx.groove) {
    if (fx.in_sand && rolling) stamp_groove(fx.sand_last, fx.ball_at);
    fx.in_sand = 0;
    return;
  }
  const float speed = hypotf(game->speed_x, game->speed_y);
  const float heading = atan2f(game->speed_y, game->speed_x) * 180.0f / PI_F;
  if (!fx.in_sand) kick_sand(heading);
  stamp_groove(fx.in_sand ? fx.sand_last : fx.ball_before, fx.ball_at);
  fx.in_sand = 1;
  fx.sand_last = fx.ball_at;
  fx.spray_ms += elapsed_ms;
  if (fx.spray_ms < SPRAY_EVERY_MS || speed < SPRAY_SLOW) return;
  fx.spray_ms = 0;
  add_puff(PUFF_SPRAY, fx.ball_at, heading + 180.0f,
    fmaxf(SPRAY_SMALLEST, fminf(1.0f, speed / SPRAY_FAST)));
}

static void age_effects(int elapsed_ms) {
  if (fx.grooved) {
    fx.groove_ms += elapsed_ms;
    if (fx.groove_ms > GROOVE_HOLD_MS) clear_groove();
  }
  for (int i = 0; i < PUFFS; i++) {
    if (fx.puffs[i].life_ms) fx.puffs[i].age_ms += elapsed_ms;
    if (fx.puffs[i].age_ms >= fx.puffs[i].life_ms) fx.puffs[i] = (struct puff){0};
  }
  if (fx.water_ms < 0) return;
  fx.water_ms += elapsed_ms;
  if (fx.water_ms > WATER_MS) fx.water_ms = -1;
}

static void stamp_groove(struct golf_spot from, struct golf_spot to) {
  const struct seg seg = {field_at(from.x), field_at(from.y), field_at(to.x), field_at(to.y)};
  const float groove = field_at(GROOVE_HALF);
  const float reach = field_at(RIDGE_REACH);
  const struct sprite_rect area = fx.groove_area;
  const int left = (int)floorf(fminf(seg.x1, seg.x2) - reach);
  const int top = (int)floorf(fminf(seg.y1, seg.y2) - reach);
  const int right = (int)ceilf(fmaxf(seg.x1, seg.x2) + reach);
  const int bottom = (int)ceilf(fmaxf(seg.y1, seg.y2) + reach);
  for (int y = top > area.y ? top : area.y; y <= bottom && y < area.y + area.height; y++) {
    for (int x = left > area.x ? left : area.x; x <= right && x < area.x + area.width; x++) {
      if (fx.view.zones[(size_t)y * (size_t)fx.view.board_px + (size_t)x] != GOLF_ZONE_SAND) {
        continue;
      }
      const float away = segment_distance(seg, (float)x + 0.5f, (float)y + 0.5f);
      if (away >= reach) continue;
      const float deep = away / groove;
      const int code = away < groove
        ? GROOVE_CODE + (int)lroundf((255 - GROOVE_CODE) * (1 - deep * deep))
        : 1 + (int)lroundf((GROOVE_CODE - 1) * sinf(PI_F * (away - groove) / (reach - groove)));
      uint8_t *mark = fx.groove + (size_t)(y - area.y) * (size_t)area.width + (size_t)(x - area.x);
      if (code > *mark) *mark = (uint8_t)code;
    }
  }
  fx.grooved = 1;
  fx.groove_ms = 0;
}

static void clear_groove(void) {
  memset(fx.groove, 0, (size_t)fx.groove_area.width * (size_t)fx.groove_area.height);
  fx.grooved = 0;
  fx.groove_ms = 0;
}

static void kick_sand(float heading) {
  add_puff(PUFF_DUST, fx.ball_at, heading, 1);
  add_puff(PUFF_SPRAY, fx.ball_at, heading + 180.0f, 1);
  add_puff(PUFF_SPRAY, fx.ball_at, heading + 180.0f, 1);
}

static void add_puff(enum puff_kind kind, struct golf_spot at, float degrees, float size) {
  const uint32_t seed = fx.puffs_made++ * SEED_STRIDE;
  const float side = fx.puffs_made % 2 ? SPRAY_SIDE : -SPRAY_SIDE;
  const float spread = kind == PUFF_SPRAY ? side + SPRAY_SPREAD * (2 * hashed(seed, 0) - 1) : 0;
  fx.puffs[fx.next_puff] = (struct puff){at.x, at.y, degrees + spread, size, 0,
    kind == PUFF_SPRAY ? SPRAY_MS : DUST_MS, kind, seed};
  fx.next_puff = (fx.next_puff + 1) % PUFFS;
}

static void draw_groove(const struct sprite_frame *frame) {
  if (!fx.grooved) return;
  const struct sprite_rect area = fx.groove_area;
  for (int y = 0; y < area.height; y++) {
    const int row_y = area.y + y;
    if (row_y < 0 || row_y >= frame->height) continue;
    uint32_t *row = frame->pixels + (size_t)row_y * (size_t)frame->stride;
    const uint8_t *marks = fx.groove + (size_t)y * (size_t)area.width;
    for (int x = 0; x < area.width; x++) {
      const int code = marks[x];
      const int row_x = area.x + x;
      if (!code || row_x < 0 || row_x >= frame->width) continue;
      const float share = code > GROOVE_CODE
        ? 1 - GROOVE_SHADE * (float)(code - GROOVE_CODE) / (255 - GROOVE_CODE)
        : 1 + RIDGE_LIFT * (float)code / GROOVE_CODE;
      row[row_x] = lit_share(row[row_x], share) | SPRITE_OPAQUE;
    }
  }
}

static void draw_water(const struct sprite_frame *frame) {
  if (fx.water_ms < 0) return;
  draw_wake(frame);
  draw_ripples(frame);
  draw_sinking_ball(frame);
  draw_bubbles(frame);
}

static void draw_sinking_ball(const struct sprite_frame *frame) {
  if (fx.water_ms >= SINK_MS || !fx.sink[0].pixels) return;
  const float t = share_of(fx.water_ms, SINK_MS);
  const struct golf_spot at = water_point(SINK_CARRY * ease_out(t));
  const int step = fx.water_ms * SINK_FRAMES / SINK_MS;
  const struct sprite_turn turn = {field_at(at.x), field_at(at.y), 1 - (1 - SINK_SMALLEST) * t, 0};
  sprite_draw_turned_within(frame, &fx.sink[step], turn, SPRITE_FULL_OPACITY, fx.view.zones);
}

static void draw_bubbles(const struct sprite_frame *frame) {
  const int age = fx.water_ms - BUBBLE_START_MS;
  if (age < 0 || age >= BUBBLE_FRAMES * BUBBLE_FRAME_MS) return;
  const int step = age / BUBBLE_FRAME_MS;
  const struct golf_spot at = water_point(SINK_CARRY);
  char name[16];
  snprintf(name, sizeof name, "bubbles-%d", step + 1);
  const struct sprite_image *bubbles = cell(name);
  const int opacity = shown_until(age, BUBBLE_FRAMES * BUBBLE_FRAME_MS);
  if (bubbles) {
    const struct sprite_turn turn = {field_at(at.x), field_at(at.y), 1, 0};
    sprite_draw_turned_within(frame, bubbles, turn, opacity, fx.view.zones);
    return;
  }
  for (int i = step; i < PLAIN_BUBBLES; i++) {
    const float angle = 2 * PI_F * (float)i / PLAIN_BUBBLES + hashed(SEED_MIX, i);
    const float reach = 3 + 4 * hashed(SEED_MIX, i + PLAIN_BUBBLES);
    const struct golf_spot bubble = {at.x + cosf(angle) * reach, at.y + sinf(angle) * reach};
    ring_within(frame, bubble, field_at(PLAIN_BUBBLE_RADIUS), line_px(PLAIN_LINE), WATER_DROP,
      opacity);
  }
}

static struct golf_spot heading_between(struct golf_spot from, struct golf_spot to) {
  const float length = hypotf(to.x - from.x, to.y - from.y);
  if (length <= 0) return (struct golf_spot){1, 0};
  return (struct golf_spot){(to.x - from.x) / length, (to.y - from.y) / length};
}

static struct golf_spot water_point(float ahead) {
  return (struct golf_spot){fx.water_at.x + fx.water_heading.x * ahead,
    fx.water_at.y + fx.water_heading.y * ahead};
}

static void draw_wake(const struct sprite_frame *frame) {
  if (fx.water_ms >= WAKE_HOLD_MS) return;
  const int opacity = WAKE_OPA;
  const struct golf_spot at = fx.water_at;
  const struct golf_spot heading = fx.water_heading;
  const float spread = WAKE_FIRST + (1 - WAKE_FIRST) * ease_out(share_of(fx.water_ms,
    WAKE_SPREAD_MS));
  const struct sprite_image *wake = cell("wake");
  if (wake) {
    const float scale = spread;
    const float ahead = (float)wake->width / 2 * scale;
    const struct sprite_turn turn = {field_at(at.x) + heading.x * ahead,
      field_at(at.y) + heading.y * ahead, scale,
      atan2f(heading.y, heading.x) * 180.0f / PI_F + 180};
    sprite_draw_turned_within(frame, wake, turn, opacity, fx.view.zones);
    return;
  }
  const float angle = atan2f(heading.y, heading.x);
  for (int side = -1; side <= 1; side += 2) {
    const float arm = angle + (float)side * PLAIN_WAKE_DEGREES * PI_F / 180.0f;
    const struct golf_spot end = {at.x + cosf(arm) * PLAIN_WAKE_LENGTH * spread,
      at.y + sinf(arm) * PLAIN_WAKE_LENGTH * spread};
    const struct seg seg = {field_at(at.x), field_at(at.y), field_at(end.x), field_at(end.y)};
    segment_within(frame, seg, line_px(PLAIN_LINE), WATER_FOAM, FOAM_OPA * opacity / 255);
  }
}

static void draw_ripples(const struct sprite_frame *frame) {
  const struct sprite_image *ripple = cell("ripple");
  for (int i = 0; i < RIPPLES; i++) {
    const int age = fx.water_ms - RIPPLE_START_MS - i * RIPPLE_GAP_MS;
    if (age < 0 || age >= RIPPLE_MS) continue;
    const float grown = RIPPLE_FIRST + (1 - RIPPLE_FIRST) * ease_out(share_of(age, RIPPLE_MS));
    const int opacity = shown_until(age, RIPPLE_MS);
    if (ripple) {
      const struct sprite_turn turn = {field_at(fx.water_at.x), field_at(fx.water_at.y), grown, 0};
      sprite_draw_turned_within(frame, ripple, turn, opacity * RIPPLE_OPA / 255, fx.view.zones);
      continue;
    }
    ring_within(frame, fx.water_at, field_at(PLAIN_RIPPLE_RADIUS) * grown, line_px(PLAIN_LINE),
      WATER_FOAM, FOAM_OPA * opacity / 255);
  }
}

static void draw_puff(const struct sprite_frame *frame, const struct puff *puff) {
  if (!puff->life_ms) return;
  const float t = ease_out(share_of(puff->age_ms, puff->life_ms));
  const int opacity = shown_until(puff->age_ms, puff->life_ms);
  if (cell("dust")) {
    draw_painted_puff(frame, puff, t, opacity);
    return;
  }
  draw_grains(frame, puff, t, opacity);
}

static void draw_painted_puff(const struct sprite_frame *frame, const struct puff *puff, float t,
  int opacity) {
  const float x = field_at(puff->x);
  const float y = field_at(puff->y);
  const struct sprite_image *dust = cell("dust");
  if (puff->kind == PUFF_DUST) {
    const struct sprite_turn turn = {x, y, (0.45f + 0.35f * t) * puff->size, 0};
    sprite_draw_turned(frame, dust, turn, opacity);
    return;
  }
  const float angle = puff->degrees * PI_F / 180.0f;
  const float reach = field_at(SPRAY_START + SPRAY_SLIDE * t);
  const struct sprite_turn turn = {x + cosf(angle) * reach, y + sinf(angle) * reach,
    (SPRAY_FIRST + SPRAY_GROWTH * t) * puff->size, puff->degrees};
  sprite_draw_turned(frame, dust, turn, opacity);
}

static void draw_grains(const struct sprite_frame *frame, const struct puff *puff, float t,
  int opacity) {
  const int dust = puff->kind == PUFF_DUST;
  for (int i = 0; i < (dust ? DUST_GRAINS : GRAINS); i++) {
    const float turn = dust ? 360.0f * (float)i / DUST_GRAINS + 20 * hashed(puff->seed, i)
      : puff->degrees + SPRAY_SPREAD * (2 * hashed(puff->seed, i) - 1);
    const float angle = turn * PI_F / 180.0f;
    const float reach = (dust ? 4 + 10 * t : 3 + 14 * t) * (0.6f + 0.4f * hashed(puff->seed,
      i + GRAINS)) * puff->size;
    const float grown = 0.7f + 0.6f * hashed(puff->seed, i + 2 * GRAINS);
    const float radius = field_at(GRAIN_RADIUS) * grown;
    sprite_disc(frame, field_at(puff->x + cosf(angle) * reach),
      field_at(puff->y + sinf(angle) * reach), radius, SAND_GRAIN, opacity);
  }
}

static void draw_splash(const struct sprite_frame *frame) {
  const int life = CROWN_FRAMES * CROWN_FRAME_MS;
  if (fx.water_ms < 0 || fx.water_ms >= life) return;
  char name[16];
  snprintf(name, sizeof name, "crown-%d", fx.water_ms / CROWN_FRAME_MS + 1);
  const struct sprite_image *crown = cell(name);
  if (!crown) {
    draw_plain_crown(frame);
    return;
  }
  const struct golf_spot at = fx.water_at;
  const float ahead = (float)crown->width * (0.5f - CROWN_ANCHOR);
  const struct sprite_turn turn = {field_at(at.x) + fx.water_heading.x * ahead,
    field_at(at.y) + fx.water_heading.y * ahead, 1,
    atan2f(fx.water_heading.y, fx.water_heading.x) * 180.0f / PI_F};
  sprite_draw_turned(frame, crown, turn, shown_until(fx.water_ms, life));
}

static void draw_plain_crown(const struct sprite_frame *frame) {
  const int life = CROWN_FRAMES * CROWN_FRAME_MS;
  const float t = ease_out(share_of(fx.water_ms, life));
  const int opacity = shown_until(fx.water_ms, life);
  const float x = field_at(fx.water_at.x);
  const float y = field_at(fx.water_at.y);
  sprite_ring(frame, x, y, field_at(PLAIN_CROWN_RADIUS * (0.4f + 0.6f * t)), line_px(PLAIN_LINE),
    WATER_DROP, opacity);
  const float heading = atan2f(fx.water_heading.y, fx.water_heading.x);
  for (int i = 0; i < DROPLETS; i++) {
    const float spread = DROPLET_SPREAD * PI_F / 180.0f * (2 * hashed(SEED_MIX, i) - 1);
    const float reach = field_at(6 + 26 * t * (0.6f + 0.4f * hashed(SEED_MIX, i + DROPLETS)));
    sprite_disc(frame, x + cosf(heading + spread) * reach, y + sinf(heading + spread) * reach,
      field_at(DROPLET_RADIUS) * (1 - 0.4f * t), WATER_DROP, opacity);
  }
}

static void ring_within(const struct sprite_frame *frame, struct golf_spot centre, float radius,
  float width, uint32_t colour, int opacity) {
  const float x = field_at(centre.x);
  const float y = field_at(centre.y);
  const float reach = radius + width;
  for (int row_y = (int)floorf(y - reach); row_y <= (int)ceilf(y + reach); row_y++) {
    if (row_y < 0 || row_y >= frame->height) continue;
    uint32_t *row = frame->pixels + (size_t)row_y * (size_t)frame->stride;
    const uint8_t *inside = fx.view.zones + (size_t)row_y * (size_t)fx.view.board_px;
    for (int row_x = (int)floorf(x - reach); row_x <= (int)ceilf(x + reach); row_x++) {
      if (row_x < 0 || row_x >= frame->width || inside[row_x] <= GOLF_ZONE_SAND) continue;
      const float away = fabsf(hypotf((float)row_x + 0.5f - x, (float)row_y + 0.5f - y) - radius);
      const float cover = fminf(1.0f, fmaxf(0.0f, width / 2 - away + 0.5f));
      if (cover > 0) blend_at(row + row_x, colour, (int)lroundf(cover * (float)opacity *
        (float)inside[row_x] / 255));
    }
  }
}

static void segment_within(const struct sprite_frame *frame, struct seg seg, float width,
  uint32_t colour, int opacity) {
  const float reach = width;
  for (int row_y = (int)floorf(fminf(seg.y1, seg.y2) - reach);
    row_y <= (int)ceilf(fmaxf(seg.y1, seg.y2) + reach); row_y++) {
    if (row_y < 0 || row_y >= frame->height) continue;
    uint32_t *row = frame->pixels + (size_t)row_y * (size_t)frame->stride;
    const uint8_t *inside = fx.view.zones + (size_t)row_y * (size_t)fx.view.board_px;
    for (int row_x = (int)floorf(fminf(seg.x1, seg.x2) - reach);
      row_x <= (int)ceilf(fmaxf(seg.x1, seg.x2) + reach); row_x++) {
      if (row_x < 0 || row_x >= frame->width || inside[row_x] <= GOLF_ZONE_SAND) continue;
      const float away = segment_distance(seg, (float)row_x + 0.5f, (float)row_y + 0.5f);
      const float cover = fminf(1.0f, fmaxf(0.0f, width / 2 - away + 0.5f));
      if (cover > 0) blend_at(row + row_x, colour, (int)lroundf(cover * (float)opacity *
        (float)inside[row_x] / 255));
    }
  }
}

static void blend_at(uint32_t *pixel, uint32_t colour, int opacity) {
  if (opacity <= 0) return;
  *pixel = sprite_mix(*pixel, sprite_premultiply(colour | (uint32_t)opacity << 24));
}

static float segment_distance(struct seg seg, float x, float y) {
  const float across = seg.x2 - seg.x1;
  const float down = seg.y2 - seg.y1;
  const float length = across * across + down * down;
  const float t = length > 0 ? fminf(1.0f, fmaxf(0.0f, ((x - seg.x1) * across +
    (y - seg.y1) * down) / length)) : 0;
  return hypotf(x - seg.x1 - across * t, y - seg.y1 - down * t);
}

static int shown_until(int age_ms, int life_ms) {
  return age_ms < life_ms ? SPRITE_FULL_OPACITY : 0;
}

static const struct sprite_image *cell(const char *name) {
  return fx.view.sheet ? sprite_sheet_find(fx.view.sheet, name) : NULL;
}

static float field_at(float units) {
  return units * (float)fx.view.board_px / UNITS_WIDE;
}

static float line_px(float design_px) {
  return design_px * (float)fx.view.board_px / UI_WIDE;
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

static float share_of(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
}

static float hashed(uint32_t seed, int index) {
  uint32_t mixed = seed ^ (uint32_t)(index + 1) * SEED_STRIDE;
  mixed ^= mixed >> 16;
  mixed *= SEED_MIX;
  mixed ^= mixed >> 13;
  return (float)(mixed & 0xffffU) / 65535.0f;
}

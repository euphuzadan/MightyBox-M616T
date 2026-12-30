#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fonts.h"
#include "ui_digit_groups.h"
#include "ui_internal.h"
#include "ui_racer_look.h"

#define BAND ui_px(6)
#define BLACK 0x000000
#define WHITE 0xffffff
#define TEXT_LIMIT 48

enum shape { SHAPE_CAR, SHAPE_CHIP, SHAPE_AIR_CHIP, SHAPE_LOG, SHAPE_CONE, SHAPE_ARROW };

struct car_look {
  float centre;
  float bottom;
  float width;
  uint32_t colour;
  float lean;
  float tilt;
  float squash;
  int signal;
  lv_opa_t opacity;
  uint32_t lights;
};

struct scene {
  struct racer_land_look look;
  uint32_t sky;
  int light;
  int night;
  int key;
};

struct shape_spot {
  float ahead;
  uint8_t shape;
  uint8_t lane;
  uint8_t index;
  uint8_t part;
};

struct shape_list {
  int count;
  struct shape_spot spots[RACER_MOST_SHAPES];
};

struct racer_shadow_spot {
  float ahead;
  float x;
  float width;
  float lift;
};


static lv_obj_t *sky;
static lv_obj_t *road;
static lv_obj_t *pill;
static lv_obj_t *pill_chip;
static lv_obj_t *pill_label;
static lv_obj_t *toast;
static lv_obj_t *gate;
static lv_obj_t *knob;
static lv_obj_t *gear_cap;
static lv_obj_t *speed_plate;
static lv_obj_t *speed_digits;
static lv_obj_t *speed_unit;
static lv_obj_t *rate_plate;
static lv_obj_t *rate_label;
static lv_obj_t *shift_hint;
static lv_font_t *current_font;
static int shift_hint_ms;
static int shift_hint_seen;
static int shown_gear;
static int shown_kmh;
static int speed_ms;
static const struct racer_game *shown;
static lv_obj_t *drawing;
static struct scene scene;
static int pill_mode;
static int sky_key;
static int toast_ms;
static int board_px;
static int clock_ms;

static void draw_sky(lv_event_t *event);
static void draw_sun_and_moon(lv_layer_t *layer, const lv_area_t *box, float shift);
static void draw_road(lv_event_t *event);
static void draw_bands(lv_layer_t *layer, const lv_area_t *box);
static int in_gap(float ahead);
static void draw_props(lv_layer_t *layer, const lv_area_t *box);
static void draw_prop(lv_layer_t *layer, const lv_area_t *box, const struct racer_spot *spot,
  int index);
static void draw_flat(lv_layer_t *layer, const lv_area_t *box);
static void draw_jump_flat(lv_layer_t *layer, const lv_area_t *box, const struct racer_jump *jump);
static void draw_patch(lv_layer_t *layer, const lv_area_t *box, const struct racer_hazard *hazard);
static void draw_lane_bar(lv_layer_t *layer, const lv_area_t *box, float ahead, int lane,
  float width_share, float height, uint32_t colour);
static void draw_shapes(lv_layer_t *layer, const lv_area_t *box, const struct shape_list *list);
static void gather_shapes(struct shape_list *list);
static void draw_shadows(lv_layer_t *layer, const lv_area_t *box, const struct shape_list *list);
static void draw_prop_shadows(lv_layer_t *layer, const lv_area_t *box);
static void draw_gap_shadows(lv_layer_t *layer, const lv_area_t *box);
static void draw_shape_shadow(lv_layer_t *layer, const lv_area_t *box,
  const struct shape_spot *spot);
static void draw_player_shadow(lv_layer_t *layer, const lv_area_t *box);
static void draw_shadow(lv_layer_t *layer, const lv_area_t *box,
  const struct racer_shadow_spot *spot);
static void draw_shard_shadows(lv_layer_t *layer, const lv_area_t *box);
static void draw_ring_shadow(lv_layer_t *layer, const lv_area_t *box, float x, float ground,
  float raised, float spread, float scale);
static void draw_bar_shadow(lv_layer_t *layer, const lv_area_t *box, float x, float ground,
  float width, float lift);
static int fill_shapes(struct shape_spot *list);
static float shadow_drift(void);
static void draw_shape(lv_layer_t *layer, const lv_area_t *box, const struct shape_spot *spot);
static void draw_chip(lv_layer_t *layer, const lv_area_t *box, float ahead, float x, float rise);
static void draw_prize(lv_layer_t *layer, const lv_area_t *box, float ahead, float x, float rise,
  int prize);
static void outline(lv_layer_t *layer, const lv_area_t *box, const float spot[4], uint32_t colour,
  int radius, int width);
static void draw_shard_ring(lv_layer_t *layer, const lv_area_t *box, float x, float y,
  float spread, float scale, uint32_t colour);
static void draw_traffic(lv_layer_t *layer, const lv_area_t *box, const struct racer_item *item);
static void draw_player(lv_layer_t *layer, const lv_area_t *box);
static void draw_shards(lv_layer_t *layer, const lv_area_t *box);
static void draw_car(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car);
static void draw_part(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car,
  const float part[4], uint32_t colour, float rounding);
static void fill(lv_layer_t *layer, const lv_area_t *box, const float spot[4], uint32_t colour,
  int radius, lv_opa_t opacity);
static void build_scene(void);
static int land_step(int *to_land);
static int light_step(void);
static uint32_t land_colour(const uint32_t *from, const uint32_t *to, int step);
static uint32_t lit(uint32_t colour, int from, int to, int step);
static uint32_t tinted(uint32_t colour, int light);
static uint32_t distant(uint32_t colour, float ahead);
static void build_strip(lv_obj_t *board);
static void build_speed(lv_obj_t *board);
static void build_rate(lv_obj_t *board);
static void build_shift_hint(lv_obj_t *board);
static void draw_shield(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car);
static lv_point_precise_t shield_place(const lv_area_t *box, const struct car_look *car,
  struct racer_shield_point point);
static void draw_burst(lv_layer_t *layer, const lv_area_t *box);
static void draw_flames(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car);
static void draw_smoke(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car);
static void draw_brake_glow(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car);
static void show_pill(void);
static void show_toast(int elapsed_ms);
static void show_strip(void);
static void centre_capitals(lv_obj_t *label);
static lv_obj_t *plain_box(lv_obj_t *parent, int x, int y, int width, int height,
  uint32_t colour);
static void show_speed(int elapsed_ms);
static void show_rate(void);
static void show_shift_hint(int elapsed_ms);
static int sky_offset(void);
static float wrap(float x);
static float mock_px(float mock);
static float field_px(float units);
static float board_width(void);
static float horizon(void);
static float road_half(void);
static uint32_t mix_colour(uint32_t colour, uint32_t toward, lv_opa_t share);
static float ease_out(float t);

void ui_racer_build(lv_obj_t *board) {
  lv_obj_update_layout(board);
  const int width = lv_obj_get_width(board);
  const int height = lv_obj_get_height(board);
  board_px = width;
  const int top = (int)lroundf(horizon());
  sky = lv_obj_create(board);
  lv_obj_remove_style_all(sky);
  lv_obj_remove_flag(sky, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(sky, width, top);
  lv_obj_add_event_cb(sky, draw_sky, LV_EVENT_DRAW_MAIN, NULL);
  road = lv_obj_create(board);
  lv_obj_remove_style_all(road);
  lv_obj_remove_flag(road, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(road, 0, top);
  lv_obj_set_size(road, width, height - top);
  lv_obj_add_event_cb(road, draw_road, LV_EVENT_DRAW_MAIN, NULL);
  pill = ui_card(board, LV_SIZE_CONTENT, (int)lroundf(mock_px(RACER_PILL_HEIGHT)));
  lv_obj_set_style_bg_color(pill, lv_color_hex(COLOUR_SURFACE_3), 0);
  lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_all(pill, 0, 0);
  lv_obj_set_style_pad_hor(pill, (int)lroundf(mock_px(RACER_PILL_PAD)), 0);
  lv_obj_set_style_pad_column(pill, (int)lroundf(mock_px(RACER_PILL_CHIP / 2)), 0);
  lv_obj_set_style_border_width(pill, 0, 0);
  lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, (int)lroundf(mock_px(RACER_PILL_Y)));
  pill_chip = lv_obj_create(pill);
  lv_obj_remove_style_all(pill_chip);
  const int chip_size = (int)lroundf(mock_px(RACER_PILL_CHIP));
  lv_obj_set_size(pill_chip, chip_size, chip_size);
  lv_obj_set_style_radius(pill_chip, (int)lroundf(mock_px(6)), 0);
  lv_obj_set_style_bg_color(pill_chip, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_bg_opa(pill_chip, LV_OPA_COVER, 0);
  lv_obj_add_flag(pill_chip, LV_OBJ_FLAG_HIDDEN);
  pill_label = ui_text(pill, ui_fonts.section, COLOUR_TEXT_1, "");
  centre_capitals(pill_label);
  toast = ui_text(board, ui_fonts.section, COLOUR_BRAND_YELLOW, "+100 m");
  lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
  build_strip(board);
  build_speed(board);
  build_rate(board);
  build_shift_hint(board);
  pill_mode = 0;
  sky_key = -1;
  toast_ms = 0;
}

void ui_racer_draw(const struct racer_game *game, int elapsed_ms) {
  shown = game;
  clock_ms += elapsed_ms;
  build_scene();
  if (scene.key != sky_key) {
    sky_key = scene.key;
    lv_obj_invalidate(sky);
  }
  lv_obj_invalidate(road);
  show_pill();
  show_toast(elapsed_ms);
  show_strip();
  show_speed(elapsed_ms);
  show_rate();
  show_shift_hint(elapsed_ms);
}

void ui_racer_take_chip(int points) {
  toast_ms = RACER_TOAST_MS;
  char metres[TEXT_LIMIT];
  ui_group_digits(points, metres, sizeof metres);
  lv_label_set_text_fmt(toast, "+%s m", metres);
  lv_obj_remove_flag(toast, LV_OBJ_FLAG_HIDDEN);
  show_toast(0);
}

void ui_racer_hide_hud(void) {
  lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(gate, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(gear_cap, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(speed_plate, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(rate_plate, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(shift_hint, LV_OBJ_FLAG_HIDDEN);
  shift_hint_ms = 0;
  shown_gear = 0;
}

void ui_racer_forget(void) {
  sky = NULL;
  road = NULL;
  pill = NULL;
  pill_chip = NULL;
  pill_label = NULL;
  toast = NULL;
  gate = NULL;
  knob = NULL;
  gear_cap = NULL;
  speed_plate = NULL;
  speed_digits = NULL;
  speed_unit = NULL;
  rate_plate = NULL;
  rate_label = NULL;
  shift_hint = NULL;
  shift_hint_ms = 0;
  shown = NULL;
  drawing = NULL;
}

int ui_racer_shift_hint_seen(void) {
  return shift_hint_seen;
}

void ui_racer_note_shift_hint_seen(void) {
  shift_hint_seen = 1;
}

void ui_racer_metres(int metres, char *out, size_t size) {
  ui_group_digits(metres, out, size);
}

static void build_strip(lv_obj_t *board) {
  if (!current_font) {
    current_font = lv_tiny_ttf_create_data(figtree_bold, figtree_bold_size,
      ui_px(RACER_GEAR_CURRENT_FONT_PX));
  }
  const int width = (int)lroundf(mock_px(RACER_GATE_WIDTH));
  const int height = (int)lroundf(mock_px(RACER_GATE_HEIGHT));
  gate = plain_box(board, (int)lroundf(mock_px(RACER_GATE_X)),
    (int)lroundf(mock_px(RACER_GATE_TOP)), width, height, COLOUR_SURFACE_3);
  lv_obj_set_style_radius(gate, (int)lroundf(mock_px(RACER_GATE_RADIUS)), 0);
  for (int slot = 0; slot < RACER_SLOTS; slot++) {
    const float *part = racer_gate_slot(slot);
    lv_obj_t *cut = plain_box(gate, (int)lroundf(part[0] * width), (int)lroundf(part[1] * height),
      (int)lroundf(part[2] * width), (int)lroundf(part[3] * height), RACER_GATE_SLOT);
    lv_obj_set_style_radius(cut, LV_RADIUS_CIRCLE, 0);
  }
  for (int gear = 1; gear <= RACER_GEARS; gear++) {
    lv_obj_t *numeral = ui_text(gate, ui_body_bold_font(), COLOUR_TEXT_2, "");
    lv_label_set_text_fmt(numeral, "%d", gear);
    centre_capitals(numeral);
    lv_obj_update_layout(numeral);
    const struct racer_gate_spot *spot = racer_gate_number(gear);
    lv_obj_set_pos(numeral, (int)lroundf(spot->x * width) - lv_obj_get_width(numeral) / 2,
      (int)lroundf(spot->y * height) - lv_obj_get_height(numeral) / 2);
  }
  const int knob_size = (int)lroundf(mock_px(RACER_KNOB));
  knob = plain_box(gate, 0, 0, knob_size, knob_size, RACER_GATE_KNOB);
  lv_obj_set_style_radius(knob, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_color(knob, lv_color_hex(RACER_GATE_KNOB_RIM), 0);
  lv_obj_set_style_border_width(knob, ui_px(RACER_KNOB_RIM_PX), 0);
  const int cap_size = (int)lroundf(mock_px(RACER_GEAR_CURRENT));
  gear_cap = plain_box(board, (int)lroundf(mock_px(racer_cap_left())),
    (int)lroundf(mock_px(RACER_GATE_TOP)), cap_size, cap_size, COLOUR_BRAND_YELLOW);
  lv_obj_set_style_radius(gear_cap, (int)lroundf(mock_px(RACER_GEAR_RADIUS)), 0);
  lv_obj_t *numeral = ui_text(gear_cap, current_font ? current_font : ui_fonts.section, COLOUR_BG,
    "1");
  lv_obj_center(numeral);
  shown_gear = 0;
}

static void centre_capitals(lv_obj_t *label) {
  const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
  lv_obj_set_style_translate_y(label, -ui_capital_centre_offset(font), 0);
}

static lv_obj_t *plain_box(lv_obj_t *parent, int x, int y, int width, int height,
  uint32_t colour) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(box, x, y);
  lv_obj_set_size(box, width, height);
  lv_obj_set_style_bg_color(box, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  return box;
}

static void build_speed(lv_obj_t *board) {
  speed_plate = lv_obj_create(board);
  lv_obj_remove_style_all(speed_plate);
  lv_obj_remove_flag(speed_plate, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(speed_plate, (int)lroundf(mock_px(RACER_SPEED_WIDTH)),
    (int)lroundf(mock_px(RACER_SPEED_HEIGHT)));
  lv_obj_set_pos(speed_plate, (int)lroundf(mock_px(racer_cap_left())),
    (int)lroundf(mock_px(RACER_SPEED_TOP)));
  lv_obj_set_style_radius(speed_plate, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(speed_plate, lv_color_hex(COLOUR_SURFACE_3), 0);
  lv_obj_set_style_bg_opa(speed_plate, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(speed_plate, (int)lroundf(mock_px(RACER_SPEED_PAD)), 0);
  lv_obj_set_flex_flow(speed_plate, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(speed_plate, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(speed_plate, ui_px(6), 0);
  speed_digits = ui_text(speed_plate, ui_fonts.section, COLOUR_TEXT_1, "");
  speed_unit = ui_text(speed_plate, ui_fonts.section, COLOUR_TEXT_2, "km/h");
  centre_capitals(speed_digits);
  centre_capitals(speed_unit);
  shown_kmh = -1;
  speed_ms = 0;
}

static void build_rate(lv_obj_t *board) {
  rate_plate = ui_card(board, LV_SIZE_CONTENT, (int)lroundf(mock_px(RACER_GEAR_CURRENT)));
  lv_obj_set_style_bg_color(rate_plate, lv_color_hex(COLOUR_SURFACE_3), 0);
  lv_obj_set_style_radius(rate_plate, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_all(rate_plate, 0, 0);
  lv_obj_set_style_pad_hor(rate_plate, (int)lroundf(mock_px(RACER_RATE_PAD)), 0);
  lv_obj_set_style_border_width(rate_plate, 0, 0);
  rate_label = ui_text(rate_plate, ui_fonts.section, COLOUR_BRAND_YELLOW, "");
  centre_capitals(rate_label);
  lv_obj_center(rate_label);
  lv_obj_set_pos(rate_plate, (int)lroundf(mock_px(racer_rate_left())),
    (int)lroundf(mock_px(RACER_GATE_TOP)));
  lv_obj_add_flag(rate_plate, LV_OBJ_FLAG_HIDDEN);
}

static void build_shift_hint(lv_obj_t *board) {
  shift_hint = ui_hint_bar(board, LV_SIZE_CONTENT, 0);
  ui_key_hint(shift_hint, "OK", "Faster");
  lv_obj_update_layout(shift_hint);
  lv_obj_set_pos(shift_hint, (int)lroundf(mock_px(racer_rate_left())),
    (int)lroundf(mock_px(RACER_GATE_TOP + RACER_GEAR_CURRENT / 2)) -
    lv_obj_get_height(shift_hint) / 2);
  shift_hint_ms = shift_hint_seen ? 0 : RACER_SHIFT_HINT_MS;
  shift_hint_seen = 1;
  if (!shift_hint_ms) lv_obj_add_flag(shift_hint, LV_OBJ_FLAG_HIDDEN);
}

static void draw_sky(lv_event_t *event) {
  if (!shown) return;
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_area_t box;
  drawing = sky;
  lv_obj_get_coords(sky, &box);
  const float shift = (float)sky_offset();
  const float whole[4] = {0, 0, board_width(), horizon()};
  fill(layer, &box, whole, scene.sky, 0, LV_OPA_COVER);
  draw_sun_and_moon(layer, &box, shift);
  const int coast = shown->land == RACER_COAST;
  if (coast) {
    const float sea[4] = {0, horizon() - mock_px(RACER_SEA_HEIGHT), board_width() / 2,
      mock_px(RACER_SEA_HEIGHT)};
    fill(layer, &box, sea, tinted(RACER_SEA_COLOUR, scene.light), 0, LV_OPA_COVER);
  }
  const uint32_t tones[3] = {scene.look.hill_near, scene.look.hill_far,
    scene.light == RACER_DUSK ? RACER_DUSK_SUN : scene.look.hill_accent};
  const int flat = shown->land == RACER_DESERT;
  for (size_t i = 0; i < sizeof racer_hills / sizeof racer_hills[0]; i++) {
    const struct racer_hill *hill = &racer_hills[i];
    const float x = wrap(mock_px(hill->x) + shift);
    if (coast && x + mock_px(hill->width) < board_width() / 2) continue;
    const float spot[4] = {x, horizon() - mock_px(hill->height), mock_px(hill->width),
      mock_px(hill->height + 12)};
    fill(layer, &box, spot, tones[hill->tone], (int)lroundf(mock_px(flat ? 4 : 14)),
      LV_OPA_COVER);
  }
}

static void draw_sun_and_moon(lv_layer_t *layer, const lv_area_t *box, float shift) {
  if (scene.night) {
    for (size_t i = 0; i < sizeof racer_stars / sizeof racer_stars[0]; i++) {
      const float star[4] = {mock_px(racer_stars[i][0]), mock_px(racer_stars[i][1]),
        mock_px(RACER_STAR_SIZE), mock_px(RACER_STAR_SIZE)};
      fill(layer, box, star, RACER_STAR_COLOUR, (int)lroundf(mock_px(3)), LV_OPA_COVER);
    }
    const float moon[4] = {wrap(mock_px(RACER_BODY_X - RACER_MOON_SIZE / 2) + shift),
      mock_px(RACER_BODY_Y - RACER_MOON_SIZE / 2), mock_px(RACER_MOON_SIZE),
      mock_px(RACER_MOON_SIZE)};
    fill(layer, box, moon, RACER_MOON_COLOUR, (int)lroundf(mock_px(RACER_MOON_SIZE / 2)),
      LV_OPA_COVER);
    return;
  }
  const uint32_t colour = scene.light == RACER_DUSK ? RACER_DUSK_SUN : RACER_SUN_COLOUR;
  const float sun[4] = {wrap(mock_px(RACER_BODY_X - RACER_SUN_SIZE / 2) + shift),
    mock_px(RACER_BODY_Y - RACER_SUN_SIZE / 2), mock_px(RACER_SUN_SIZE), mock_px(RACER_SUN_SIZE)};
  fill(layer, box, sun, colour, (int)lroundf(mock_px(18)), LV_OPA_COVER);
}

static void draw_road(lv_event_t *event) {
  if (!shown) return;
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_area_t box;
  drawing = road;
  lv_obj_get_coords(road, &box);
  box.y1 -= (int32_t)lroundf(horizon());
  draw_bands(layer, &box);
  static struct shape_list shapes;
  gather_shapes(&shapes);
  draw_flat(layer, &box);
  draw_shadows(layer, &box, &shapes);
  draw_props(layer, &box);
  draw_shapes(layer, &box, &shapes);
  draw_player(layer, &box);
  draw_shards(layer, &box);
}

static void draw_bands(lv_layer_t *layer, const lv_area_t *box) {
  const float width = board_width();
  const float height = (float)(lv_area_get_height(box));
  const float top = horizon();
  const float ground[4] = {0, top, width, height - top};
  fill(layer, box, ground, scene.look.ground_dark, 0, LV_OPA_COVER);
  const int coast = shown->land == RACER_COAST;
  const uint32_t road_dark = mix_colour(COLOUR_SURFACE_2, BLACK, RACER_ROAD_DARK_SHARE);
  const uint32_t light_dark = mix_colour(RACER_ROAD_LIGHT, BLACK, RACER_ROAD_DARK_SHARE);
  for (float y = top + mock_px(RACER_ROAD_GAP); y < height; y += (float)BAND) {
    const float share = (y + (float)BAND / 2 - top) / (height - top);
    const float depth = 1.0f / share;
    const float ahead = (depth - 1.0f) * RACER_DEPTH_METRES;
    const float band = (float)BAND;
    if (in_gap(ahead)) {
      const float hole[4] = {0, y, width, band};
      fill(layer, box, hole, COLOUR_BG, 0, LV_OPA_COVER);
      continue;
    }
    const float half = road_half() * share;
    const float centre = width / 2 + racer_road_offset(shown, depth) * road_half() * share;
    const int stripe = racer_stripe(shown, depth);
    if (!stripe) {
      const float light[4] = {0, y, width, band};
      fill(layer, box, light, scene.look.ground_light, 0, LV_OPA_COVER);
    }
    const float rumble = half * (RACER_RUMBLE_EDGE - RACER_ROAD_EDGE);
    if (coast) {
      const float sand = half * RACER_SAND_SHARE;
      const float left_sand[4] = {centre - half - rumble - sand, y, sand, band};
      const float right_sand[4] = {centre + half + rumble, y, sand, band};
      fill(layer, box, left_sand, scene.look.verge, 0, LV_OPA_COVER);
      fill(layer, box, right_sand, scene.look.verge, 0, LV_OPA_COVER);
    }
    const uint32_t rumble_colour = stripe ? COLOUR_BRAND_ORANGE : COLOUR_TEXT_1;
    const float left[4] = {centre - half - rumble, y, rumble, band};
    const float right[4] = {centre + half, y, rumble, band};
    const float surface[4] = {centre - half, y, 2 * half, band};
    const int dark = scene.night && ahead > RACER_NIGHT_SIGHT;
    const uint32_t surface_colour = stripe ? (dark ? road_dark : COLOUR_SURFACE_2)
      : (dark ? light_dark : RACER_ROAD_LIGHT);
    fill(layer, box, left, dark ? distant(rumble_colour, ahead) : rumble_colour, 0, LV_OPA_COVER);
    fill(layer, box, right, dark ? distant(rumble_colour, ahead) : rumble_colour, 0, LV_OPA_COVER);
    fill(layer, box, surface, surface_colour, 0, LV_OPA_COVER);
    if (!stripe) continue;
    for (int side = -1; side <= 1; side += 2) {
      const float dash = half * RACER_DASH_SHARE;
      const float line[4] = {centre + (float)side * half / 3 - dash / 2, y, dash, band};
      fill(layer, box, line, COLOUR_TEXT_4, 0, LV_OPA_COVER);
    }
  }
}

static int in_gap(float ahead) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &shown->jumps[i];
    if (!jump->ramps || !jump->gap) continue;
    const float from = jump->ahead + jump->flight * RACER_GAP_FROM;
    const float to = jump->ahead + jump->flight * RACER_GAP_TO;
    if (ahead >= from && ahead < to) return 1;
  }
  return 0;
}

static void draw_props(lv_layer_t *layer, const lv_area_t *box) {
  for (int side = -1; side <= 1; side += 2) {
    const float offset = side < 0 ? 0.0f : RACER_PROP_METRES / 2;
    const int first = (int)ceilf((shown->travelled - offset) / RACER_PROP_METRES);
    for (int k = first + RACER_PROPS_A_SIDE - 1; k >= first; k--) {
      const float ahead = (float)k * RACER_PROP_METRES + offset - shown->travelled;
      struct racer_spot spot;
      if (ahead < 0 || !racer_project_at(shown, ahead, (float)side * RACER_PROP_X, &spot)) continue;
      draw_prop(layer, box, &spot, k);
    }
  }
}

static void draw_prop(lv_layer_t *layer, const lv_area_t *box, const struct racer_spot *spot,
  int index) {
  const float size = field_px(RACER_CAR_SIZE) * spot->scale;
  const float x = field_px(spot->x);
  const float bottom = field_px(spot->bottom);
  const uint32_t prop = scene.look.prop;
  const uint32_t top = scene.look.prop_top;
  const int land = shown->land;
  if (land == RACER_COAST) {
    const float post[4] = {x - size * 0.04f, bottom - size * 0.4f, size * 0.08f, size * 0.4f};
    fill(layer, box, post, prop, (int)lroundf(size * 0.03f), LV_OPA_COVER);
    return;
  }
  if (land == RACER_DESERT) {
    const float trunk[4] = {x - size * 0.06f, bottom - size * 0.7f, size * 0.12f, size * 0.7f};
    const float arm[4] = {x + size * 0.06f, bottom - size * 0.5f, size * 0.1f, size * 0.28f};
    fill(layer, box, trunk, prop, (int)lroundf(size * 0.06f), LV_OPA_COVER);
    fill(layer, box, arm, top, (int)lroundf(size * 0.05f), LV_OPA_COVER);
    return;
  }
  if (land == RACER_CITY) {
    const float tall = index % 3 == 0 ? 1.6f : index % 3 == 1 ? 1.1f : 1.35f;
    const float building[4] = {x - size * 0.3f, bottom - size * tall, size * 0.6f, size * tall};
    fill(layer, box, building, prop, (int)lroundf(size * 0.05f), LV_OPA_COVER);
    for (int row = 0; row < 2; row++) {
      const float window[4] = {x - size * 0.12f, bottom - size * tall * (0.8f - 0.35f * row),
        size * 0.24f, size * 0.14f};
      fill(layer, box, window, scene.night ? RACER_WINDOW_COLOUR : top, (int)lroundf(size * 0.03f),
        LV_OPA_COVER);
    }
    return;
  }
  const float trunk[4] = {x - size * 0.05f, bottom - size * 0.3f, size * 0.1f, size * 0.3f};
  const float crown[4] = {x - size * 0.25f, bottom - size * 0.8f, size * 0.5f, size * 0.55f};
  fill(layer, box, trunk, land == RACER_SNOW ? RACER_LOG_COLOUR : prop, 0, LV_OPA_COVER);
  fill(layer, box, crown, land == RACER_SNOW ? prop : top, (int)lroundf(size * 0.12f),
    LV_OPA_COVER);
  if (land != RACER_SNOW) return;
  const float cap[4] = {x - size * 0.2f, bottom - size * 0.82f, size * 0.4f, size * 0.2f};
  fill(layer, box, cap, top, (int)lroundf(size * 0.1f), LV_OPA_COVER);
}

static void draw_flat(lv_layer_t *layer, const lv_area_t *box) {
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &shown->hazards[i];
    if (hazard->kind == RACER_SAND || hazard->kind == RACER_ICE) draw_patch(layer, box, hazard);
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    if (shown->jumps[i].ramps) draw_jump_flat(layer, box, &shown->jumps[i]);
  }
}

static void draw_jump_flat(lv_layer_t *layer, const lv_area_t *box, const struct racer_jump *jump) {
  const int dashes = racer_tour_of(shown->stage) < RACER_DASH_TOUR;
  for (int lane = 0; lane < RACER_LANES; lane++) {
    if (!(jump->ramps & 1u << lane)) continue;
    for (float back = RACER_DASH_REACH; dashes && back > RACER_RAMP_METRES + 1;
      back -= RACER_DASH_METRES) {
      draw_lane_bar(layer, box, jump->ahead - back, lane, 0.08f, 0.05f,
        distant(COLOUR_PRIMARY, jump->ahead - back));
    }
    for (int bar = 0; bar < RACER_RAMP_BARS; bar++) {
      const float share = (float)(bar + 1) / RACER_RAMP_BARS;
      const float ahead = jump->ahead - RACER_RAMP_METRES * (1.0f - share * 0.85f);
      const uint32_t colour = mix_colour(COLOUR_PRIMARY, COLOUR_BG, (lv_opa_t)(150 - 75 * bar));
      draw_lane_bar(layer, box, ahead, lane, 0.45f + 0.25f * share, 0.07f + 0.03f * share,
        distant(colour, ahead));
    }
  }
  if (!jump->gap) return;
  const float near_edge = jump->ahead + jump->flight * RACER_GAP_FROM;
  const float far_edge = jump->ahead + jump->flight * RACER_GAP_TO;
  for (int chip = 0; chip < 2 * RACER_GAP_EDGE_CHIPS; chip++) {
    const float x = -1.0f + 2.0f * ((float)(chip % RACER_GAP_EDGE_CHIPS) + 0.5f) /
      RACER_GAP_EDGE_CHIPS;
    const float edge = chip < RACER_GAP_EDGE_CHIPS ? near_edge : far_edge;
    struct racer_spot spot;
    if (edge < 0 || !racer_project_at(shown, edge, x, &spot)) continue;
    const float size = mock_px(RACER_CHIP_SIZE) * 0.45f * spot.scale;
    const float body[4] = {field_px(spot.x) - size / 2, field_px(spot.bottom) - size / 2, size,
      size / 2};
    fill(layer, box, body, COLOUR_BRAND_ORANGE, (int)lroundf(size * 0.2f), LV_OPA_COVER);
  }
}

static void draw_patch(lv_layer_t *layer, const lv_area_t *box, const struct racer_hazard *hazard) {
  const uint32_t base = hazard->kind == RACER_SAND ? RACER_SAND_PATCH : RACER_ICE_PATCH;
  for (int part = RACER_PATCH_PARTS - 1; part >= 0; part--) {
    const float near = hazard->ahead + hazard->length * (float)part / RACER_PATCH_PARTS;
    const float far = hazard->ahead + hazard->length * (float)(part + 1) / RACER_PATCH_PARTS;
    struct racer_spot near_spot;
    struct racer_spot far_spot;
    const float x = racer_lane_x(hazard->lane);
    if (!racer_project_at(shown, fmaxf(near, 0.0f), x, &near_spot)) continue;
    if (!racer_project_at(shown, far, x, &far_spot)) far_spot = near_spot;
    const float width = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH) * 0.85f * near_spot.scale;
    const float top = field_px(far_spot.bottom);
    const float spot[4] = {field_px(near_spot.x) - width / 2, top, width,
      field_px(near_spot.bottom) - top};
    fill(layer, box, spot, distant(base, near), (int)lroundf(width * 0.08f), LV_OPA_COVER);
  }
}

static void draw_lane_bar(lv_layer_t *layer, const lv_area_t *box, float ahead, int lane,
  float width_share, float height, uint32_t colour) {
  struct racer_spot spot;
  if (ahead < 0 || !racer_project_at(shown, ahead, racer_lane_x(lane), &spot)) return;
  const float width = field_px(RACER_ROAD_HALF * RACER_LANE_WIDTH) * width_share * spot.scale;
  const float tall = field_px(RACER_CAR_SIZE) * height * spot.scale;
  const float bar[4] = {field_px(spot.x) - width / 2, field_px(spot.bottom) - tall, width, tall};
  fill(layer, box, bar, colour, (int)lroundf(tall * 0.4f), LV_OPA_COVER);
}

static void draw_shapes(lv_layer_t *layer, const lv_area_t *box, const struct shape_list *list) {
  for (int i = 0; i < list->count; i++) draw_shape(layer, box, &list->spots[i]);
}

static void draw_shadows(lv_layer_t *layer, const lv_area_t *box, const struct shape_list *list) {
  draw_prop_shadows(layer, box);
  draw_gap_shadows(layer, box);
  for (int i = 0; i < list->count; i++) draw_shape_shadow(layer, box, &list->spots[i]);
  draw_player_shadow(layer, box);
  draw_shard_shadows(layer, box);
}

static void draw_prop_shadows(lv_layer_t *layer, const lv_area_t *box) {
  for (int side = -1; side <= 1; side += 2) {
    const float offset = side < 0 ? 0.0f : RACER_PROP_METRES / 2;
    const int first = (int)ceilf((shown->travelled - offset) / RACER_PROP_METRES);
    for (int k = first; k < first + RACER_PROPS_A_SIDE; k++) {
      const float ahead = (float)k * RACER_PROP_METRES + offset - shown->travelled;
      const struct racer_shadow_spot spot = {ahead, (float)side * RACER_PROP_X,
        field_px(RACER_CAR_SIZE) * racer_plain_prop_width(shown->land), 0};
      if (ahead >= 0) draw_shadow(layer, box, &spot);
    }
  }
}

static void draw_gap_shadows(lv_layer_t *layer, const lv_area_t *box) {
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &shown->jumps[i];
    for (int chip = 0; jump->ramps && jump->gap && chip < 2 * RACER_GAP_EDGE_CHIPS; chip++) {
      const float x = -1.0f + 2.0f * ((float)(chip % RACER_GAP_EDGE_CHIPS) + 0.5f) /
        RACER_GAP_EDGE_CHIPS;
      const float edge = jump->ahead + jump->flight * (chip < RACER_GAP_EDGE_CHIPS
        ? RACER_GAP_FROM : RACER_GAP_TO);
      const float beside = chip < RACER_GAP_EDGE_CHIPS ? edge - 0.1f : edge + 0.1f;
      if (beside < 0) continue;
      draw_shadow(layer, box, &(struct racer_shadow_spot){beside, x,
        mock_px(RACER_CHIP_SIZE) * 0.45f, 0});
    }
  }
}

static void draw_shape_shadow(lv_layer_t *layer, const lv_area_t *box,
  const struct shape_spot *spot) {
  const float car = field_px(RACER_CAR_SIZE);
  const float x = racer_lane_x(spot->lane);
  if (spot->shape == SHAPE_CAR) {
    const struct racer_item *item = &shown->items[spot->index];
    if (scene.night && item->ahead > RACER_NIGHT_SIGHT) return;
    draw_shadow(layer, box, &(struct racer_shadow_spot){item->ahead, item->x, car, 0});
    return;
  }
  if (spot->shape == SHAPE_CHIP || spot->shape == SHAPE_AIR_CHIP) {
    const int air = spot->shape == SHAPE_AIR_CHIP;
    const int prize = air ? racer_air_prize_at(&shown->jumps[spot->index], spot->part)
      : racer_prize_at(&shown->items[spot->index], spot->part);
    const float rise = air ? sinf(3.14159265f * (float)(spot->part + 1) / (RACER_AIR_CHIPS + 1))
      : 0.0f;
    draw_shadow(layer, box, &(struct racer_shadow_spot){spot->ahead, x,
      mock_px(RACER_CHIP_SIZE) * (prize ? RACER_PRIZE_SCALE : 1.0f), rise});
    return;
  }
  if (spot->ahead < -2) return;
  const float share = spot->shape == SHAPE_LOG ? 1.0f : spot->shape == SHAPE_CONE ? 0.24f : 0.4f;
  draw_shadow(layer, box, &(struct racer_shadow_spot){fmaxf(spot->ahead, 0.0f), x, car * share, 0});
}

static void draw_player_shadow(lv_layer_t *layer, const lv_area_t *box) {
  const int crashed = shown->crash_ms > 0 || shown->over;
  const int hidden = shown->blink_ms > 0 && shown->blink_ms / RACER_BLINK_STEP_MS % 2;
  if (hidden || in_gap(0)) return;
  const float side = shown->crash_side < 0 ? -1.0f : 1.0f;
  const float lean = crashed ? RACER_CRASH_LEAN * side : RACER_LEAN_PER_TILT * shown->tilt;
  draw_bar_shadow(layer, box, board_width() / 2 + mock_px(lean),
    field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT), field_px(RACER_CAR_SIZE),
    racer_lift(shown));
}

static void draw_shadow(lv_layer_t *layer, const lv_area_t *box,
  const struct racer_shadow_spot *spot) {
  struct racer_spot place;
  if (in_gap(spot->ahead) || !racer_project_at(shown, spot->ahead, spot->x, &place)) return;
  draw_bar_shadow(layer, box, field_px(place.x), field_px(place.bottom), spot->width * place.scale,
    spot->lift);
}

static void draw_shard_shadows(lv_layer_t *layer, const lv_area_t *box) {
  struct racer_spot spot;
  if (shown->burst.kind &&
    racer_project_at(shown, fmaxf(shown->burst.ahead, 0.0f), shown->burst.x, &spot)) {
    draw_ring_shadow(layer, box, field_px(spot.x), field_px(spot.bottom), mock_px(60) * spot.scale,
      ease_out(1.0f - (float)shown->burst.ms / RACER_BURST_MS), spot.scale);
  }
  if ((!shown->crash_ms && !shown->over) || in_gap(0)) return;
  const float side = shown->crash_side < 0 ? -1.0f : 1.0f;
  draw_ring_shadow(layer, box, board_width() / 2 + side * mock_px(RACER_SHARD_REACH),
    field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT), mock_px(90 - RACER_PLAYER_LIFT),
    shown->over ? 1.0f : ease_out(racer_crash_share(shown)), 1.0f);
}

static void draw_ring_shadow(lv_layer_t *layer, const lv_area_t *box, float x, float ground,
  float raised, float spread, float scale) {
  for (int i = 0; i < RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i];
    const float size = mock_px(shard->size) * scale;
    const float foot = ground - raised + mock_px(shard->y) * spread * scale + size / 2;
    draw_bar_shadow(layer, box, x + mock_px(shard->x) * spread * scale, fmaxf(ground, foot), size,
      racer_shard_lift((ground - foot) / mock_px(scale)));
  }
}

static void draw_bar_shadow(lv_layer_t *layer, const lv_area_t *box, float x, float ground,
  float width, float lift) {
  const struct racer_plain_shadow bar = racer_plain_shadow_at(width, lift, shadow_drift());
  const float area[4] = {x + bar.left, ground + bar.top, bar.width, bar.height};
  fill(layer, box, area, RACER_SHADOW_COLOUR, (int)lroundf(bar.height / 2),
    scene.night ? RACER_PLAIN_MOON_SHADOW_OPA : RACER_PLAIN_SHADOW_OPA);
}

static float shadow_drift(void) {
  return racer_shadow_drift(-shown->heading * RACER_SKY_SHIFT, RACER_MOCK_WIDTH + RACER_SKY_WRAP);
}

static void gather_shapes(struct shape_list *list) {
  struct shape_spot *spots = list->spots;
  list->count = fill_shapes(spots);
  for (int i = 1; i < list->count; i++) {
    const struct shape_spot moving = spots[i];
    int at = i;
    while (at > 0 && spots[at - 1].ahead < moving.ahead) {
      spots[at] = spots[at - 1];
      at--;
    }
    spots[at] = moving;
  }
}

static int fill_shapes(struct shape_spot *list) {
  int count = 0;
  const float sight = RACER_SPAWN_AHEAD + RACER_DEPTH_METRES;
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &shown->items[i];
    if (racer_is_car(item)) {
      list[count++] = (struct shape_spot){item->ahead, SHAPE_CAR, item->lane, (uint8_t)i, 0};
      continue;
    }
    if (item->kind != RACER_CHIP) continue;
    for (int chip = 0; chip < item->count && count < RACER_MOST_SHAPES; chip++) {
      const float ahead = racer_chip_ahead(item, chip);
      if (item->taken & 1u << chip || ahead > sight) continue;
      list[count++] = (struct shape_spot){ahead, SHAPE_CHIP,
        (uint8_t)racer_chip_lane(item, chip), (uint8_t)i, (uint8_t)chip};
    }
  }
  for (int i = 0; i < RACER_JUMPS; i++) {
    const struct racer_jump *jump = &shown->jumps[i];
    for (int lane = 0; lane < RACER_LANES && jump->ramps && jump->ahead < sight; lane++) {
      if (!(jump->ramps & 1u << lane)) continue;
      for (int chip = 0; chip < RACER_AIR_CHIPS; chip++) {
        if (jump->taken & 1u << chip && shown->air == i + 1) continue;
        list[count++] = (struct shape_spot){racer_air_chip_ahead(jump, chip), SHAPE_AIR_CHIP,
          (uint8_t)lane, (uint8_t)i, (uint8_t)chip};
      }
    }
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    const struct racer_hazard *hazard = &shown->hazards[i];
    if (hazard->kind == RACER_LOG) {
      list[count++] = (struct shape_spot){hazard->ahead, SHAPE_LOG, hazard->lane, (uint8_t)i, 0};
    }
    if (hazard->kind != RACER_ROAD_WORKS) continue;
    const float arrow = hazard->ahead - RACER_ARROW_SECONDS * hazard->length / 1.5f;
    list[count++] = (struct shape_spot){arrow, SHAPE_ARROW, hazard->lane, (uint8_t)i, 0};
    for (float along = 0; along <= hazard->length && count < RACER_MOST_SHAPES;
      along += RACER_CONE_METRES) {
      if (hazard->ahead + along > sight) break;
      list[count++] = (struct shape_spot){hazard->ahead + along, SHAPE_CONE, hazard->lane,
        (uint8_t)i, 0};
    }
  }
  return count;
}

static void draw_shape(lv_layer_t *layer, const lv_area_t *box, const struct shape_spot *spot) {
  if (spot->shape == SHAPE_CAR) {
    draw_traffic(layer, box, &shown->items[spot->index]);
    return;
  }
  const float x = racer_lane_x(spot->lane);
  if (spot->shape == SHAPE_CHIP) {
    const int prize = racer_prize_at(&shown->items[spot->index], spot->part);
    if (prize) draw_prize(layer, box, spot->ahead, x, 0, prize);
    else draw_chip(layer, box, spot->ahead, x, 0);
    return;
  }
  if (spot->shape == SHAPE_AIR_CHIP) {
    const float rise = sinf(3.14159265f * (float)(spot->part + 1) / (RACER_AIR_CHIPS + 1));
    const int prize = racer_air_prize_at(&shown->jumps[spot->index], spot->part);
    if (prize) draw_prize(layer, box, spot->ahead, x, rise, prize);
    else draw_chip(layer, box, spot->ahead, x, rise);
    return;
  }
  struct racer_spot place;
  if (spot->ahead < -2 || !racer_project_at(shown, fmaxf(spot->ahead, 0.0f), x, &place)) return;
  const float size = field_px(RACER_CAR_SIZE) * place.scale;
  const float centre = field_px(place.x);
  const float bottom = field_px(place.bottom);
  if (spot->shape == SHAPE_LOG) {
    const float bar[4] = {centre - size * 0.5f, bottom - size * 0.16f, size, size * 0.16f};
    fill(layer, box, bar, distant(RACER_LOG_COLOUR, spot->ahead), (int)lroundf(size * 0.08f),
      LV_OPA_COVER);
    return;
  }
  if (spot->shape == SHAPE_CONE) {
    const float cone[4] = {centre - size * 0.12f, bottom - size * 0.3f, size * 0.24f, size * 0.3f};
    fill(layer, box, cone, distant(COLOUR_BRAND_ORANGE, spot->ahead), (int)lroundf(size * 0.06f),
      LV_OPA_COVER);
    return;
  }
  const float sign[4] = {centre - size * 0.2f, bottom - size * 0.55f, size * 0.4f, size * 0.4f};
  const float bar[4] = {centre - size * 0.12f, bottom - size * 0.39f, size * 0.24f, size * 0.08f};
  fill(layer, box, sign, distant(COLOUR_BRAND_ORANGE, spot->ahead), (int)lroundf(size * 0.08f),
    LV_OPA_COVER);
  fill(layer, box, bar, distant(COLOUR_TEXT_1, spot->ahead), (int)lroundf(size * 0.03f),
    LV_OPA_COVER);
}

static void draw_chip(lv_layer_t *layer, const lv_area_t *box, float ahead, float x, float rise) {
  struct racer_spot spot;
  if (!racer_project_at(shown, ahead, x, &spot)) return;
  const float size = mock_px(RACER_CHIP_SIZE) * spot.scale;
  const float centre = field_px(spot.x);
  const float bottom = field_px(spot.bottom) - mock_px(RACER_JUMP_LIFT) * rise * spot.scale * 1.6f;
  const uint32_t colour = distant(COLOUR_BRAND_YELLOW, ahead);
  const float body[4] = {centre - size / 2, bottom - size, size, size};
  const float shine[4] = {centre - size * 0.28f, bottom - size * 0.78f, size * 0.22f,
    size * 0.22f};
  fill(layer, box, body, colour, (int)lroundf(size * 0.2f), LV_OPA_COVER);
  fill(layer, box, shine, mix_colour(colour, WHITE, 153), (int)lroundf(size * 0.06f),
    LV_OPA_COVER);
}

static void draw_prize(lv_layer_t *layer, const lv_area_t *box, float ahead, float x, float rise,
  int prize) {
  struct racer_spot spot;
  if (!racer_project_at(shown, ahead, x, &spot)) return;
  const float size = mock_px(RACER_CHIP_SIZE) * RACER_PRIZE_SCALE * spot.scale;
  const float centre = field_px(spot.x);
  const float bottom = field_px(spot.bottom) - mock_px(RACER_JUMP_LIFT) * rise * spot.scale * 1.6f;
  const float body[4] = {centre - size / 2, bottom - size, size, size};
  if (prize == RACER_SHIELD_PRIZE) {
    fill(layer, box, body, distant(RACER_PRIZE_NAVY, ahead), (int)lroundf(size * 0.2f),
      LV_OPA_COVER);
    const float dome[4] = {centre - size * 0.32f, bottom - size * 0.68f, size * 0.64f,
      size * 0.36f};
    fill(layer, box, dome, distant(RACER_SHIELD_COLOUR, ahead), (int)lroundf(size * 0.18f),
      LV_OPA_COVER);
    return;
  }
  outline(layer, box, body, distant(COLOUR_BRAND_YELLOW, ahead), (int)lroundf(size / 2),
    (int)fmaxf(1.0f, size * 0.1f));
  const float car[4] = {centre - size * 0.26f, bottom - size * 0.62f, size * 0.52f, size * 0.3f};
  fill(layer, box, car, distant(COLOUR_PRIMARY, ahead), (int)lroundf(size * 0.08f), LV_OPA_COVER);
}

static void draw_traffic(lv_layer_t *layer, const lv_area_t *box, const struct racer_item *item) {
  struct racer_spot spot;
  if (!racer_project(shown, item, &spot)) return;
  const float centre = field_px(spot.x);
  const float bottom = field_px(spot.bottom);
  const float width = field_px(RACER_CAR_SIZE) * spot.scale;
  const int blinking = item->signal_ms > 0 && item->signal_ms / RACER_BLINK_STEP_MS % 2 == 0;
  const int signal = !blinking ? 0 : item->to_lane > item->lane ? 1 : -1;
  if (scene.night && item->ahead > RACER_NIGHT_SIGHT) {
    for (int side = -1; side <= 1; side += 2) {
      const uint32_t colour = signal == side ? COLOUR_BRAND_YELLOW : COLOUR_RECORD;
      const float light[4] = {centre + (float)side * width * 0.35f - width * 0.08f,
        bottom - width * 0.32f, width * 0.16f, width * 0.08f};
      fill(layer, box, light, colour, (int)lroundf(width * 0.03f), LV_OPA_COVER);
    }
    return;
  }
  const uint32_t body = item->kind == RACER_BLUE_CAR ? COLOUR_BRAND_BLUE : COLOUR_BRAND_ORANGE;
  const struct car_look car = {centre, bottom, width,
    scene.night ? mix_colour(body, BLACK, RACER_NIGHT_BODY_SHARE) : body, 0, 0, 0, signal,
    LV_OPA_COVER, COLOUR_RECORD};
  draw_car(layer, box, &car);
}

static void draw_player(lv_layer_t *layer, const lv_area_t *box) {
  const int crashed = shown->crash_ms > 0 || shown->over;
  const float side = shown->crash_side < 0 ? -1.0f : 1.0f;
  const float tilt = crashed ? RACER_CRASH_TILT * side : shown->tilt;
  const int dim = shown->blink_ms > 0 && shown->blink_ms / RACER_BLINK_STEP_MS % 2;
  const float lift = racer_lift(shown);
  const float road_bottom = field_px(RACER_HEIGHT) - mock_px(RACER_PLAYER_LIFT);
  const float width = field_px(RACER_CAR_SIZE);
  if (dim) return;
  const float landing = (float)shown->landing_ms / RACER_LANDING_MS * RACER_LANDING_SQUASH;
  const struct car_look car = {board_width() / 2, road_bottom - mock_px(RACER_JUMP_LIFT) * lift,
    width, shown->shields > 0 && !crashed ? RACER_SHIELD_BODY : COLOUR_PRIMARY,
    mock_px(crashed ? RACER_CRASH_LEAN * side : RACER_LEAN_PER_TILT * tilt),
    tilt, crashed ? RACER_CRASH_SQUASH : landing, 0, LV_OPA_COVER,
    scene.night ? COLOUR_BRAND_YELLOW : COLOUR_RECORD};
  if (!crashed && racer_tyres_smoking(shown)) draw_smoke(layer, box, &car);
  if (!crashed) draw_flames(layer, box, &car);
  draw_car(layer, box, &car);
  if (!crashed && racer_braking(shown)) draw_brake_glow(layer, box, &car);
  if (!crashed && shown->shields > 0) draw_shield(layer, box, &car);
}

static void draw_shield(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car) {
  struct racer_shield_line lines[RACER_SHIELD_LINES];
  struct racer_shield_spark sparks[RACER_SHIELD_SPARKS];
  racer_shield_lines(clock_ms, lines);
  racer_shield_sparks(clock_ms, sparks);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.width = (int32_t)fmaxf(2.0f, car->width * RACER_SHIELD_LINE_SHARE);
  for (int i = 0; i < RACER_SHIELD_LINES; i++) {
    line.color = lv_color_hex(lines[i].arc ? WHITE : RACER_SHIELD_COLOUR);
    line.p1 = shield_place(box, car, lines[i].from);
    line.p2 = shield_place(box, car, lines[i].to);
    lv_draw_line(layer, &line);
  }
  for (int i = 0; i < RACER_SHIELD_SPARKS; i++) {
    const lv_point_precise_t at = shield_place(box, car, sparks[i].place);
    const float size = fmaxf(2.0f, sparks[i].size * car->width);
    const float spot[4] = {(float)(at.x - box->x1) - size / 2, (float)(at.y - box->y1) - size / 2,
      size, size};
    fill(layer, box, spot, i % 2 ? WHITE : RACER_SHIELD_COLOUR, 0, LV_OPA_COVER);
  }
}

static lv_point_precise_t shield_place(const lv_area_t *box, const struct car_look *car,
  struct racer_shield_point point) {
  const float across = point.across * car->width;
  const float drop = across * tanf(car->tilt * 3.14159265f / 180.0f);
  return (lv_point_precise_t){(lv_value_precise_t)((float)box->x1 + car->centre + car->lean + across),
    (lv_value_precise_t)((float)box->y1 + car->bottom - point.up * car->width + drop)};
}

static void draw_flames(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car) {
  const float width = car->width * (1 + car->squash * 0.25f);
  const float height = car->width * 0.55f * (1 - car->squash);
  const float left = car->centre - width / 2 + car->lean;
  const float top = car->bottom - height * 0.3f;
  const float pipes[2] = {left + width * 0.36f, left + width * 0.64f};
  const struct { float width; float length; uint32_t colour; lv_opa_t opacity; } layers[] = {
    {RACER_FLAME_GLOW, 1.2f, COLOUR_BRAND_ORANGE, RACER_FLAME_GLOW_OPA},
    {1.0f, 1.0f, COLOUR_BRAND_ORANGE, 0},
    {RACER_FLAME_CORE, 0.7f, COLOUR_BRAND_YELLOW, 0}, {RACER_FLAME_TIP, 0.35f, WHITE, 0},
  };
  for (int i = 0; i < 2; i++) {
    const struct racer_flame_shape *shape = racer_flame_shape(racer_flame_frame(shown, i));
    if (!shape) return;
    const float length = height * (0.3f + RACER_FLAME_LENGTH) * shape->length;
    for (size_t j = 0; j < sizeof layers / sizeof layers[0]; j++) {
      const float flame_width = width * RACER_FLAME_WIDTH * layers[j].width * shape->width;
      const float spot[4] = {pipes[i] - flame_width / 2, top, flame_width,
        length * layers[j].length};
      const lv_opa_t opacity = layers[j].opacity ? layers[j].opacity : car->opacity;
      fill(layer, box, spot, layers[j].colour, (int)lroundf(flame_width / 2), opacity);
    }
  }
}

static void draw_smoke(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car) {
  for (int i = 0; i < 2 * RACER_SMOKE_PUFFS; i++) {
    const float side = i % 2 ? 1.0f : -1.0f;
    const int offset = i / 2 * RACER_SMOKE_MS / RACER_SMOKE_PUFFS;
    const float age = (float)((clock_ms + offset) % RACER_SMOKE_MS) / RACER_SMOKE_MS;
    const float size = car->width * (0.1f + 0.16f * age);
    const float x = car->centre + side * car->width * (0.4f + 0.25f * age);
    const float puff[4] = {x - size / 2, car->bottom - size * 0.8f, size, size};
    fill(layer, box, puff, RACER_SMOKE_COLOUR, (int)lroundf(size / 2), RACER_SMOKE_OPA);
  }
}

static void draw_brake_glow(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car) {
  const float width = car->width * (1 + car->squash * 0.25f);
  const float height = car->width * 0.55f * (1 - car->squash);
  const float left = car->centre - width / 2 + car->lean;
  const float top = car->bottom - height;
  const float lights[2] = {left + width * 0.15f, left + width * 0.85f};
  for (int i = 0; i < 2; i++) {
    const float glow[4] = {lights[i] - width * 0.13f, top + height * 0.36f, width * 0.26f,
      height * 0.25f};
    fill(layer, box, glow, car->lights, (int)lroundf(height * 0.1f), RACER_BRAKE_GLOW_OPA);
  }
}

static void draw_burst(lv_layer_t *layer, const lv_area_t *box) {
  if (shown->shield_break_ms > 0) {
    const float spread = ease_out(1.0f - (float)shown->shield_break_ms / RACER_SHIELD_BREAK_MS);
    draw_shard_ring(layer, box, board_width() / 2, field_px(RACER_HEIGHT) - mock_px(90), spread,
      1.0f, RACER_SHIELD_COLOUR);
  }
  if (!shown->burst.kind) return;
  struct racer_spot spot;
  if (!racer_project_at(shown, fmaxf(shown->burst.ahead, 0.0f), shown->burst.x, &spot)) return;
  const float spread = ease_out(1.0f - (float)shown->burst.ms / RACER_BURST_MS);
  const uint32_t colour = shown->burst.kind == RACER_LOG_BURST ? RACER_LOG_COLOUR
    : shown->burst.kind == RACER_WORKS_BURST ? COLOUR_BRAND_ORANGE
    : shown->burst.car_kind == RACER_BLUE_CAR ? COLOUR_BRAND_BLUE : COLOUR_BRAND_ORANGE;
  draw_shard_ring(layer, box, field_px(spot.x), field_px(spot.bottom) - mock_px(60) * spot.scale,
    spread, spot.scale, colour);
}

static void draw_shard_ring(lv_layer_t *layer, const lv_area_t *box, float x, float y,
  float spread, float scale, uint32_t colour) {
  for (int i = 0; i < RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i];
    const float size = mock_px(shard->size) * scale;
    const float spot[4] = {x + mock_px(shard->x) * spread * scale - size / 2,
      y + mock_px(shard->y) * spread * scale - size / 2, size, size};
    fill(layer, box, spot, colour, (int)lroundf(size * 0.25f), LV_OPA_COVER);
  }
}

static void draw_shards(lv_layer_t *layer, const lv_area_t *box) {
  draw_burst(layer, box);
  if (!shown->crash_ms && !shown->over) return;
  const float spread = shown->over ? 1.0f
    : ease_out(racer_crash_share(shown));
  const float side = shown->crash_side < 0 ? -1.0f : 1.0f;
  const float from_x = board_width() / 2 + side * mock_px(RACER_SHARD_REACH);
  const float from_y = field_px(RACER_HEIGHT) - mock_px(90);
  for (int i = 0; i < RACER_SHARD_COUNT; i++) {
    const struct racer_shard *shard = &racer_shards[i];
    const float size = mock_px(shard->size);
    const float spot[4] = {from_x + mock_px(shard->x) * spread - size / 2,
      from_y + mock_px(shard->y) * spread - size / 2, size, size};
    fill(layer, box, spot, shard->colour, (int)lroundf(size * 0.25f), LV_OPA_COVER);
  }
}

static void draw_car(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car) {
  const float width = car->width * (1 + car->squash * 0.25f);
  const float height = car->width * 0.55f * (1 - car->squash);
  const float left = car->centre - width / 2 + car->lean;
  const float top = car->bottom - height;
  const float wheel_width = width * 0.2f;
  const float wheel_height = height * 0.34f;
  const float wheel_top = top + height - wheel_height * 0.9f;
  const float wheels[2][4] = {{left + width * 0.03f, wheel_top, wheel_width, wheel_height},
    {left + width * 0.77f, wheel_top, wheel_width, wheel_height}};
  const float cabin[4] = {left + width * 0.2f + car->lean * 0.15f, top, width * 0.6f,
    height * 0.42f};
  const float body[4] = {left, top + height * 0.3f, width, height * 0.56f};
  const float lights[2][4] = {{left + width * 0.07f, top + height * 0.42f, width * 0.16f,
    height * 0.13f}, {left + width * 0.77f, top + height * 0.42f, width * 0.16f, height * 0.13f}};
  draw_part(layer, box, car, wheels[0], RACER_WHEEL_COLOUR, height * 0.08f);
  draw_part(layer, box, car, wheels[1], RACER_WHEEL_COLOUR, height * 0.08f);
  draw_part(layer, box, car, cabin, mix_colour(car->colour, WHITE, RACER_CABIN_TINT),
    height * 0.1f);
  draw_part(layer, box, car, body, car->colour, height * 0.12f);
  draw_part(layer, box, car, lights[0], car->signal < 0 ? COLOUR_BRAND_YELLOW : car->lights,
    height * 0.05f);
  draw_part(layer, box, car, lights[1], car->signal > 0 ? COLOUR_BRAND_YELLOW : car->lights,
    height * 0.05f);
}

static void draw_part(lv_layer_t *layer, const lv_area_t *box, const struct car_look *car,
  const float part[4], uint32_t colour, float rounding) {
  const float middle = part[0] + part[2] / 2 - car->centre;
  const float drop = middle * tanf(car->tilt * 3.14159265f / 180.0f);
  const float spot[4] = {part[0], part[1] + drop, part[2], part[3]};
  fill(layer, box, spot, colour, (int)lroundf(rounding), car->opacity);
}

static void fill(lv_layer_t *layer, const lv_area_t *box, const float spot[4], uint32_t colour,
  int radius, lv_opa_t opacity) {
  if (spot[2] < 0.5f || spot[3] < 0.5f) return;
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = lv_color_hex(colour);
  rect.bg_opa = opacity;
  rect.radius = radius;
  rect.base.obj = drawing;
  const int32_t x = box->x1 + (int32_t)lroundf(spot[0]);
  const int32_t y = box->y1 + (int32_t)lroundf(spot[1]);
  const lv_area_t area = {x, y, box->x1 + (int32_t)lroundf(spot[0] + spot[2]) - 1,
    box->y1 + (int32_t)lroundf(spot[1] + spot[3]) - 1};
  if (area.x2 < area.x1 || area.y2 < area.y1) return;
  lv_draw_rect(layer, &rect, &area);
}

static void outline(lv_layer_t *layer, const lv_area_t *box, const float spot[4], uint32_t colour,
  int radius, int width) {
  if (spot[2] < 0.5f || spot[3] < 0.5f) return;
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_opa = LV_OPA_TRANSP;
  rect.border_color = lv_color_hex(colour);
  rect.border_width = width;
  rect.border_opa = LV_OPA_COVER;
  rect.radius = radius;
  rect.base.obj = drawing;
  const int32_t x = box->x1 + (int32_t)lroundf(spot[0]);
  const int32_t y = box->y1 + (int32_t)lroundf(spot[1]);
  const lv_area_t area = {x, y, box->x1 + (int32_t)lroundf(spot[0] + spot[2]) - 1,
    box->y1 + (int32_t)lroundf(spot[1] + spot[3]) - 1};
  if (area.x2 < area.x1 || area.y2 < area.y1) return;
  lv_draw_rect(layer, &rect, &area);
}

static void build_scene(void) {
  int to_land = shown->land;
  const int land_mix = land_step(&to_land);
  const int light_mix = light_step();
  const struct racer_land_look *from = &racer_land_looks[shown->land];
  const struct racer_land_look *to = &racer_land_looks[to_land];
  const uint32_t *from_fields = &from->ground_dark;
  const uint32_t *to_fields = &to->ground_dark;
  uint32_t *fields = &scene.look.ground_dark;
  const size_t count = sizeof scene.look / sizeof scene.look.ground_dark;
  for (size_t i = 0; i < count; i++) {
    const uint32_t base = land_colour(&from_fields[i], &to_fields[i], land_mix);
    fields[i] = lit(base, shown->last_light, shown->light, light_mix);
  }
  scene.sky = mix_colour(racer_skies[shown->last_light], racer_skies[shown->light],
    (lv_opa_t)(255 * light_mix / RACER_COLOUR_STEPS));
  scene.light = light_mix * 2 >= RACER_COLOUR_STEPS ? shown->light : shown->last_light;
  scene.night = scene.light == RACER_NIGHT;
  scene.key = ((sky_offset() * 8 + shown->land) * 8 + to_land) * 16 + land_mix;
  scene.key = ((scene.key * 4 + shown->light) * 4 + shown->last_light) * 16 + light_mix;
}

static int land_step(int *to_land) {
  const float into = shown->travelled - (float)(shown->stage - 1) * RACER_STAGE_METRES;
  const float change_from = RACER_STAGE_METRES - RACER_QUIET_METRES;
  if (shown->stage % RACER_LAND_STAGES || into < change_from) return 0;
  const int next = racer_land_of(shown->stage + 1);
  if (next == shown->land) return 0;
  *to_land = next;
  const int step = (int)((into - change_from) / RACER_QUIET_METRES * RACER_COLOUR_STEPS);
  return step < RACER_COLOUR_STEPS ? step : RACER_COLOUR_STEPS;
}

static int light_step(void) {
  const float into = shown->travelled - (float)(shown->stage - 1) * RACER_STAGE_METRES;
  if (into >= RACER_QUIET_METRES) return RACER_COLOUR_STEPS;
  const int step = (int)(into / RACER_QUIET_METRES * RACER_COLOUR_STEPS);
  return step > 0 ? step : 0;
}

static uint32_t land_colour(const uint32_t *from, const uint32_t *to, int step) {
  return mix_colour(*from, *to, (lv_opa_t)(255 * step / RACER_COLOUR_STEPS));
}

static uint32_t lit(uint32_t colour, int from, int to, int step) {
  const lv_opa_t share = (lv_opa_t)(255 * step / RACER_COLOUR_STEPS);
  return mix_colour(tinted(colour, from), tinted(colour, to), share);
}

static uint32_t tinted(uint32_t colour, int light) {
  return mix_colour(colour, racer_tints[light], racer_tint_shares[light]);
}

static uint32_t distant(uint32_t colour, float ahead) {
  if (!scene.night || ahead <= RACER_NIGHT_SIGHT) return colour;
  return mix_colour(colour, BLACK, RACER_FAR_DIM_SHARE);
}

static void show_pill(void) {
  const int staged = shown->stage_shown_ms > 0;
  const int mode = shown->over ? 0 : staged ? shown->stage : racer_gap_due(shown) ? -1 : 0;
  if (!mode) {
    lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
    pill_mode = 0;
    return;
  }
  if (mode != pill_mode) {
    pill_mode = mode;
    if (mode < 0) {
      lv_label_set_text(pill_label, "Jump ahead");
      lv_obj_remove_flag(pill_chip, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_label_set_text_fmt(pill_label, "Stage %d · %s", mode, racer_land_names[shown->land]);
      lv_obj_add_flag(pill_chip, LV_OBJ_FLAG_HIDDEN);
    }
  }
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

static void show_toast(int elapsed_ms) {
  if (!toast_ms) return;
  toast_ms = toast_ms > elapsed_ms ? toast_ms - elapsed_ms : 0;
  if (!toast_ms) {
    lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const float age = 1.0f - (float)toast_ms / RACER_TOAST_MS;
  const float rise = mock_px(RACER_TOAST_RISE) * ease_out(age);
  lv_obj_set_pos(toast, (int)lroundf(mock_px(RACER_TOAST_X)),
    (int)lroundf(mock_px(RACER_TOAST_Y) - rise));
  lv_obj_set_style_text_opa(toast, (lv_opa_t)lroundf(LV_OPA_COVER * fminf(1.0f, 2 - 2 * age)),
    0);
}

static void show_strip(void) {
  const int current = shown->over || shown->crash_ms ? shown->gear : racer_shown_gear(shown);
  lv_obj_remove_flag(gate, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(gear_cap, LV_OBJ_FLAG_HIDDEN);
  if (current == shown_gear) return;
  shown_gear = current;
  const struct racer_gate_spot *spot = racer_gate_spot(current);
  const int knob_size = lv_obj_get_width(knob);
  lv_obj_set_pos(knob, (int)lroundf(spot->x * (float)lv_obj_get_width(gate)) - knob_size / 2,
    (int)lroundf(spot->y * (float)lv_obj_get_height(gate)) - knob_size / 2);
  lv_label_set_text_fmt(lv_obj_get_child(gear_cap, 0), "%d", current);
  lv_obj_center(lv_obj_get_child(gear_cap, 0));
}

static void show_speed(int elapsed_ms) {
  speed_ms += elapsed_ms;
  const int kmh = racer_kmh(shown);
  if (shown_kmh >= 0 && kmh != 0 && speed_ms < RACER_SPEED_EVERY_MS) return;
  speed_ms = 0;
  if (kmh != shown_kmh) lv_label_set_text_fmt(speed_digits, "%d", kmh);
  shown_kmh = kmh;
  lv_obj_remove_flag(speed_plate, LV_OBJ_FLAG_HIDDEN);
}

static void show_rate(void) {
  const char *text = shown->over ? NULL : racer_rate_text(racer_shown_gear(shown));
  if (!text || shift_hint_ms) {
    lv_obj_add_flag(rate_plate, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  if (strcmp(lv_label_get_text(rate_label), text)) lv_label_set_text(rate_label, text);
  lv_obj_remove_flag(rate_plate, LV_OBJ_FLAG_HIDDEN);
}

static void show_shift_hint(int elapsed_ms) {
  if (!shift_hint_ms) return;
  if (shown->shifted || shown->over) {
    shift_hint_ms = shift_hint_ms < RACER_SHIFT_HINT_FADE_MS ? shift_hint_ms
      : RACER_SHIFT_HINT_FADE_MS;
  }
  shift_hint_ms = shift_hint_ms > elapsed_ms ? shift_hint_ms - elapsed_ms : 0;
  if (!shift_hint_ms) {
    lv_obj_add_flag(shift_hint, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const float shown_share = fminf(1.0f, (float)shift_hint_ms / RACER_SHIFT_HINT_FADE_MS);
  lv_obj_set_style_opa(shift_hint, (lv_opa_t)lroundf(LV_OPA_COVER * shown_share), 0);
}

static int sky_offset(void) {
  return (int)lroundf(-shown->heading * mock_px(RACER_SKY_SHIFT));
}

static float wrap(float x) {
  const float period = board_width() + mock_px(RACER_SKY_WRAP);
  return fmodf(fmodf(x, period) + period, period) - mock_px(RACER_SKY_WRAP) / 2;
}

static float mock_px(float mock) {
  return mock * board_width() / RACER_MOCK_WIDTH;
}

static float field_px(float units) {
  return units * board_width() / RACER_WIDTH;
}

static float board_width(void) {
  return (float)board_px;
}

static float horizon(void) {
  return field_px(RACER_HORIZON);
}

static float road_half(void) {
  return field_px(RACER_ROAD_HALF);
}

static uint32_t mix_colour(uint32_t colour, uint32_t toward, lv_opa_t share) {
  return lv_color_to_u32(lv_color_mix(lv_color_hex(toward), lv_color_hex(colour), share)) &
    0xffffff;
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

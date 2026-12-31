#include "ui_internal.h"
#include "fonts.h"

#define INTRO_FONT_PX ui_px(120)
#define DESIGN_FONT_PX 84.0f
#define SEGMENT_COUNT BRAND_CHIP_COUNT
#define POP_KEYFRAME_COUNT 5
#define KEYFRAME_COUNT (POP_KEYFRAME_COUNT + 1)
#define CHIP_STAGGER_MS BRAND_CHIP_STAGGER_MS
#define CHIP_MS 620
#define RISE_START_MS 545
#define RISE_PEAK_MS 245
#define RISE_MS 395
#define BAR_OUT_START_MS 790
#define BAR_OUT_MS 150
#define WORD_DONE_MS ((SEGMENT_COUNT - 1) * CHIP_STAGGER_MS + BAR_OUT_START_MS + BAR_OUT_MS)
#define HOLD_MS 700
#define WORD_FADE_MS 200
#define WORD_FADE_START_MS (WORD_DONE_MS + HOLD_MS)
#define MENU_CUT_MS (WORD_FADE_START_MS + WORD_FADE_MS)
#define ANIMATION_MS MENU_CUT_MS
#define CAP_HEIGHT_EM 0.7f
#define LETTER_SPACING_EM -0.02f

struct easing {
  float x1;
  float y1;
  float x2;
  float y2;
};

struct pose {
  int at_ms;
  float tx;
  float ty;
  float scale_x;
  float scale_y;
};

struct segment {
  lv_obj_t *clip;
  lv_obj_t *letters;
  lv_obj_t *chip;
  float letters_height;
  float base_x;
  float base_y;
  struct pose poses[KEYFRAME_COUNT];
};

struct pop_pose {
  int at_ms;
  float lift_units;
  float scale_x;
  float scale_y;
};

static const char *const segment_texts[SEGMENT_COUNT] = {UI_WORDMARK_PARTS};
const uint32_t ui_brand_chip_colours[BRAND_CHIP_COUNT] = {COLOUR_BRAND_BLUE, COLOUR_BRAND_ORANGE,
  COLOUR_BRAND_YELLOW};
static const struct pop_pose pop_poses[POP_KEYFRAME_COUNT] = {
  {0, 0, 0, 0},
  {BRAND_CHIP_GROW_MS, 0, 1, 1},
  {273, 14, 0.92f, 1.1f},
  {348, 0, 1.14f, 0.86f},
  {BRAND_CHIP_POP_MS, 0, 1, 1},
};
static const struct easing chip_easings[KEYFRAME_COUNT - 1] = {
  {0.34f, 1.7f, 0.64f, 1.0f},
  {0.3f, 0.0f, 0.4f, 1.0f},
  {0.6f, 0.0f, 0.9f, 0.5f},
  {0.2f, 0.8f, 0.4f, 1.0f},
  {0.2f, 0.0f, 0.0f, 1.0f},
};
static const struct easing rise_first = {0.2f, 0.0f, 0.0f, 1.0f};
static const struct easing rise_second = {0.4f, 0.0f, 0.6f, 1.0f};
static const struct easing fade_in = {0.4f, 0.0f, 1.0f, 1.0f};

static lv_obj_t *overlay;
static lv_obj_t *word;
static lv_obj_t *menu_word;
static lv_font_t *intro_font;
static struct segment segments[SEGMENT_COUNT];
static float unit;
static float chip_width;
static float chip_height;
static int playing;
static int hold_ms;
static uint32_t started;

static void build_word(void);
static void plan_chips(float word_width, const float *lefts, const float *widths, float baseline);
static void step(void *variable, int32_t elapsed_ms);
static void set_opa_when_changed(lv_obj_t *object, lv_opa_t opa);
static void set_bg_opa_when_changed(lv_obj_t *object, lv_opa_t opa);
static int timeline_ms(int elapsed_ms);
static void finish(lv_anim_t *animation);
static void place_chip(struct segment *segment, int local_ms);
static void place_letters(struct segment *segment, int local_ms);
static float ease(const struct easing *curve, float progress);
static float mix(float from, float to, float amount);
static float clamp01(float value);

void ui_intro_play(lv_obj_t *header_word, int resync_hold_ms) {
  menu_word = header_word;
  hold_ms = resync_hold_ms > 0 ? resync_hold_ms : 0;
  lv_obj_set_style_opa(menu_word, LV_OPA_TRANSP, 0);
  overlay = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(overlay);
  lv_obj_set_size(overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(overlay, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  build_word();
  playing = 1;
  started = lv_tick_get();
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, overlay);
  lv_anim_set_values(&animation, 0, ui_intro_duration_ms());
  lv_anim_set_duration(&animation, ui_intro_duration_ms());
  lv_anim_set_exec_cb(&animation, step);
  lv_anim_set_completed_cb(&animation, finish);
  lv_anim_start(&animation);
  step(overlay, 0);
}

int ui_intro_duration_ms(void) {
  return hold_ms + ANIMATION_MS;
}

struct ui_brand_chips ui_intro_chips(void) {
  const float chip_unit = INTRO_FONT_PX / DESIGN_FONT_PX;
  const struct ui_brand_chips chips = {48 * chip_unit, 36 * chip_unit, 16 * chip_unit,
    4 * chip_unit};
  return chips;
}

struct ui_chip_pop ui_intro_chip_pop(int local_ms) {
  const struct pop_pose *last = &pop_poses[POP_KEYFRAME_COUNT - 1];
  struct ui_chip_pop pop = {last->lift_units, last->scale_x, last->scale_y};
  if (local_ms <= 0) return (struct ui_chip_pop){0, 0, 0};
  for (int k = 0; k < POP_KEYFRAME_COUNT - 1; k++) {
    if (local_ms >= pop_poses[k + 1].at_ms) continue;
    const float span = (float)(pop_poses[k + 1].at_ms - pop_poses[k].at_ms);
    const float amount = ease(&chip_easings[k], (local_ms - pop_poses[k].at_ms) / span);
    pop.lift = mix(pop_poses[k].lift_units, pop_poses[k + 1].lift_units, amount);
    pop.scale_x = mix(pop_poses[k].scale_x, pop_poses[k + 1].scale_x, amount);
    pop.scale_y = mix(pop_poses[k].scale_y, pop_poses[k + 1].scale_y, amount);
    break;
  }
  const float chip_unit = INTRO_FONT_PX / DESIGN_FONT_PX;
  pop.lift *= chip_unit;
  return pop;
}

int ui_intro_hold_left_ms(void) {
  if (!playing) return 0;
  const int left = hold_ms - (int)lv_tick_elaps(started);
  return left > 0 ? left : 0;
}

int ui_intro_playing(void) {
  return playing;
}

void ui_intro_skip(void) {
  if (!playing) return;
  lv_anim_delete(overlay, step);
  finish(NULL);
}

static void build_word(void) {
  intro_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, INTRO_FONT_PX);
  unit = INTRO_FONT_PX / DESIGN_FONT_PX;
  word = lv_obj_create(overlay);
  lv_obj_remove_style_all(word);
  lv_obj_add_flag(word, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_remove_flag(word, LV_OBJ_FLAG_SCROLLABLE);
  const int letter_space = (int)(LETTER_SPACING_EM * INTRO_FONT_PX);
  float lefts[SEGMENT_COUNT];
  float widths[SEGMENT_COUNT];
  float word_width = 0;
  for (int i = 0; i < SEGMENT_COUNT; i++) {
    struct segment *segment = &segments[i];
    segment->clip = lv_obj_create(word);
    lv_obj_remove_style_all(segment->clip);
    lv_obj_remove_flag(segment->clip, LV_OBJ_FLAG_SCROLLABLE);
    segment->letters = ui_text(segment->clip, intro_font, ui_brand_chip_colours[i], segment_texts[i]);
    lv_obj_set_style_text_letter_space(segment->letters, letter_space, 0);
    lv_obj_update_layout(segment->letters);
    widths[i] = (float)lv_obj_get_width(segment->letters);
    segment->letters_height = (float)lv_obj_get_height(segment->letters);
    lefts[i] = word_width;
    word_width += widths[i];
    segment->chip = lv_obj_create(word);
    lv_obj_remove_style_all(segment->chip);
    lv_obj_set_style_bg_color(segment->chip, lv_color_hex(ui_brand_chip_colours[i]), 0);
    lv_obj_set_style_bg_opa(segment->chip, LV_OPA_COVER, 0);
  }
  const float baseline = (float)(lv_font_get_line_height(intro_font) - intro_font->base_line);
  // Keep the descenders in MightyBox above the animated bars.
  const float clip_height = (float)lv_font_get_line_height(intro_font);
  for (int i = 0; i < SEGMENT_COUNT; i++) {
    lv_obj_set_pos(segments[i].clip, (int32_t)lefts[i], 0);
    lv_obj_set_size(segments[i].clip, (int32_t)widths[i] + 1, (int32_t)clip_height);
  }
  const float bar_height = 6 * unit;
  const float word_height = clip_height + 2 * unit + bar_height;
  lv_obj_set_size(word, (int32_t)word_width, (int32_t)word_height);
  lv_obj_align(word, LV_ALIGN_CENTER, 0, 0);
  plan_chips(word_width, lefts, widths, baseline);
}

static void plan_chips(float word_width, const float *lefts, const float *widths, float baseline) {
  const struct ui_brand_chips chips = ui_intro_chips();
  chip_width = chips.width;
  chip_height = chips.height;
  const float gap = chips.gap;
  const float clip_height = (float)lv_font_get_line_height(intro_font);
  const float bar_height = 6 * unit;
  const float bar_centre_y = clip_height + 2 * unit + bar_height / 2;
  const float mark_centre_y = baseline - CAP_HEIGHT_EM * INTRO_FONT_PX / 2;
  const float mark_left = word_width / 2 - (chip_width * 1.5f + gap);
  for (int i = 0; i < SEGMENT_COUNT; i++) {
    struct segment *segment = &segments[i];
    segment->base_x = lefts[i] + widths[i] / 2;
    segment->base_y = bar_centre_y;
    const float dx = mark_left + i * (chip_width + gap) + chip_width / 2 - segment->base_x;
    const float dy = mark_centre_y - bar_centre_y;
    const float bar_scale_x = (widths[i] - 4 * unit) / chip_width;
    const float bar_scale_y = bar_height / chip_height;
    for (int k = 0; k < POP_KEYFRAME_COUNT; k++) {
      const struct pop_pose *pop = &pop_poses[k];
      const struct pose pose = {pop->at_ms, dx, dy - pop->lift_units * unit, pop->scale_x,
        pop->scale_y};
      segment->poses[k] = pose;
    }
    const struct pose bar = {CHIP_MS, 0, 0, bar_scale_x, bar_scale_y};
    segment->poses[POP_KEYFRAME_COUNT] = bar;
  }
}

static void step(void *variable, int32_t elapsed_ms) {
  (void)variable;
  const int now_ms = timeline_ms(elapsed_ms);
  for (int i = 0; i < SEGMENT_COUNT; i++) {
    const int local_ms = now_ms - i * CHIP_STAGGER_MS;
    place_chip(&segments[i], local_ms);
    place_letters(&segments[i], local_ms);
  }
  const float word_fade = clamp01((float)(now_ms - WORD_FADE_START_MS) / WORD_FADE_MS);
  set_opa_when_changed(word, (lv_opa_t)(255 * (1 - ease(&fade_in, word_fade))));
  const int menu_shown = now_ms >= MENU_CUT_MS;
  set_bg_opa_when_changed(overlay, menu_shown ? LV_OPA_TRANSP : LV_OPA_COVER);
  set_opa_when_changed(menu_word, menu_shown ? LV_OPA_COVER : LV_OPA_TRANSP);
}

static void set_opa_when_changed(lv_obj_t *object, lv_opa_t opa) {
  if (lv_obj_get_style_opa(object, 0) != opa) lv_obj_set_style_opa(object, opa, 0);
}

static void set_bg_opa_when_changed(lv_obj_t *object, lv_opa_t opa) {
  if (lv_obj_get_style_bg_opa(object, 0) != opa) lv_obj_set_style_bg_opa(object, opa, 0);
}

static int timeline_ms(int elapsed_ms) {
  return elapsed_ms < hold_ms ? 0 : elapsed_ms - hold_ms;
}

static void finish(lv_anim_t *animation) {
  (void)animation;
  if (!playing) return;
  playing = 0;
  lv_obj_set_style_opa(menu_word, LV_OPA_COVER, 0);
  lv_obj_delete(overlay);
  overlay = NULL;
  lv_tiny_ttf_destroy(intro_font);
  intro_font = NULL;
}

static void place_chip(struct segment *segment, int local_ms) {
  const int bar_out_ms = local_ms - BAR_OUT_START_MS;
  if (local_ms <= 0 || bar_out_ms >= BAR_OUT_MS) {
    lv_obj_add_flag(segment->chip, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(segment->chip, LV_OBJ_FLAG_HIDDEN);
  const struct pose *poses = segment->poses;
  struct pose now = poses[KEYFRAME_COUNT - 1];
  for (int k = 0; k < KEYFRAME_COUNT - 1 && local_ms < CHIP_MS; k++) {
    if (local_ms >= poses[k + 1].at_ms) continue;
    const float span = (float)(poses[k + 1].at_ms - poses[k].at_ms);
    const float amount = ease(&chip_easings[k], (local_ms - poses[k].at_ms) / span);
    now.tx = mix(poses[k].tx, poses[k + 1].tx, amount);
    now.ty = mix(poses[k].ty, poses[k + 1].ty, amount);
    now.scale_x = mix(poses[k].scale_x, poses[k + 1].scale_x, amount);
    now.scale_y = mix(poses[k].scale_y, poses[k + 1].scale_y, amount);
    break;
  }
  float opacity = 1;
  if (bar_out_ms > 0) {
    const float out = ease(&fade_in, (float)bar_out_ms / BAR_OUT_MS);
    opacity = 1 - out;
    now.scale_x *= mix(1, 0.3f, out);
  }
  const float width = chip_width * now.scale_x;
  const float height = chip_height * now.scale_y;
  const float radius = 4 * unit * (now.scale_x < now.scale_y ? now.scale_x : now.scale_y);
  lv_obj_set_size(segment->chip, (int32_t)(width + 0.5f), (int32_t)(height + 0.5f));
  lv_obj_set_pos(segment->chip, (int32_t)(segment->base_x + now.tx - width / 2),
    (int32_t)(segment->base_y + now.ty - height / 2));
  lv_obj_set_style_radius(segment->chip, (int32_t)(radius + 0.5f), 0);
  lv_obj_set_style_bg_opa(segment->chip, (lv_opa_t)(255 * opacity), 0);
}

static void place_letters(struct segment *segment, int local_ms) {
  const int rise_ms = local_ms - RISE_START_MS;
  float offset = 1.1f;
  if (rise_ms >= RISE_MS) offset = 0;
  else if (rise_ms >= RISE_PEAK_MS) {
    offset = mix(-0.05f, 0, ease(&rise_second, (float)(rise_ms - RISE_PEAK_MS) / (RISE_MS - RISE_PEAK_MS)));
  } else if (rise_ms > 0) {
    offset = mix(1.1f, -0.05f, ease(&rise_first, (float)rise_ms / RISE_PEAK_MS));
  }
  lv_obj_set_y(segment->letters, (int32_t)(offset * segment->letters_height));
}

static float ease(const struct easing *curve, float progress) {
  const int32_t x = (int32_t)(clamp01(progress) * LV_BEZIER_VAL_MAX);
  const int32_t eased = lv_cubic_bezier(x, LV_BEZIER_VAL_FLOAT(curve->x1),
    LV_BEZIER_VAL_FLOAT(curve->y1), LV_BEZIER_VAL_FLOAT(curve->x2), LV_BEZIER_VAL_FLOAT(curve->y2));
  return (float)eased / LV_BEZIER_VAL_MAX;
}

static float mix(float from, float to, float amount) {
  return from + (to - from) * amount;
}

static float clamp01(float value) {
  return value < 0 ? 0 : value > 1 ? 1 : value;
}

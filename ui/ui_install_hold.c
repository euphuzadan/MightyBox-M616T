#include <math.h>
#include "ui_internal.h"
#include "fonts.h"

#define STEP_MS 20
#define CYCLE_MS 1600
#define CHIP_LAG 0.18f
#define REST_END 0.12f
#define LIFT_END 0.42f
#define SQUASH_END 0.56f
#define LIFT_PX 10.0f
#define LIFT_NARROW 0.08f
#define LIFT_STRETCH 0.1f
#define SQUASH 0.14f
#define CHIPS_BOTTOM_Y 338
#define WORD_TOP_Y 370
#define WORD_PX 41
#define NOTE_TOP_Y 440
#define NOTE_WIDTH ui_px(600)
#define PI_F 3.14159265f

struct bob {
  float lift;
  float scale_x;
  float scale_y;
};

static const char running_note[] = "This can take 15 minutes. Leave the remote alone.";
static const char stopped_note[] = "Check the recovery notes for this MightyBox build. "
  "To use the TV as it is, press any button on the remote.";

static lv_obj_t *cover;
static enum ui_install_cover shown;
static lv_obj_t *chips[BRAND_CHIP_COUNT];
static lv_font_t *word_font;
static lv_timer_t *step_timer;
static struct ui_brand_chips shape;
static uint32_t started_at;

static void build_cover(void);
static void step(lv_timer_t *timer);
static void draw_chips(int elapsed_ms);
static float chip_phase(int chip, int elapsed_ms);
static struct bob bob_at(float phase);
static void draw_chip(lv_obj_t *object, int chip, struct bob bob);
static void build_chips(lv_obj_t *parent, lv_obj_t **objects);
static void drop_cover(void);
static int on_top(void);
static float design_scale(void);
static struct ui_brand_chips splash_chips(void);

void ui_set_install_hold(enum ui_install_cover wanted) {
  if (wanted != shown) drop_cover();
  shown = wanted;
  if (wanted == UI_INSTALL_NONE) return;
  ui_game_interrupt();
  if (!cover) build_cover();
  else if (!on_top()) lv_obj_move_foreground(cover);
}

int ui_install_hold_showing(void) {
  return cover != NULL;
}

lv_obj_t *ui_splash_page(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(page, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  return page;
}

void ui_splash_chips(lv_obj_t *page) {
  lv_obj_t *objects[BRAND_CHIP_COUNT];
  build_chips(page, objects);
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) draw_chip(objects[i], i, bob_at(0));
}

void ui_splash_words(lv_obj_t *page, const lv_font_t *title_font, uint32_t title_colour,
  const char *title, const char *text) {
  lv_obj_t *word = ui_text(page, title_font, title_colour, title);
  lv_obj_align(word, LV_ALIGN_TOP_MID, 0, ui_px(WORD_TOP_Y));
  lv_obj_t *note = ui_text(page, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_set_width(note, NOTE_WIDTH);
  lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
  ui_set_wrapped_text(note, text);
  lv_obj_align(note, LV_ALIGN_TOP_MID, 0, ui_px(NOTE_TOP_Y));
}

lv_font_t *ui_splash_title_font(void) {
  return lv_tiny_ttf_create_data(figtree_semibold, figtree_semibold_size, ui_px(WORD_PX));
}

static void build_cover(void) {
  const int running = shown == UI_INSTALL_RUNNING;
  cover = ui_splash_page(lv_layer_top());
  build_chips(cover, chips);
  word_font = ui_splash_title_font();
  ui_splash_words(cover, word_font, running ? COLOUR_TEXT_2 : COLOUR_TEXT_1,
    running ? "Installing" : "The install stopped", running ? running_note : stopped_note);
  started_at = lv_tick_get();
  draw_chips(0);
  if (running) step_timer = lv_timer_create(step, STEP_MS, NULL);
}

static void build_chips(lv_obj_t *parent, lv_obj_t **objects) {
  shape = splash_chips();
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    objects[i] = lv_obj_create(parent);
    lv_obj_remove_style_all(objects[i]);
    lv_obj_set_style_bg_color(objects[i], lv_color_hex(ui_brand_chip_colours[i]), 0);
    lv_obj_set_style_bg_opa(objects[i], LV_OPA_COVER, 0);
  }
}

static void step(lv_timer_t *timer) {
  (void)timer;
  draw_chips((int)lv_tick_elaps(started_at));
}

static void draw_chips(int elapsed_ms) {
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    draw_chip(chips[i], i, bob_at(chip_phase(i, elapsed_ms)));
  }
}

static float chip_phase(int chip, int elapsed_ms) {
  const float cycles = (float)(elapsed_ms % CYCLE_MS) / CYCLE_MS - chip * CHIP_LAG;
  return cycles < 0 ? cycles + 1 : cycles;
}

static struct bob bob_at(float phase) {
  if (phase >= REST_END && phase < LIFT_END) {
    const float height = sinf((phase - REST_END) / (LIFT_END - REST_END) * PI_F);
    return (struct bob){LIFT_PX * height, 1 - LIFT_NARROW * height, 1 + LIFT_STRETCH * height};
  }
  if (phase >= LIFT_END && phase < SQUASH_END) {
    const float depth = sinf((phase - LIFT_END) / (SQUASH_END - LIFT_END) * PI_F);
    return (struct bob){0, 1 + SQUASH * depth, 1 - SQUASH * depth};
  }
  return (struct bob){0, 1, 1};
}

static void draw_chip(lv_obj_t *object, int chip, struct bob bob) {
  const float row_width = BRAND_CHIP_COUNT * shape.width + (BRAND_CHIP_COUNT - 1) * shape.gap;
  const float centre_x = (SCREEN_WIDTH - row_width) / 2 + shape.width / 2 +
    chip * (shape.width + shape.gap);
  const int32_t width = (int32_t)lroundf(shape.width * bob.scale_x);
  const int32_t height = (int32_t)lroundf(shape.height * bob.scale_y);
  const int32_t bottom = (int32_t)lroundf(ui_px(CHIPS_BOTTOM_Y) - design_scale() * bob.lift);
  const float smaller_scale = bob.scale_x < bob.scale_y ? bob.scale_x : bob.scale_y;
  lv_obj_set_size(object, width, height);
  lv_obj_set_pos(object, (int32_t)lroundf(centre_x - width / 2.0f), bottom - height);
  lv_obj_set_style_radius(object, (int32_t)lroundf(shape.radius * smaller_scale), 0);
}

static void drop_cover(void) {
  if (step_timer) lv_timer_delete(step_timer);
  step_timer = NULL;
  if (cover) lv_obj_delete(cover);
  cover = NULL;
  if (word_font) lv_tiny_ttf_destroy(word_font);
  word_font = NULL;
}

static int on_top(void) {
  lv_obj_t *layer = lv_layer_top();
  return lv_obj_get_index(cover) == (int32_t)lv_obj_get_child_count(layer) - 1;
}

static float design_scale(void) {
  return (float)SCREEN_HEIGHT / UI_DESIGN_HEIGHT;
}

static struct ui_brand_chips splash_chips(void) {
  const float scale = design_scale();
  return (struct ui_brand_chips){35 * scale, 26 * scale, 12 * scale, 3 * scale};
}

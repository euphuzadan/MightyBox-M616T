#include <math.h>
#include <string.h>
#include "ui_game_cover_crew.h"
#include "ui_game_cover_paint.h"
#include "ui_game_cover_rules.h"
#include "ui_internal.h"
#include "fonts.h"

#define PROMPT_BOTTOM ui_px(42)
#define BADGE_RIGHT ui_px(44)
#define BADGE_BOTTOM ui_px(52)
#define OPTIONS_LEFT ui_px(44)
#define OPTIONS_BOTTOM ui_px(46)
#define OPTIONS_GAP ui_px(10)
#define OPTIONS_DOT ui_px(18)
#define CHIP_WIDTH ui_px(18)
#define CHIP_HEIGHT ui_px(14)
#define CHIP_GAP ui_px(6)
#define CHIP_RADIUS ui_px(3)
#define OK_GUARD_MS 300
#define PROMPT_FROM_MS 950
#define PROMPT_FADE_MS 400
#define PLAIN_TITLE_PX ui_px(104)
#define PLAIN_ICON_SIZE ui_px(150)
#define PLAIN_GAP ui_px(26)
#define PLAIN_LIFT ui_px(36)
#define OPA_STEP 8
#define TICK_PERIOD_MS 1000
#define LOOP_FRAME_MS 40
#define REFRESH_MS 20
#define PART_ROWS 8
#define CLOCK_STEP_LIMIT_MS 40
#define ENTRANCE_MS ((int)(COVER_ENTRANCE_SECONDS * 1000))

struct cover_item {
  const struct cover_image *image;
  int home_x;
  int home_y;
  struct cover_area place;
  int opa;
  int flash;
};

struct entrance_clock {
  int elapsed_ms;
  int drawn_ms;
  uint32_t tick;
  uint32_t refresh;
  int refresh_known;
};

static lv_obj_t *layer;
static lv_obj_t *canvas;
static lv_obj_t *prompt;
static lv_obj_t *plain;
static lv_obj_t *plain_icon;
static lv_obj_t *plain_title;
static lv_font_t *plain_font;
static uint32_t opened_at;
static struct entrance_clock entrance;
static float scale;
static const struct cover_spec *spec;
static struct cover_image plate;
static struct cover_image band;
static struct cover_image images[UI_COVER_IMAGES];
static struct cover_item hero;
static struct cover_item logo;
static struct cover_item burst;
static struct cover_item sprites[COVER_SPRITES];
static int shine_left;
static int shine_shown;
static int logo_design_width;
static int logo_design_bottom;

static void build_canvas(void);
static void cover_all(lv_event_t *event);
static void paint_cover(lv_event_t *event);
static void paint_part(const void *context, int part);
static void paint_hero_and_sprites(const struct cover_canvas *target);
static void paint_title(const struct cover_canvas *target);
static void paint_item(const struct cover_canvas *target, const struct cover_item *item,
  const struct cover_tint *tint);
static void build_plain(void);
static lv_font_t *plain_title_font(void);
static void build_prompt(void);
static void build_badge(void);
static void build_options_key(void);
static void show_prompt_after(int delay_ms);
static void set_prompt_opa(void *unused, int32_t opa);
static void describe_cover(const struct ui_game_cover *cover);
static struct cover_image image_of(const struct ui_cover_picture *picture);
static void place_items(void);
static struct cover_item item_at(const struct cover_image *image, int x, int y);
static void start_ticking(void);
static void tick_cover(void *unused, int32_t value);
static int cover_on_top(void);
static void run_clock(void);
static int clock_step_ms(void);
static void pose_cover(float seconds);
static void pose_hero(float seconds);
static void pose_logo(float seconds);
static void pose_burst(float seconds);
static void pose_shine(float seconds);
static void pose_sprites(float seconds);
static void show_item(struct cover_item *item, struct cover_area place, int opa, int flash);
static struct cover_area shine_area(void);
static struct cover_area area_at(const struct cover_image *image, int x, int y);
static void redraw(struct cover_area area);
static int stepped_opa(float opacity);
static int scaled(float design_px);
static void forget_cover(void);

void ui_game_intro_build(lv_obj_t *screen) {
  layer = lv_obj_create(screen);
  lv_obj_remove_style_all(layer);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(layer, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(layer, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
  build_canvas();
  build_plain();
  build_prompt();
  build_badge();
  build_options_key();
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_intro_open(int game, const struct ui_game_cover *cover) {
  ui_game_intro_hide();
  spec = cover_spec_of(game);
  if (!spec || cover->image_count <= spec->image_count) {
    spec = NULL;
    return 1;
  }
  scale = (float)SCREEN_WIDTH / UI_DESIGN_WIDTH;
  describe_cover(cover);
  place_items();
  pose_cover(0);
  lv_obj_remove_flag(canvas, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  opened_at = lv_tick_get();
  entrance = (struct entrance_clock){.tick = opened_at};
  show_prompt_after(PROMPT_FROM_MS);
  start_ticking();
  return 0;
}

void ui_game_intro_open_plain(enum ui_game_icon icon, const char *name) {
  ui_game_intro_hide();
  lv_obj_set_style_text_font(plain_title, plain_title_font(), 0);
  lv_label_set_text(plain_title, name);
  ui_game_icon_set(plain_icon, icon, 0);
  lv_obj_remove_flag(plain, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  opened_at = lv_tick_get();
  show_prompt_after(OK_GUARD_MS);
}

void ui_game_intro_hide(void) {
  lv_anim_delete(NULL, set_prompt_opa);
  lv_anim_delete(NULL, tick_cover);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(plain, LV_OBJ_FLAG_HIDDEN);
  forget_cover();
}

void ui_game_intro_hold_ok(void) {
  opened_at = lv_tick_get();
}

int ui_game_intro_plain(void) {
  return ui_game_intro_showing() && !lv_obj_has_flag(plain, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_intro_showing(void) {
  return layer && !lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_intro_art_opa(void) {
  return ui_game_intro_showing() && spec ? LV_OPA_COVER : 0;
}

int ui_game_intro_takes_ok(void) {
  return lv_tick_elaps(opened_at) >= OK_GUARD_MS;
}

int ui_game_intro_try_ok(void) {
  if (ui_game_intro_takes_ok()) return 1;
  opened_at = lv_tick_get();
  return 0;
}

int ui_game_intro_animating(void) {
  return lv_anim_get(NULL, tick_cover) != NULL;
}

int ui_game_intro_entering(void) {
  return ui_game_intro_showing() && spec && entrance.elapsed_ms < ENTRANCE_MS && cover_on_top();
}

int ui_game_intro_title_top(void) {
  return logo.place.top;
}

int ui_game_intro_prompt_opa(void) {
  return lv_obj_get_style_opa(prompt, 0);
}

int ui_game_intro_sprite_opa(int sprite) {
  if (!spec || sprite < 0 || sprite >= spec->sprite_count) return -1;
  return sprites[sprite].opa;
}

static void build_canvas(void) {
  canvas = lv_obj_create(layer);
  lv_obj_remove_style_all(canvas);
  lv_obj_remove_flag(canvas, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(canvas, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_add_event_cb(canvas, cover_all, LV_EVENT_COVER_CHECK | LV_EVENT_PREPROCESS, NULL);
  lv_obj_add_event_cb(canvas, paint_cover, LV_EVENT_DRAW_MAIN, NULL);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
}

static void cover_all(lv_event_t *event) {
  lv_event_set_cover_res(event, LV_COVER_RES_COVER);
  lv_event_stop_processing(event);
}

static void paint_cover(lv_event_t *event) {
  if (!spec) return;
  const lv_layer_t *target_layer = lv_event_get_layer(event);
  const lv_area_t *clip = &target_layer->_clip_area;
  const struct cover_canvas target = {
    .pixels = (uint32_t *)(void *)target_layer->draw_buf->data,
    .row_pixels = (int)(target_layer->draw_buf->header.stride / sizeof(uint32_t)),
    .left = target_layer->buf_area.x1, .top = target_layer->buf_area.y1,
    .clip = {clip->x1, clip->y1, clip->x2 + 1, clip->y2 + 1},
  };
  const int rows = target.clip.bottom - target.clip.top;
  cover_crew_run(paint_part, &target, (rows + PART_ROWS - 1) / PART_ROWS);
}

static void paint_part(const void *context, int part) {
  struct cover_canvas target = *(const struct cover_canvas *)context;
  const int bottom = target.clip.bottom;
  target.clip.top += part * PART_ROWS;
  target.clip.bottom = target.clip.top + PART_ROWS < bottom ? target.clip.top + PART_ROWS : bottom;
  cover_paint_plate(&target, &plate);
  if (spec->hero_in_front) paint_title(&target);
  paint_hero_and_sprites(&target);
  if (!spec->hero_in_front) paint_title(&target);
}

static void paint_hero_and_sprites(const struct cover_canvas *target) {
  const struct cover_tint scrim = {COVER_SCRIM_COLOUR, COVER_SCRIM_SHARE,
    ui_game_cover_scrim_top(SCREEN_HEIGHT, scale), SCREEN_HEIGHT};
  paint_item(target, &hero, &scrim);
  for (int i = 0; i < spec->sprite_count; i++) paint_item(target, &sprites[i], &scrim);
}

static void paint_title(const struct cover_canvas *target) {
  const struct cover_tint flash = {0xffffff, logo.flash, 0, 0};
  paint_item(target, &logo, &flash);
  if (shine_shown) {
    cover_paint_shine(target, logo.image, &band, logo.home_x, logo.home_y, shine_left);
  }
  paint_item(target, &burst, NULL);
}

static void paint_item(const struct cover_canvas *target, const struct cover_item *item,
  const struct cover_tint *tint) {
  if (item->opa) {
    cover_paint_picture(target, item->image, item->place, item->opa, tint);
  }
}

static void build_plain(void) {
  plain = lv_obj_create(layer);
  lv_obj_remove_style_all(plain);
  lv_obj_remove_flag(plain, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(plain, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(plain, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(plain, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(plain, PLAIN_GAP, 0);
  plain_icon = ui_game_icon_create(plain, PLAIN_ICON_SIZE);
  plain_title = ui_text(plain, ui_fonts.display, COLOUR_TEXT_1, "");
  lv_obj_align(plain, LV_ALIGN_CENTER, 0, -PLAIN_LIFT);
  lv_obj_add_flag(plain, LV_OBJ_FLAG_HIDDEN);
}

static lv_font_t *plain_title_font(void) {
  if (!plain_font) {
    plain_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, PLAIN_TITLE_PX);
  }
  return plain_font;
}

static void build_prompt(void) {
  prompt = ui_text(layer, ui_fonts.title, COLOUR_TEXT_1, "Press OK to start");
  lv_obj_align(prompt, LV_ALIGN_BOTTOM_MID, 0, -PROMPT_BOTTOM);
}

static void build_badge(void) {
  lv_obj_t *badge = lv_obj_create(layer);
  lv_obj_remove_style_all(badge);
  const int width = BRAND_CHIP_COUNT * CHIP_WIDTH + (BRAND_CHIP_COUNT - 1) * CHIP_GAP;
  lv_obj_set_size(badge, width, CHIP_HEIGHT);
  lv_obj_align(badge, LV_ALIGN_BOTTOM_RIGHT, -BADGE_RIGHT, -BADGE_BOTTOM);
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    lv_obj_t *chip = lv_obj_create(badge);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, CHIP_WIDTH, CHIP_HEIGHT);
    lv_obj_set_pos(chip, i * (CHIP_WIDTH + CHIP_GAP), 0);
    lv_obj_set_style_radius(chip, CHIP_RADIUS, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(ui_brand_chip_colours[i]), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  }
}

static void build_options_key(void) {
  lv_obj_t *row = lv_obj_create(layer);
  lv_obj_remove_style_all(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, OPTIONS_GAP, 0);
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, OPTIONS_DOT, OPTIONS_DOT);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_KEY_YELLOW), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  ui_text(row, ui_fonts.section, COLOUR_TEXT_1, "Options");
  lv_obj_align(row, LV_ALIGN_BOTTOM_LEFT, OPTIONS_LEFT, -OPTIONS_BOTTOM);
}

static void show_prompt_after(int delay_ms) {
  lv_anim_delete(NULL, set_prompt_opa);
  set_prompt_opa(NULL, LV_OPA_TRANSP);
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, NULL);
  lv_anim_set_values(&animation, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_delay(&animation, (uint32_t)delay_ms);
  lv_anim_set_duration(&animation, PROMPT_FADE_MS);
  lv_anim_set_exec_cb(&animation, set_prompt_opa);
  lv_anim_start(&animation);
}

static void set_prompt_opa(void *unused, int32_t opa) {
  (void)unused;
  lv_obj_set_style_opa(prompt, (lv_opa_t)opa, 0);
}

static void describe_cover(const struct ui_game_cover *cover) {
  plate = image_of(&cover->plate);
  band = image_of(&cover->band);
  for (int i = 0; i <= spec->image_count; i++) images[i] = image_of(&cover->images[i]);
}

static struct cover_image image_of(const struct ui_cover_picture *picture) {
  return (struct cover_image){picture->pixels, picture->width, picture->height};
}

static void place_items(void) {
  hero = item_at(&images[COVER_HERO_IMAGE], scaled((float)spec->hero_x),
    scaled((float)spec->hero_y));
  logo = item_at(&images[COVER_LOGO_IMAGE], scaled((float)spec->logo_x),
    scaled((float)spec->logo_y));
  logo_design_width = (int)lroundf((float)logo.image->width / scale);
  logo_design_bottom = spec->logo_y + (int)lroundf((float)logo.image->height / scale);
  const struct cover_image *light = &images[spec->image_count];
  burst = item_at(light, logo.home_x + (logo.image->width - light->width) / 2,
    logo.home_y + (logo.image->height - light->height) / 2);
  for (int i = 0; i < spec->sprite_count; i++) {
    sprites[i] = item_at(&images[spec->sprites[i].image], 0, 0);
  }
  shine_shown = 0;
}

static struct cover_item item_at(const struct cover_image *image, int x, int y) {
  return (struct cover_item){image, x, y, area_at(image, x, y), 0, 0};
}

static void start_ticking(void) {
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, NULL);
  lv_anim_set_values(&animation, 0, TICK_PERIOD_MS);
  lv_anim_set_duration(&animation, TICK_PERIOD_MS);
  lv_anim_set_repeat_count(&animation, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_exec_cb(&animation, tick_cover);
  lv_anim_start(&animation);
}

static void tick_cover(void *unused, int32_t value) {
  (void)unused;
  (void)value;
  if (!spec || !cover_on_top()) return;
  const int was_entering = entrance.elapsed_ms < ENTRANCE_MS;
  run_clock();
  const int looping = entrance.elapsed_ms >= ENTRANCE_MS;
  if (was_entering && looping) ui_games_note_stage("ENTERED");
  if (looping && entrance.elapsed_ms - entrance.drawn_ms < LOOP_FRAME_MS) return;
  if (entrance.elapsed_ms == entrance.drawn_ms) return;
  entrance.drawn_ms = entrance.elapsed_ms;
  pose_cover((float)entrance.elapsed_ms / 1000.0f);
}

static int cover_on_top(void) {
  return !ui_screensaver_showing() && !ui_help_showing() && !ui_pin_showing() &&
    ui_notice_shown() == UI_NOTICE_NONE && !ui_update_prompt_showing() &&
    !ui_updating_showing() && !ui_resolution_confirm_showing() && !ui_pair_showing();
}

static void run_clock(void) {
  const int step_ms = clock_step_ms();
  entrance.elapsed_ms += step_ms < CLOCK_STEP_LIMIT_MS ? step_ms : CLOCK_STEP_LIMIT_MS;
}

static int clock_step_ms(void) {
  const uint32_t tick = lv_tick_get();
  const uint32_t ticks_ms = tick - entrance.tick;
  entrance.tick = tick;
  uint32_t refresh = 0;
  const int follows = ui_games_refresh(&refresh);
  const uint32_t refreshes = follows && entrance.refresh_known ? refresh - entrance.refresh : 0;
  entrance.refresh = refresh;
  entrance.refresh_known = follows;
  return (int)(follows ? refreshes * REFRESH_MS : ticks_ms);
}

static void pose_cover(float seconds) {
  pose_hero(seconds);
  pose_logo(seconds);
  pose_burst(seconds);
  pose_shine(seconds);
  pose_sprites(seconds);
}

static void pose_hero(float seconds) {
  const struct cover_point offset = cover_hero_offset(spec, seconds);
  const struct cover_area place = area_at(hero.image, hero.home_x + scaled(offset.x),
    hero.home_y + scaled(offset.y));
  show_item(&hero, place, stepped_opa(cover_hero_opacity(seconds)), 0);
}

static void pose_logo(float seconds) {
  const struct cover_logo_pose pose = cover_logo_pose(logo_design_bottom, seconds);
  const int width = (int)lroundf((float)logo.image->width * pose.scale_x);
  const int height = (int)lroundf((float)logo.image->height * pose.scale_y);
  const int left = logo.home_x + (logo.image->width - width) / 2;
  const int bottom = logo.home_y + logo.image->height - scaled(pose.drop);
  const struct cover_area place = {left, bottom - height, left + width, bottom};
  show_item(&logo, place, pose.shown ? LV_OPA_COVER : 0, stepped_opa(pose.flash));
}

static void pose_burst(float seconds) {
  show_item(&burst, burst.place, stepped_opa(cover_burst_opacity(seconds)), 0);
}

static void pose_shine(float seconds) {
  const float loop_seconds = seconds - COVER_ENTRANCE_SECONDS;
  const int left = scaled(cover_shine_left(logo_design_width, loop_seconds));
  const int crossing = loop_seconds >= 0 && left < logo.image->width && left + band.width > 0;
  if (crossing == shine_shown && (!crossing || left == shine_left)) return;
  if (shine_shown) redraw(shine_area());
  shine_shown = crossing;
  shine_left = left;
  if (shine_shown) redraw(shine_area());
}

static void pose_sprites(float seconds) {
  const float loop_seconds = seconds - COVER_ENTRANCE_SECONDS;
  for (int i = 0; i < spec->sprite_count; i++) {
    const struct cover_sprite *sprite = &spec->sprites[i];
    struct cover_item *item = &sprites[i];
    const int opa = loop_seconds < 0 ? 0 : stepped_opa(cover_sprite_opacity(sprite, loop_seconds));
    if (!opa && !item->opa) continue;
    const struct cover_point centre = cover_sprite_centre(sprite, loop_seconds);
    const int follow_x = sprite->attached ? hero.place.left - hero.home_x : 0;
    const int follow_y = sprite->attached ? hero.place.top - hero.home_y : 0;
    const struct cover_area place = area_at(item->image,
      scaled(centre.x) - item->image->width / 2 + follow_x,
      scaled(centre.y) - item->image->height / 2 + follow_y);
    show_item(item, place, opa, 0);
  }
}

static void show_item(struct cover_item *item, struct cover_area place, int opa, int flash) {
  const int same_look = opa == item->opa && flash == item->flash;
  if (same_look && !memcmp(&place, &item->place, sizeof place)) return;
  if (item->opa) redraw(item->place);
  item->place = place;
  item->opa = opa;
  item->flash = flash;
  if (item->opa) redraw(item->place);
}

static struct cover_area shine_area(void) {
  const struct cover_area light = {logo.home_x + shine_left, logo.home_y,
    logo.home_x + shine_left + band.width, logo.home_y + band.height};
  return cover_area_shared(light, area_at(logo.image, logo.home_x, logo.home_y));
}

static struct cover_area area_at(const struct cover_image *image, int x, int y) {
  return (struct cover_area){x, y, x + image->width, y + image->height};
}

static void redraw(struct cover_area area) {
  if (cover_area_empty(area)) return;
  const lv_area_t changed = {area.left, area.top, area.right - 1, area.bottom - 1};
  lv_obj_invalidate_area(canvas, &changed);
}

static int stepped_opa(float opacity) {
  const int opa = (int)lroundf(opacity * LV_OPA_COVER);
  if (opa < OPA_STEP / 2) return 0;
  if (opa > LV_OPA_COVER - OPA_STEP / 2) return LV_OPA_COVER;
  return (opa + OPA_STEP / 2) / OPA_STEP * OPA_STEP;
}

static int scaled(float design_px) {
  return (int)lroundf(design_px * scale);
}

static void forget_cover(void) {
  if (!spec) return;
  spec = NULL;
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
  plate = (struct cover_image){0};
  band = (struct cover_image){0};
  memset(images, 0, sizeof images);
}

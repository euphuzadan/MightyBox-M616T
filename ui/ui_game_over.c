#include <math.h>
#include <stdio.h>
#include "ui_internal.h"

#define CARD_MIN_WIDTH ui_px(520)
#define CARD_PAD_HOR ui_px(48)
#define CARD_PAD_VER ui_px(28)
#define LINE_GAP ui_px(6)
#define BLOCK_GAP ui_px(20)
#define TITLE_GAP ui_px(8)
#define TITLE_SCALE_PERCENT 80
#define LINE_TEXT 160
#define SCORE_TEXT 48

#define CARD_FADE_MS 200
#define SLAM_MS 420
#define SLAM_HIT_MS 150
#define SLAM_SHOW_MS 90
#define SLAM_FROM_SCALE 1.6f
#define SLAM_SQUASH 0.09f
#define SCALE_ONE 256
#define PI_F 3.14159265f

static lv_obj_t *tint;
static lv_obj_t *frame;
static lv_obj_t *title;
static int elapsed_ms;
static int end_ms;

static lv_obj_t *build_frame(void);
static void add_title(const struct ui_game_over *over);
static enum ui_end_title end_title_of(const struct ui_game_over *over);
static void add_score(const struct ui_game_over *over);
static void add_best(const struct ui_game_over *over);
static void add_stats(const struct ui_game_over *over);
static void add_extra(const struct ui_game_over *over);
static void add_hints(void);
static void gap_above(lv_obj_t *item, int gap);
static void widen_to_minimum(void);
static void show_moment(void);
static void pose_title(void);
static float slam_scale(int age_ms);
static void set_opa(lv_obj_t *object, float shown);
static void set_layered_opa(lv_obj_t *object, float shown);
static float phase(int from_ms, int duration_ms);

lv_obj_t *ui_game_over_show(lv_obj_t *parent, const struct ui_game_over *over) {
  tint = ui_modal_tint(parent);
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  frame = build_frame();
  add_title(over);
  add_score(over);
  add_best(over);
  add_stats(over);
  add_extra(over);
  add_hints();
  widen_to_minimum();
  lv_obj_center(frame);
  lv_obj_update_layout(frame);
  end_ms = ui_game_modal_title_is_art(title) ? CARD_FADE_MS + SLAM_MS : CARD_FADE_MS;
  elapsed_ms = 0;
  show_moment();
  return tint;
}

void ui_game_over_advance(int elapsed) {
  if (!ui_game_over_animating()) return;
  elapsed_ms += elapsed;
  if (elapsed_ms > end_ms) elapsed_ms = end_ms;
  show_moment();
}

int ui_game_over_animating(void) {
  return tint && elapsed_ms < end_ms;
}

void ui_game_over_skip(void) {
  if (!tint) return;
  elapsed_ms = end_ms;
  show_moment();
}

void ui_game_over_forget(void) {
  tint = NULL;
  frame = NULL;
  title = NULL;
}

static lv_obj_t *build_frame(void) {
  lv_obj_t *card = lv_obj_create(tint);
  lv_obj_remove_style_all(card);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(card, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_set_size(card, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(card, LINE_GAP, 0);
  lv_obj_set_style_pad_hor(card, CARD_PAD_HOR, 0);
  lv_obj_set_style_pad_ver(card, CARD_PAD_VER, 0);
  ui_game_modal_dress(card);
  return card;
}

static void add_title(const struct ui_game_over *over) {
  title = over->title_words
    ? ui_game_modal_words(frame, over->title_words, TITLE_SCALE_PERCENT)
    : ui_game_modal_title(frame, end_title_of(over), TITLE_SCALE_PERCENT);
  lv_obj_set_style_margin_bottom(title, TITLE_GAP, 0);
}

static enum ui_end_title end_title_of(const struct ui_game_over *over) {
  if (over->won) return UI_END_YOU_WIN;
  if (over->free_play) return UI_END_WELL_PLAYED;
  if (over->new_best) return UI_END_NEW_BEST;
  if (over->end_title == UI_END_ROUND_OVER) return UI_END_ROUND_OVER;
  return UI_END_GAME_OVER;
}

static void add_score(const struct ui_game_over *over) {
  if (over->result) {
    ui_text(frame, ui_fonts.body, COLOUR_TEXT_1, over->result);
    return;
  }
  char text[SCORE_TEXT];
  over->format_score(over->score, text, sizeof text);
  ui_text(frame, ui_fonts.display, COLOUR_TEXT_1, text);
}

static void add_best(const struct ui_game_over *over) {
  char line[LINE_TEXT];
  if (over->free_play) {
    ui_text(frame, ui_fonts.body, COLOUR_TEXT_2, "Free play · no best saved");
    return;
  }
  if (!over->best || !*over->best) return;
  if (over->level && over->lowest_wins) {
    snprintf(line, sizeof line,
      over->new_best ? "%s · Old best round: %s" : "%s · Best round: %s", over->level, over->best);
  } else if (over->level) {
    snprintf(line, sizeof line,
      over->new_best ? "%s · Old best: %s" : "%s · Best: %s", over->level, over->best);
  } else {
    snprintf(line, sizeof line, over->new_best ? "Old best: %s" : "Best: %s", over->best);
  }
  ui_text(frame, ui_fonts.body, COLOUR_TEXT_2, line);
}

static void add_stats(const struct ui_game_over *over) {
  if (!over->stats[0]) return;
  lv_obj_t *row = lv_obj_create(frame);
  lv_obj_remove_style_all(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  char text[LINE_TEXT];
  for (int i = 0; i < UI_GAME_OVER_STATS && over->stats[i]; i++) {
    snprintf(text, sizeof text, "%s%s", i ? " · " : "", over->stats[i]);
    ui_text(row, ui_fonts.meta, COLOUR_TEXT_3, text);
  }
}

static void add_extra(const struct ui_game_over *over) {
  if (!over->build_extra) return;
  lv_obj_t *block = lv_obj_create(frame);
  lv_obj_remove_style_all(block);
  lv_obj_remove_flag(block, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(block, over->extra_width, over->extra_height);
  gap_above(block, BLOCK_GAP);
  over->build_extra(block);
}

static void add_hints(void) {
  lv_obj_t *bar = ui_hint_bar(frame, LV_SIZE_CONTENT, 0);
  gap_above(bar, BLOCK_GAP);
  ui_key_hint(bar, "OK", "Play again");
  ui_key_hint(bar, "Back", "Games");
}

static void gap_above(lv_obj_t *item, int gap) {
  lv_obj_set_style_margin_top(item, gap - LINE_GAP, 0);
}

static void widen_to_minimum(void) {
  lv_obj_update_layout(frame);
  if (lv_obj_get_width(frame) >= CARD_MIN_WIDTH) return;
  lv_obj_set_width(frame, CARD_MIN_WIDTH);
  lv_obj_update_layout(frame);
}

static void show_moment(void) {
  const float t = phase(0, CARD_FADE_MS);
  set_opa(frame, t);
  const lv_opa_t opa = (lv_opa_t)((float)MODAL_TINT_OPA * t);
  if (lv_obj_get_style_bg_opa(tint, 0) != opa) lv_obj_set_style_bg_opa(tint, opa, 0);
  if (ui_game_modal_title_is_art(title)) pose_title();
}

static void pose_title(void) {
  const int scale = (int)lroundf(slam_scale(elapsed_ms - CARD_FADE_MS) * SCALE_ONE);
  lv_obj_set_style_transform_pivot_x(title, lv_obj_get_width(title) / 2, 0);
  lv_obj_set_style_transform_pivot_y(title, lv_obj_get_height(title) / 2, 0);
  set_layered_opa(title, phase(CARD_FADE_MS, SLAM_SHOW_MS));
  if (lv_obj_get_style_transform_scale_x(title, 0) == scale) return;
  lv_obj_set_style_transform_scale(title, scale, 0);
}

static float slam_scale(int age_ms) {
  if (age_ms < 0) return SLAM_FROM_SCALE;
  if (age_ms >= SLAM_MS) return 1.0f;
  if (age_ms < SLAM_HIT_MS) {
    const float t = (float)age_ms / SLAM_HIT_MS;
    return SLAM_FROM_SCALE + (1.0f - SLAM_FROM_SCALE) * t * t;
  }
  const float u = (float)(age_ms - SLAM_HIT_MS) / (SLAM_MS - SLAM_HIT_MS);
  return 1.0f - SLAM_SQUASH * sinf(2.0f * PI_F * u) * (1.0f - u) * (1.0f - u);
}

static void set_opa(lv_obj_t *object, float shown) {
  const lv_opa_t opa = (lv_opa_t)lroundf(LV_OPA_COVER * shown);
  if (lv_obj_get_style_opa(object, 0) == opa) return;
  lv_obj_set_style_opa(object, opa, 0);
}

static void set_layered_opa(lv_obj_t *object, float shown) {
  const lv_opa_t opa = (lv_opa_t)lroundf(LV_OPA_COVER * shown);
  if (lv_obj_get_style_opa_layered(object, 0) == opa) return;
  lv_obj_set_style_opa_layered(object, opa, 0);
}

static float phase(int from_ms, int duration_ms) {
  if (elapsed_ms <= from_ms) return 0.0f;
  if (elapsed_ms >= from_ms + duration_ms) return 1.0f;
  return (float)(elapsed_ms - from_ms) / (float)duration_ms;
}

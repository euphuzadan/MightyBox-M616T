#include <stdio.h>
#include "ui_internal.h"

#define PILL_RADIUS ui_px(8)
#define PILL_PAD_HOR ui_px(10)
#define PILL_PAD_VER ui_px(3)
#define PILL_PART_GAP ui_px(6)
#define PILL_GAP ui_px(10)
#define SQUARE ui_px(12)
#define SQUARE_RADIUS ui_px(3)

struct player_pill {
  lv_obj_t *box;
  lv_obj_t *square;
  lv_obj_t *label;
};

static struct player_pill pills[GAME_PLAYERS_MOST];
static struct player_pill turn_pill;

static struct player_pill build_player_pill(lv_obj_t *stage);
static void dress_pill(const struct player_pill *pill, uint32_t colour, const char *text);

lv_obj_t *ui_game_pill(lv_obj_t *parent) {
  lv_obj_t *pill = lv_obj_create(parent);
  lv_obj_remove_style_all(pill);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(pill, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(pill, PILL_RADIUS, 0);
  lv_obj_set_style_pad_hor(pill, PILL_PAD_HOR, 0);
  lv_obj_set_style_pad_ver(pill, PILL_PAD_VER, 0);
  lv_obj_set_style_pad_column(pill, PILL_PART_GAP, 0);
  lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
  return pill;
}

void ui_game_player_pills_build(lv_obj_t *stage) {
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    pills[player] = build_player_pill(stage);
  }
  turn_pill = build_player_pill(stage);
}

void ui_game_player_pills_show(const struct game_players *players, const uint32_t *colours,
  int left, int middle) {
  int x = left;
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    const struct player_pill *pill = &pills[player];
    char text[UI_TEXT];
    snprintf(text, sizeof text, "Player %d · %s", player + 1,
      ui_game_difficulty_name(players->levels[player]));
    dress_pill(pill, colours[player], text);
    lv_obj_set_pos(pill->box, x, middle - lv_obj_get_height(pill->box) / 2);
    x += lv_obj_get_width(pill->box) + PILL_GAP;
  }
}

void ui_game_player_pills_show_turn(int player, uint32_t colour, int centre, int middle) {
  if (!player) {
    lv_obj_add_flag(turn_pill.box, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  char text[UI_TEXT];
  snprintf(text, sizeof text, "Player %d's turn", player);
  dress_pill(&turn_pill, colour, text);
  lv_obj_set_pos(turn_pill.box, centre - lv_obj_get_width(turn_pill.box) / 2,
    middle - lv_obj_get_height(turn_pill.box) / 2);
}

void ui_game_player_pills_hide(void) {
  for (int player = 0; player < GAME_PLAYERS_MOST; player++) {
    lv_obj_add_flag(pills[player].box, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_add_flag(turn_pill.box, LV_OBJ_FLAG_HIDDEN);
}

static struct player_pill build_player_pill(lv_obj_t *stage) {
  struct player_pill pill = {.box = ui_game_pill(stage)};
  pill.square = lv_obj_create(pill.box);
  lv_obj_remove_style_all(pill.square);
  lv_obj_remove_flag(pill.square, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(pill.square, SQUARE, SQUARE);
  lv_obj_set_style_radius(pill.square, SQUARE_RADIUS, 0);
  lv_obj_set_style_bg_opa(pill.square, LV_OPA_COVER, 0);
  pill.label = ui_text(pill.box, ui_fonts.meta, COLOUR_TEXT_1, "");
  return pill;
}

static void dress_pill(const struct player_pill *pill, uint32_t colour, const char *text) {
  lv_obj_set_style_bg_color(pill->square, lv_color_hex(colour), 0);
  lv_label_set_text(pill->label, text);
  lv_obj_remove_flag(pill->box, LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(pill->box);
}

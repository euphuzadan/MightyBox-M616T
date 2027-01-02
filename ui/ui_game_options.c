#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define CARD_PAD_HOR ui_px(40)
#define CARD_PAD_VER ui_px(32)
#define CARD_ROW_GAP ui_px(18)
#define BODY_GAP ui_px(28)
#define OPTION_WIDTH ui_px(500)
#define OPTION_HEIGHT ui_px(50)
#define OPTION_GAP ui_px(8)
#define OPTION_RADIUS ui_px(10)
#define OPTION_PAD ui_px(18)
#define THUMB_WIDTH ui_px(256)
#define THUMB_HEIGHT ui_px(144)
#define THUMB_EDGE ui_px(1)

enum option_row { ROW_GRAPHICS, ROW_DIFFICULTY, ROW_VOICE, ROW_MUSIC, ROW_COUNT };

static const char *const row_names[ROW_COUNT] = {
  "Graphics", "Difficulty", "Voiceover", "Music",
};
static const char *const graphics_names[2] = {"Detailed", "Simple"};
static const char *const difficulty_names[GAME_DIFFICULTY_COUNT] = {"Easy", "Normal", "Hard",
  "Free play"};
static const char *const voice_names[UI_GAME_VOICE_COUNT] = {
  "Australian", "American", "Off",
};
static const char *const music_names[2] = {"Off", "On"};

static lv_obj_t *tint;
static lv_obj_t *card;
static lv_obj_t *rows[ROW_COUNT];
static lv_obj_t *names[ROW_COUNT];
static lv_obj_t *values[ROW_COUNT];
static lv_obj_t *thumb;
static lv_image_dsc_t thumb_image;
static struct ui_game_thumbs thumbs;
static struct ui_game_choices chosen;
static int focused;
static int difficulties;
static int in_game;
static int difficulty_left_out;
static struct ui_game_choices running;
static lv_obj_t *hint_bar;

static void build_card(const char *title);
static lv_obj_t *add_box(lv_obj_t *parent);
static void add_rows(lv_obj_t *body);
static void add_thumb(lv_obj_t *body);
static void add_hints(void);
static void show_hints(void);
static void refresh(void);
static void show_thumb(void);
static const char *value_text(int row, char *out, size_t size);
static int has_detailed(void);
static int shown_simple(void);
static void change(int row, int step);
static int wrapped(int value, int step, int count);
static void forget_thumb(void);

void ui_game_options_build(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
}

void ui_game_options_show(const char *title, const struct ui_game_choices *choices,
  const struct ui_game_thumbs *game_thumbs, int free_play_offered) {
  ui_game_options_hide();
  chosen = *choices;
  difficulties = free_play_offered ? GAME_DIFFICULTY_COUNT : GAME_DIFFICULTY_FREE_PLAY;
  thumbs = *game_thumbs;
  focused = ROW_GRAPHICS;
  build_card(title);
  refresh();
  lv_obj_center(card);
  lv_obj_move_foreground(tint);
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

void ui_game_options_show_in_game(const char *title, const struct ui_game_choices *choices,
  const struct ui_game_thumbs *game_thumbs, int free_play_offered) {
  ui_game_options_show(title, choices, game_thumbs, free_play_offered);
  in_game = 1;
  running = *choices;
  refresh();
}

void ui_game_options_leave_out_difficulty(void) {
  difficulty_left_out = 1;
  lv_obj_add_flag(rows[ROW_DIFFICULTY], LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(card);
  lv_obj_center(card);
}

const char *ui_game_difficulty_name(enum game_difficulty level) {
  return difficulty_names[level];
}

int ui_game_options_needs_restart(void) {
  if (!in_game) return 0;
  const int running_simple = running.simple || !has_detailed();
  return chosen.difficulty != running.difficulty || shown_simple() != running_simple;
}

void ui_game_options_hide(void) {
  in_game = 0;
  difficulty_left_out = 0;
  if (!tint) return;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  if (card) lv_obj_delete(card);
  card = NULL;
  forget_thumb();
}

int ui_game_options_showing(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_options_handle_key(enum ui_key key) {
  const int closes = key == UI_KEY_OK || key == UI_KEY_BACK || key == UI_KEY_EXIT ||
    key == UI_KEY_MENU || key == UI_KEY_YELLOW;
  if (closes) return 1;
  const int step = key == UI_KEY_RIGHT ? 1 : key == UI_KEY_LEFT ? -1 : 0;
  const int move = key == UI_KEY_DOWN ? 1 : key == UI_KEY_UP ? -1 : 0;
  const int skipped = difficulty_left_out && focused + move == ROW_DIFFICULTY;
  const int next = focused + move * (1 + skipped);
  if (move && next >= 0 && next < ROW_COUNT) {
    focused = next;
    ui_play_menu_sound("focus");
  }
  if (step) change(focused, step);
  refresh();
  return 0;
}

struct ui_game_choices ui_game_options_chosen(void) {
  return chosen;
}

int ui_game_options_row(void) {
  return focused;
}

const char *ui_game_options_graphics(void) {
  return graphics_names[shown_simple()];
}

static void build_card(const char *title) {
  card = add_box(tint);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, CARD_ROW_GAP, 0);
  lv_obj_set_style_pad_hor(card, CARD_PAD_HOR, 0);
  lv_obj_set_style_pad_ver(card, CARD_PAD_VER, 0);
  ui_game_modal_dress(card);
  ui_text(card, ui_fonts.section, COLOUR_TEXT_1, title);
  lv_obj_t *body = add_box(card);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(body, BODY_GAP, 0);
  add_rows(body);
  add_thumb(body);
  add_hints();
}

static lv_obj_t *add_box(lv_obj_t *parent) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  return box;
}

static void add_rows(lv_obj_t *body) {
  lv_obj_t *column = add_box(body);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, OPTION_GAP, 0);
  for (int i = 0; i < ROW_COUNT; i++) {
    rows[i] = add_box(column);
    lv_obj_set_size(rows[i], OPTION_WIDTH, OPTION_HEIGHT);
    lv_obj_set_style_radius(rows[i], OPTION_RADIUS, 0);
    lv_obj_set_style_bg_opa(rows[i], LV_OPA_COVER, 0);
    names[i] = ui_text(rows[i], ui_fonts.body, COLOUR_TEXT_2, row_names[i]);
    lv_obj_align(names[i], LV_ALIGN_LEFT_MID, OPTION_PAD, 0);
    values[i] = ui_text(rows[i], ui_body_bold_font(), COLOUR_TEXT_1, "");
    lv_obj_align(values[i], LV_ALIGN_RIGHT_MID, -OPTION_PAD, 0);
  }
}

static void add_thumb(lv_obj_t *body) {
  lv_obj_t *frame = add_box(body);
  lv_obj_set_size(frame, THUMB_WIDTH, THUMB_HEIGHT);
  lv_obj_set_style_pad_all(frame, THUMB_EDGE, 0);
  lv_obj_set_style_bg_color(frame, lv_color_hex(COLOUR_HAIRLINE), 0);
  lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
  thumb = lv_image_create(frame);
  lv_obj_set_size(thumb, THUMB_WIDTH - 2 * THUMB_EDGE, THUMB_HEIGHT - 2 * THUMB_EDGE);
  lv_obj_center(thumb);
  lv_image_set_inner_align(thumb, LV_IMAGE_ALIGN_STRETCH);
}

static void add_hints(void) {
  hint_bar = ui_hint_bar(card, LV_SIZE_CONTENT, 0);
}

static void show_hints(void) {
  lv_obj_clean(hint_bar);
  if (!ui_game_options_needs_restart()) {
    ui_key_hint(hint_bar, "OK", "Done");
    return;
  }
  ui_key_hint(hint_bar, "OK", "Restart game");
  ui_key_hint(hint_bar, "Back", "Cancel");
}

static void refresh(void) {
  for (int i = 0; i < ROW_COUNT; i++) {
    const int on = i == focused;
    lv_obj_set_style_bg_color(rows[i], lv_color_hex(on ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
    lv_obj_set_style_text_color(names[i], lv_color_hex(on ? COLOUR_BG : COLOUR_TEXT_2), 0);
    lv_obj_set_style_text_color(values[i], lv_color_hex(on ? COLOUR_BG : COLOUR_TEXT_1), 0);
    char text[UI_TEXT];
    lv_label_set_text(values[i], value_text(i, text, sizeof text));
  }
  show_thumb();
  show_hints();
}

static void show_thumb(void) {
  const struct ui_cover_picture *picture = shown_simple() ? &thumbs.simple : &thumbs.detailed;
  forget_thumb();
  if (!picture->pixels) {
    lv_image_set_src(thumb, NULL);
    return;
  }
  ui_describe_xrgb(&thumb_image, picture->pixels, picture->width, picture->height);
  lv_image_set_src(thumb, &thumb_image);
}

static const char *value_text(int row, char *out, size_t size) {
  const char *value = row == ROW_GRAPHICS ? graphics_names[shown_simple()]
    : row == ROW_DIFFICULTY ? difficulty_names[chosen.difficulty]
    : row == ROW_VOICE ? voice_names[chosen.voice]
    : music_names[chosen.music != 0];
  const int fixed = row == ROW_GRAPHICS && !has_detailed();
  if (fixed) snprintf(out, size, "%s", value);
  else snprintf(out, size, "‹  %s  ›", value);
  return out;
}

static int has_detailed(void) {
  return thumbs.detailed.pixels != NULL;
}

static int shown_simple(void) {
  return chosen.simple || !has_detailed();
}

static void change(int row, int step) {
  if (row == ROW_GRAPHICS && !has_detailed()) return;
  if (row == ROW_GRAPHICS) chosen.simple = !chosen.simple;
  if (row == ROW_DIFFICULTY) {
    chosen.difficulty = (enum game_difficulty)wrapped((int)chosen.difficulty, step, difficulties);
  }
  if (row == ROW_VOICE) {
    chosen.voice = (enum ui_game_voice)wrapped((int)chosen.voice, step, UI_GAME_VOICE_COUNT);
  }
  if (row == ROW_MUSIC) chosen.music = !chosen.music;
  ui_play_menu_sound("focus");
}

static int wrapped(int value, int step, int count) {
  return (value + step + count) % count;
}

static void forget_thumb(void) {
  if (thumb_image.data) lv_image_cache_drop(&thumb_image);
  memset(&thumb_image, 0, sizeof thumb_image);
}

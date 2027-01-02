#include "ui_internal.h"

#define CARD_PAD_HOR ui_px(40)
#define CARD_PAD_VER ui_px(32)
#define CARD_ROW_GAP ui_px(18)
#define PLAYER_ROW_WIDTH ui_px(620)
#define PLAYER_ROW_HEIGHT ui_px(50)
#define PLAYER_ROW_GAP ui_px(8)
#define PLAYER_ROW_RADIUS ui_px(10)
#define PLAYER_ROW_PAD ui_px(18)
#define SQUARE ui_px(16)
#define SQUARE_RADIUS ui_px(4)
#define SQUARE_GAP ui_px(12)
#define OK_GUARD_MS 300

static const char *const choice_names[GAME_PLAYERS_MOST] = {"One player", "Two players"};
static const char *const player_names[GAME_PLAYERS_MOST] = {"Player 1", "Player 2"};

static lv_obj_t *tint;
static lv_obj_t *card;
static lv_obj_t *rows[GAME_PLAYERS_MOST];
static lv_obj_t *names[GAME_PLAYERS_MOST];
static lv_obj_t *values[GAME_PLAYERS_MOST];
static struct ui_game_players_card shown;
static int asks_difficulty;
static int focused;
static int two_pads;
static int remote_moved;
static uint32_t opened_at;

static void open_choice(void);
static void open_difficulty(void);
static void build_card(const char *title);
static void add_rows(void);
static void add_choice(int row);
static void add_player(int row);
static void add_hints(void);
static void place_card(void);
static void refresh(void);
static int cursor_shown(void);
static int takes_ok(void);
static enum ui_players_answer answer_ok(void);
static enum ui_players_answer go_back(enum ui_key key);
static void move_focus(int step);
static void change_level(int player, int step);
static lv_obj_t *add_box(lv_obj_t *parent);

void ui_game_players_build(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
}

void ui_game_players_show(const struct ui_game_players_card *fresh) {
  ui_game_players_hide();
  shown = *fresh;
  open_choice();
  lv_obj_move_foreground(tint);
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

void ui_game_players_hide(void) {
  if (!tint) return;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  if (card) lv_obj_delete(card);
  card = NULL;
}

int ui_game_players_showing(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_players_difficulty_showing(void) {
  return ui_game_players_showing() && asks_difficulty;
}

void ui_game_players_note_pads(int both) {
  if (both == two_pads) return;
  two_pads = both;
  remote_moved = 0;
  if (ui_game_players_showing()) refresh();
}

enum ui_players_answer ui_game_players_handle_key(enum ui_key key, int player) {
  if (key == UI_KEY_OK) return takes_ok() ? answer_ok() : UI_PLAYERS_WAIT;
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT || key == UI_KEY_MENU) return go_back(key);
  const int across = key == UI_KEY_RIGHT ? 1 : key == UI_KEY_LEFT ? -1 : 0;
  const int down = key == UI_KEY_DOWN ? 1 : key == UI_KEY_UP ? -1 : 0;
  const int own_row = asks_difficulty && player;
  if (asks_difficulty && !player && (across || down)) remote_moved = 1;
  if (down && !own_row) move_focus(down);
  if (across && asks_difficulty) change_level(own_row ? player - 1 : focused, across);
  refresh();
  return UI_PLAYERS_WAIT;
}

struct game_players ui_game_players_chosen(void) {
  return shown.chosen;
}

static void open_choice(void) {
  asks_difficulty = 0;
  focused = shown.chosen.count == GAME_PLAYERS_MOST;
  build_card(shown.title);
}

static void open_difficulty(void) {
  asks_difficulty = 1;
  focused = 0;
  remote_moved = 0;
  build_card("Difficulty");
}

static void build_card(const char *title) {
  if (card) lv_obj_delete(card);
  card = add_box(tint);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, CARD_ROW_GAP, 0);
  lv_obj_set_style_pad_hor(card, CARD_PAD_HOR, 0);
  lv_obj_set_style_pad_ver(card, CARD_PAD_VER, 0);
  ui_game_modal_dress(card);
  ui_text(card, ui_fonts.section, COLOUR_TEXT_1, title);
  add_rows();
  add_hints();
  refresh();
  place_card();
  opened_at = lv_tick_get();
}

static void add_rows(void) {
  lv_obj_t *column = add_box(card);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, PLAYER_ROW_GAP, 0);
  for (int row = 0; row < GAME_PLAYERS_MOST; row++) {
    rows[row] = add_box(column);
    lv_obj_set_size(rows[row], PLAYER_ROW_WIDTH, PLAYER_ROW_HEIGHT);
    lv_obj_set_style_radius(rows[row], PLAYER_ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(rows[row], LV_OPA_COVER, 0);
    if (asks_difficulty) add_player(row);
    else add_choice(row);
  }
}

static void add_choice(int row) {
  names[row] = ui_text(rows[row], ui_body_bold_font(), COLOUR_TEXT_1, choice_names[row]);
  lv_obj_align(names[row], LV_ALIGN_LEFT_MID, PLAYER_ROW_PAD, 0);
  values[row] = NULL;
}

static void add_player(int row) {
  lv_obj_t *square = add_box(rows[row]);
  lv_obj_set_size(square, SQUARE, SQUARE);
  lv_obj_set_style_radius(square, SQUARE_RADIUS, 0);
  lv_obj_set_style_bg_color(square, lv_color_hex(shown.colours[row]), 0);
  lv_obj_set_style_bg_opa(square, LV_OPA_COVER, 0);
  lv_obj_align(square, LV_ALIGN_LEFT_MID, PLAYER_ROW_PAD, 0);
  names[row] = ui_text(rows[row], ui_body_bold_font(), COLOUR_TEXT_1, player_names[row]);
  lv_obj_align(names[row], LV_ALIGN_LEFT_MID, PLAYER_ROW_PAD + SQUARE + SQUARE_GAP, 0);
  values[row] = ui_text(rows[row], ui_body_bold_font(), COLOUR_TEXT_1, "");
  lv_obj_align(values[row], LV_ALIGN_RIGHT_MID, -PLAYER_ROW_PAD, 0);
}

static void add_hints(void) {
  lv_obj_t *bar = ui_hint_bar(card, LV_SIZE_CONTENT, 0);
  ui_key_hint(bar, "OK", "Start");
  ui_key_hint(bar, "Back", "Cancel");
  if (asks_difficulty) ui_key_hint(bar, "Left, Right", "Change");
}

static void place_card(void) {
  lv_obj_update_layout(card);
  lv_obj_center(card);
}

static void refresh(void) {
  for (int row = 0; row < GAME_PLAYERS_MOST; row++) {
    const int on = row == focused && cursor_shown();
    const lv_color_t text = lv_color_hex(on ? COLOUR_BG : COLOUR_TEXT_1);
    lv_obj_set_style_bg_color(rows[row], lv_color_hex(on ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
    lv_obj_set_style_text_color(names[row], text, 0);
    if (!values[row]) continue;
    lv_obj_set_style_text_color(values[row], text, 0);
    lv_label_set_text(values[row], ui_game_difficulty_name(shown.chosen.levels[row]));
  }
}

static int cursor_shown(void) {
  return !asks_difficulty || !two_pads || remote_moved;
}

static int takes_ok(void) {
  const int ready = lv_tick_elaps(opened_at) >= OK_GUARD_MS;
  if (!ready) opened_at = lv_tick_get();
  return ready;
}

static enum ui_players_answer answer_ok(void) {
  if (!asks_difficulty) shown.chosen.count = focused + 1;
  if (asks_difficulty || shown.chosen.count == 1) return UI_PLAYERS_START;
  ui_play_menu_sound("select");
  open_difficulty();
  return UI_PLAYERS_WAIT;
}

static enum ui_players_answer go_back(enum ui_key key) {
  if (!asks_difficulty || key != UI_KEY_BACK) return UI_PLAYERS_CANCEL;
  ui_play_menu_sound("back");
  open_choice();
  return UI_PLAYERS_WAIT;
}

static void move_focus(int step) {
  const int next = focused + step;
  if (next < 0 || next >= GAME_PLAYERS_MOST) return;
  focused = next;
  ui_play_menu_sound("focus");
}

static void change_level(int player, int step) {
  const int count = shown.free_play_offered ? GAME_DIFFICULTY_COUNT : GAME_DIFFICULTY_FREE_PLAY;
  const int level = ((int)shown.chosen.levels[player] + step + count) % count;
  shown.chosen.levels[player] = (enum game_difficulty)level;
  ui_play_menu_sound("focus");
}

static lv_obj_t *add_box(lv_obj_t *parent) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  return box;
}

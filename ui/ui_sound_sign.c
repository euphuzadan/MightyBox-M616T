#include <string.h>
#include "fonts.h"
#include "ui_internal.h"

#define SIGN_Y ui_px(36)
#define SIGN_HEIGHT ui_px(56)
#define SIGN_PAD_LEFT ui_px(20)
#define SIGN_PAD_RIGHT ui_px(24)
#define SIGN_GLYPH_SIZE ui_px(28)
#define SIGN_TEXT_SIZE ui_px(20)
#define SIGN_WORDS_GAP ui_px(12)
#define SIGN_HINT_GAP ui_px(26)
#define SIGN_CHIP_GAP ui_px(9)
#define SIGN_HEADER_GAP ui_px(24)
#define VOICE_HINT "Say \xe2\x80\x9cunmute\xe2\x80\x9d"
#define WEB_APP_HINT "Press Mute in the web app"

struct sign_view {
  lv_obj_t *box;
  lv_obj_t *words;
  lv_obj_t *hints[UI_SOUND_HINT_COUNT];
  enum ui_sound_sign_look look;
};

static struct sign_view build_sign(lv_obj_t *parent);
static lv_obj_t *build_row(lv_obj_t *parent, int gap);
static void show_look(struct sign_view *view, enum ui_sound_sign_look look,
  const struct ui_box_sound *sound);
static void set_hidden(lv_obj_t *object, int hidden);
static void place_live_sign(int ad_pill_bottom);
static void show_menu_sign(const struct ui_box_sound *sound);
static void measure_menu_sign(const struct ui_box_sound *sound);
static void place_at(lv_obj_t *box, int x, int y);

static struct sign_view live_sign;
static struct sign_view menu_sign;
static struct ui_sound_sign sign;
static struct ui_sound_sign_width menu_width;

void ui_sound_sign_create_live(lv_obj_t *screen) {
  live_sign = build_sign(screen);
}

void ui_sound_sign_create_menu(lv_obj_t *menu) {
  menu_sign = build_sign(menu);
}

void ui_sound_sign_show(const struct ui_box_sound *sound, enum ui_sound_sign_place place,
  int ad_pill_bottom) {
  const enum ui_sound_sign_look look = ui_sound_sign_step(&sign, sound, place, lv_tick_get());
  const int in_menu = place == UI_SOUND_SIGN_MENU;
  show_look(&live_sign, in_menu ? UI_SOUND_SIGN_HIDDEN : look, sound);
  if (!in_menu || look == UI_SOUND_SIGN_HIDDEN) show_look(&menu_sign, UI_SOUND_SIGN_HIDDEN, sound);
  else show_menu_sign(sound);
  if (!in_menu && look != UI_SOUND_SIGN_HIDDEN) place_live_sign(ad_pill_bottom);
}

int ui_sound_sign_bottom(void) {
  return SIGN_Y + SIGN_HEIGHT;
}

int ui_sound_sign_live_area(lv_area_t *area) {
  return ui_object_area(live_sign.box, area);
}

static struct sign_view build_sign(lv_obj_t *parent) {
  static lv_font_t *font;
  if (!font) font = lv_tiny_ttf_create_data(figtree_medium, figtree_medium_size, SIGN_TEXT_SIZE);
  struct sign_view view = {.look = UI_SOUND_SIGN_HIDDEN};
  view.box = ui_card(parent, LV_SIZE_CONTENT, SIGN_HEIGHT);
  lv_obj_set_style_radius(view.box, SIGN_HEIGHT / 2, 0);
  lv_obj_set_style_pad_all(view.box, 0, 0);
  lv_obj_set_flex_flow(view.box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(view.box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
    LV_FLEX_ALIGN_CENTER);
  ui_glyph_set(ui_glyph_create(view.box, SIGN_GLYPH_SIZE), UI_GLYPH_SOUND_OFF, 0);
  view.words = ui_text(view.box, font, COLOUR_TEXT_1, "");
  lv_obj_set_style_margin_left(view.words, SIGN_WORDS_GAP, 0);
  for (int hint = 0; hint < UI_SOUND_HINT_COUNT; hint++) {
    lv_obj_t *row = build_row(view.box, SIGN_CHIP_GAP);
    lv_obj_set_style_margin_left(row, SIGN_HINT_GAP, 0);
    const int by_voice = hint == UI_SOUND_HINT_VOICE;
    if (by_voice) ui_glyph_chip(row, UI_GLYPH_MIC);
    ui_text(row, ui_fonts.meta, COLOUR_TEXT_2, by_voice ? VOICE_HINT : WEB_APP_HINT);
    view.hints[hint] = row;
  }
  lv_obj_add_flag(view.box, LV_OBJ_FLAG_HIDDEN);
  return view;
}

static lv_obj_t *build_row(lv_obj_t *parent, int gap) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, gap, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  return row;
}

static void show_look(struct sign_view *view, enum ui_sound_sign_look look,
  const struct ui_box_sound *sound) {
  const int whole = look == UI_SOUND_SIGN_WHOLE;
  if (look != view->look) {
    view->look = look;
    lv_obj_set_width(view->box, whole ? LV_SIZE_CONTENT : SIGN_HEIGHT);
    lv_obj_set_style_pad_left(view->box, whole ? SIGN_PAD_LEFT : 0, 0);
    lv_obj_set_style_pad_right(view->box, whole ? SIGN_PAD_RIGHT : 0, 0);
  }
  set_hidden(view->box, look == UI_SOUND_SIGN_HIDDEN);
  if (look == UI_SOUND_SIGN_HIDDEN) return;
  const char *words = ui_sound_sign_words(sound);
  if (strcmp(lv_label_get_text(view->words), words)) lv_label_set_text(view->words, words);
  set_hidden(view->words, !whole);
  for (int hint = 0; hint < UI_SOUND_HINT_COUNT; hint++) {
    set_hidden(view->hints[hint], !whole || hint != (int)sound->hint);
  }
}

static void set_hidden(lv_obj_t *object, int hidden) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) == (hidden != 0)) return;
  lv_obj_set_flag(object, LV_OBJ_FLAG_HIDDEN, hidden != 0);
}

static void place_live_sign(int ad_pill_bottom) {
  const int y = ad_pill_bottom ? ad_pill_bottom + ui_px(12) : SIGN_Y;
  lv_obj_update_layout(live_sign.box);
  const int width = lv_obj_get_width(live_sign.box);
  const int on_left = ui_pip_side(0) > 0;
  place_at(live_sign.box, on_left ? SCREEN_PAD : SCREEN_WIDTH - SCREEN_PAD - width, y);
}

static void show_menu_sign(const struct ui_box_sound *sound) {
  lv_area_t title;
  lv_area_t status;
  if (!ui_sound_sign_width_known(&menu_width, sound)) measure_menu_sign(sound);
  ui_header_status_area(&status);
  lv_obj_get_coords(ui_menu_title_shown(), &title);
  const int first = title.x2 + SIGN_HEADER_GAP;
  const int room = status.x1 - SIGN_HEADER_GAP - first;
  show_look(&menu_sign, ui_sound_sign_look_in(&menu_width, room), sound);
  lv_obj_update_layout(menu_sign.box);
  const int width = lv_obj_get_width(menu_sign.box);
  const int centred = (SCREEN_WIDTH - width) / 2;
  const int clear = centred >= first && centred + width <= first + room;
  place_at(menu_sign.box, clear ? centred : first + (room - width) / 2, SIGN_Y);
}

static void measure_menu_sign(const struct ui_box_sound *sound) {
  show_look(&menu_sign, UI_SOUND_SIGN_WHOLE, sound);
  lv_obj_update_layout(menu_sign.box);
  ui_sound_sign_note_width(&menu_width, sound, lv_obj_get_width(menu_sign.box));
}

static void place_at(lv_obj_t *box, int x, int y) {
  if (lv_obj_get_style_x(box, 0) == x && lv_obj_get_style_y(box, 0) == y) return;
  lv_obj_set_pos(box, x, y);
}

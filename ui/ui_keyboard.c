#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "ui_title_text.h"

#define COLUMNS 11
#define CHARACTER_ROWS 4
#define ACTION_COUNT 6
#define KEY_GAP ui_px(8)
#define KEY_HEIGHT ui_px(56)
#define FIELD_HEIGHT ui_px(64)
#define FIELD_PAD ui_px(20)
#define CURSOR_ROOM ui_px(8)
#define FIELD_TEXT_WIDTH (view->span - 2 * FIELD_PAD - CURSOR_ROOM)
#define HINT_Y (FIELD_HEIGHT + ui_px(10))
#define GRID_Y (FIELD_HEIGHT + ui_px(46))
#define TEXT_LIMIT 64
#define REVEAL_LAST_MS 1500
#define MASK_DOT "\xe2\x80\xa2"
#define KEYBOARD_VIEWS 4
#define NARROW_KEY ui_px(64)
#define VOICE_GAP ui_px(12)
#define VOICE_GLYPH ui_px(26)
#define VOICE_BAR_WIDTH ui_px(160)
#define VOICE_BAR_HEIGHT ui_px(8)

enum layout { LAYOUT_LETTERS, LAYOUT_SYMBOLS };
enum shift { SHIFT_OFF, SHIFT_ONCE, SHIFT_LOCKED };
enum action {
  ACTION_SHIFT, ACTION_LAYOUT, ACTION_SPACE, ACTION_DELETE, ACTION_REVEAL, ACTION_DONE
};

static const char *const letter_rows[CHARACTER_ROWS] = {
  "1234567890-", "abcdefghijk", "lmnopqrstuv", "wxyz._@!?#&",
};
static const char *const symbol_rows[CHARACTER_ROWS] = {
  "1234567890-", "!@#$%^&*()_", "=+[]{}\\|;:'", "\",.<>/?`~",
};
static const int secret_spans[ACTION_COUNT] = {1, 1, 3, 2, 2, 2};
static const int plain_spans[ACTION_COUNT] = {1, 1, 3, 3, 0, 3};

struct keyboard_view {
  lv_obj_t *root;
  lv_obj_t *field_label;
  lv_obj_t *cursor;
  lv_obj_t *hint_label;
  lv_obj_t *voice_row;
  lv_obj_t *voice_glyph;
  lv_obj_t *voice_spinner;
  lv_obj_t *voice_label;
  lv_obj_t *voice_bar;
  lv_obj_t *character_keys[CHARACTER_ROWS][COLUMNS];
  lv_obj_t *action_keys[ACTION_COUNT];
  int span;
};

static struct keyboard_view views[KEYBOARD_VIEWS];
static int view_count;
static struct keyboard_view *view = &views[0];
static unsigned session;
static int focus_shown = 1;
static lv_timer_t *reveal_timer;
static char text[TEXT_LIMIT];
static char done_text[UI_TEXT];
static int length;
static int minimum_length;
static int maximum_length;
static int secret;
static int unicode;
static int revealed;
static int reveal_last;
static enum layout layout;
static enum shift shift;
static int focus_row;
static int focus_column;
static int focus_action;

static lv_obj_t *build_key(lv_obj_t *parent, int x, int y, int width);
static void build_field(lv_obj_t *parent);
static void build_voice_row(lv_obj_t *field);
static lv_obj_t *build_level_bar(lv_obj_t *parent);
static void show_voice(enum ui_keyboard_voice state, int level);
static void show_object(lv_obj_t *object, int visible);
static void move(enum ui_key key);
static void move_vertically(int delta);
static enum ui_keyboard_result press(void);
static void press_action(enum action action);
static enum ui_keyboard_result finish(void);
static void type_character(char character);
static void delete_character(void);
static int characters(void);
static void keep_unicode(const char *value);
static void keep_ascii(const char *value);
static void hide_last(lv_timer_t *timer);
static void cancel_reveal_timer(void);
static void set_hint(const char *message);
static void refresh(void);
static void refresh_field(void);
static void refresh_keys(void);
static void style_key(lv_obj_t *key, int focused, uint32_t text_colour);
static const char *row_characters(int row);
static int row_length(int row);
static char shown_character(char character);
static int action_start(int action);
static int action_span(int action);
static int action_shown(int action);
static int next_shown_action(int delta);
static void place_action_keys(void);
static int key_left(int column);
static int keys_width(int column, int span);
static int action_at(int column);
static int action_middle(int action);

lv_obj_t *ui_voice_input_hint(lv_obj_t *bar) {
  return ui_glyph_hint(bar, UI_GLYPH_MIC, UI_GLYPH_NONE, "Voice input");
}

lv_obj_t *ui_keyboard_create(lv_obj_t *parent) {
  return ui_keyboard_create_sized(parent, ROW_SPAN);
}

lv_obj_t *ui_keyboard_create_sized(lv_obj_t *parent, int width) {
  struct keyboard_view *shown = view;
  view = &views[view_count < KEYBOARD_VIEWS ? view_count++ : KEYBOARD_VIEWS - 1];
  view->span = width;
  lv_obj_t *keyboard = lv_obj_create(parent);
  view->root = keyboard;
  lv_obj_remove_style_all(keyboard);
  lv_obj_add_flag(keyboard, UI_KEYBOARD_FLAG);
  lv_obj_set_size(keyboard, width, GRID_Y + (CHARACTER_ROWS + 1) * (KEY_HEIGHT + KEY_GAP));
  lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_SCROLLABLE);
  build_field(keyboard);
  view->hint_label = ui_text(keyboard, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_obj_set_pos(view->hint_label, ui_px(4), HINT_Y);
  for (int row = 0; row < CHARACTER_ROWS; row++) {
    for (int column = 0; column < COLUMNS; column++) {
      view->character_keys[row][column] = build_key(keyboard, key_left(column),
        GRID_Y + row * (KEY_HEIGHT + KEY_GAP), keys_width(column, 1));
    }
  }
  const lv_font_t *action_font = keys_width(0, 1) < NARROW_KEY ? ui_fonts.meta : ui_fonts.section;
  for (int action = 0; action < ACTION_COUNT; action++) {
    const int span = action_span(action);
    const int column = action_start(action);
    view->action_keys[action] = build_key(keyboard, key_left(column),
      GRID_Y + CHARACTER_ROWS * (KEY_HEIGHT + KEY_GAP), keys_width(column, span));
    lv_obj_set_style_text_font(lv_obj_get_child(view->action_keys[action], 0), action_font, 0);
  }
  if (view_count > 1) view = shown;
  return keyboard;
}

void ui_keyboard_show_in(lv_obj_t *keyboard) {
  for (int i = 0; i < view_count; i++) if (views[i].root == keyboard) view = &views[i];
  refresh_keys();
}

void ui_keyboard_open(const char *done_label, int min_length, int max_length, int is_secret) {
  ui_keyboard_wipe();
  ui_keyboard_resume(done_label, min_length, max_length, is_secret);
}

void ui_keyboard_resume(const char *done_label, int min_length, int max_length, int is_secret) {
  session++;
  snprintf(done_text, sizeof done_text, "%s", done_label);
  minimum_length = min_length;
  maximum_length = max_length < TEXT_LIMIT - 1 ? max_length : TEXT_LIMIT - 1;
  secret = is_secret;
  unicode = 0;
  revealed = 0;
  layout = LAYOUT_LETTERS;
  shift = SHIFT_OFF;
  focus_row = 1;
  focus_column = 0;
  focus_action = -1;
  set_hint("");
  refresh();
}

enum ui_keyboard_result ui_keyboard_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) return UI_KEYBOARD_CANCELLED;
  if (key >= UI_KEY_DIGIT_0 && key <= UI_KEY_DIGIT_9) {
    type_character((char)('0' + key - UI_KEY_DIGIT_0));
  }
  if (key == UI_KEY_CLEAR) delete_character();
  if (key == UI_KEY_UP || key == UI_KEY_DOWN || key == UI_KEY_LEFT || key == UI_KEY_RIGHT) {
    move(key);
  }
  const enum ui_keyboard_result result = key == UI_KEY_OK ? press() : UI_KEYBOARD_EDITING;
  refresh();
  return result;
}

const char *ui_keyboard_text(void) {
  return text;
}

const char *ui_keyboard_focused_label(void) {
  lv_obj_t *key = focus_action >= 0 ? view->action_keys[focus_action]
    : view->character_keys[focus_row][focus_column];
  return lv_label_get_text(lv_obj_get_child(key, 0));
}

void ui_keyboard_wipe(void) {
  cancel_reveal_timer();
  memset(text, 0, sizeof text);
  length = 0;
  reveal_last = 0;
  if (view->field_label) refresh_field();
}

void ui_keyboard_voice(enum ui_keyboard_voice state, int level) {
  if (state != UI_KEYBOARD_VOICE_OFF) set_hint("");
  show_voice(state, level);
}

void ui_keyboard_voice_note(const char *note) {
  show_voice(UI_KEYBOARD_VOICE_OFF, 0);
  set_hint(note);
}

void ui_keyboard_set_text(const char *value) {
  show_voice(UI_KEYBOARD_VOICE_OFF, 0);
  cancel_reveal_timer();
  memset(text, 0, sizeof text);
  length = 0;
  reveal_last = 0;
  if (unicode) keep_unicode(value);
  else keep_ascii(value);
  set_hint("");
  refresh();
}

void ui_keyboard_allow_unicode(void) {
  unicode = 1;
}

void ui_keyboard_add_words(const char *words) {
  char joined[TEXT_LIMIT * 2];
  const int gap = length > 0 && text[length - 1] != ' ';
  snprintf(joined, sizeof joined, "%s%s%s", text, gap ? " " : "", words);
  ui_keyboard_set_text(joined);
  memset(joined, 0, sizeof joined);
}

void ui_keyboard_focus_done(void) {
  focus_action = ACTION_DONE;
  refresh();
}

void ui_keyboard_describe(struct ui_text_field *field) {
  field->session = session;
  field->max_length = maximum_length;
  snprintf(field->done, sizeof field->done, "%s", done_text);
  snprintf(field->text, sizeof field->text, "%s", text);
}

void ui_keyboard_show_focus(int shown) {
  if (focus_shown == shown) return;
  focus_shown = shown;
  refresh_keys();
}

int ui_keyboard_secret(void) {
  return secret;
}

static int key_left(int column) {
  return column * (view->span + KEY_GAP) / COLUMNS;
}

static int keys_width(int column, int span) {
  return key_left(column + span) - KEY_GAP - key_left(column);
}

static lv_obj_t *build_key(lv_obj_t *parent, int x, int y, int width) {
  lv_obj_t *key = lv_obj_create(parent);
  lv_obj_remove_style_all(key);
  lv_obj_set_pos(key, x, y);
  lv_obj_set_size(key, width, KEY_HEIGHT);
  lv_obj_set_style_radius(key, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(key, LV_OPA_COVER, 0);
  lv_obj_remove_flag(key, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *label = ui_text(key, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_obj_center(label);
  return key;
}

static void build_field(lv_obj_t *parent) {
  lv_obj_t *field = lv_obj_create(parent);
  lv_obj_remove_style_all(field);
  lv_obj_set_size(field, view->span, FIELD_HEIGHT);
  lv_obj_set_style_bg_color(field, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(field, ROW_RADIUS, 0);
  lv_obj_set_style_border_color(field, lv_color_hex(COLOUR_HAIRLINE), 0);
  lv_obj_set_style_border_width(field, ui_px(1), 0);
  lv_obj_set_style_pad_hor(field, FIELD_PAD, 0);
  lv_obj_remove_flag(field, LV_OBJ_FLAG_SCROLLABLE);
  view->field_label = ui_text(field, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_obj_align(view->field_label, LV_ALIGN_LEFT_MID, 0, 0);
  view->cursor = lv_obj_create(field);
  lv_obj_remove_style_all(view->cursor);
  lv_obj_set_size(view->cursor, ui_px(3), ui_px(30));
  lv_obj_set_style_bg_color(view->cursor, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_bg_opa(view->cursor, LV_OPA_COVER, 0);
  build_voice_row(field);
}

static void build_voice_row(lv_obj_t *field) {
  lv_obj_t *row = lv_obj_create(field);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_PCT(100));
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, VOICE_GAP, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(row, LV_ALIGN_LEFT_MID, 0, 0);
  view->voice_glyph = ui_glyph_create(row, VOICE_GLYPH);
  lv_obj_set_style_text_color(view->voice_glyph, lv_color_hex(COLOUR_PRIMARY), 0);
  ui_glyph_set(view->voice_glyph, UI_GLYPH_MIC, 0);
  view->voice_spinner = ui_spinner(row);
  view->voice_label = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
  view->voice_bar = build_level_bar(row);
  view->voice_row = row;
  lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *build_level_bar(lv_obj_t *parent) {
  lv_obj_t *bar = lv_bar_create(parent);
  lv_obj_set_size(bar, VOICE_BAR_WIDTH, VOICE_BAR_HEIGHT);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  return bar;
}

static void show_voice(enum ui_keyboard_voice state, int level) {
  if (!view->voice_row) return;
  const int listening = state == UI_KEYBOARD_VOICE_LISTENING;
  const int working = state == UI_KEYBOARD_VOICE_WORKING;
  show_object(view->voice_row, listening || working);
  show_object(view->field_label, !listening && !working);
  show_object(view->cursor, !listening && !working);
  show_object(view->voice_glyph, listening);
  show_object(view->voice_bar, listening);
  show_object(view->voice_label, listening);
  ui_spinner_show(view->voice_spinner, working);
  lv_label_set_text(view->voice_label, "Speak now");
  lv_bar_set_value(view->voice_bar, level < 0 ? 0 : level > 100 ? 100 : level, LV_ANIM_OFF);
}

static void show_object(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static void move(enum ui_key key) {
  if (key == UI_KEY_UP || key == UI_KEY_DOWN) {
    move_vertically(key == UI_KEY_DOWN ? 1 : -1);
    return;
  }
  const int delta = key == UI_KEY_RIGHT ? 1 : -1;
  if (focus_action >= 0) {
    focus_action = next_shown_action(delta);
    return;
  }
  const int count = row_length(focus_row);
  focus_column = (focus_column + delta + count) % count;
}

static void move_vertically(int delta) {
  const int leaves_grid = delta > 0 ? focus_row == CHARACTER_ROWS - 1 : focus_row == 0;
  if (focus_action >= 0) {
    focus_row = delta > 0 ? 0 : CHARACTER_ROWS - 1;
    focus_column = action_middle(focus_action);
    focus_action = -1;
  } else if (leaves_grid) {
    focus_action = action_at(focus_column);
    return;
  } else {
    focus_row += delta;
  }
  if (focus_column >= row_length(focus_row)) focus_column = row_length(focus_row) - 1;
}

static enum ui_keyboard_result press(void) {
  if (focus_action == ACTION_DONE) return finish();
  if (focus_action >= 0) {
    press_action((enum action)focus_action);
    return UI_KEYBOARD_EDITING;
  }
  const char character = shown_character(row_characters(focus_row)[focus_column]);
  type_character(character);
  if (shift == SHIFT_ONCE && isalpha((unsigned char)character)) shift = SHIFT_OFF;
  return UI_KEYBOARD_EDITING;
}

static void press_action(enum action action) {
  if (action == ACTION_SHIFT && layout == LAYOUT_LETTERS) shift = (enum shift)((shift + 1) % 3);
  if (action == ACTION_LAYOUT) layout = layout == LAYOUT_LETTERS ? LAYOUT_SYMBOLS : LAYOUT_LETTERS;
  if (action == ACTION_SPACE) type_character(' ');
  if (action == ACTION_DELETE) delete_character();
  if (action == ACTION_REVEAL) revealed = !revealed;
}

static enum ui_keyboard_result finish(void) {
  if (characters() >= minimum_length) return UI_KEYBOARD_DONE;
  char message[UI_TEXT];
  snprintf(message, sizeof message, "Use at least %d character%s", minimum_length,
    minimum_length == 1 ? "" : "s");
  set_hint(message);
  return UI_KEYBOARD_EDITING;
}

static void type_character(char character) {
  if (characters() >= maximum_length || length >= TEXT_LIMIT - 1) {
    char message[UI_TEXT];
    snprintf(message, sizeof message, "Use no more than %d characters", maximum_length);
    set_hint(message);
    return;
  }
  text[length++] = character;
  text[length] = 0;
  set_hint("");
  cancel_reveal_timer();
  reveal_last = 1;
  reveal_timer = lv_timer_create(hide_last, REVEAL_LAST_MS, NULL);
  lv_timer_set_repeat_count(reveal_timer, 1);
}

static void delete_character(void) {
  if (length == 0) return;
  while (unicode && length > 1 && (text[length - 1] & 0xc0) == 0x80) text[--length] = 0;
  text[--length] = 0;
  cancel_reveal_timer();
  reveal_last = 0;
  set_hint("");
}

static void hide_last(lv_timer_t *timer) {
  (void)timer;
  reveal_timer = NULL;
  reveal_last = 0;
  refresh_field();
}

static void cancel_reveal_timer(void) {
  if (reveal_timer) lv_timer_delete(reveal_timer);
  reveal_timer = NULL;
}

static void set_hint(const char *message) {
  lv_label_set_text(view->hint_label, message);
}

static void refresh(void) {
  refresh_field();
  refresh_keys();
}

static void refresh_field(void) {
  char shown[TEXT_LIMIT * 3];
  size_t used = 0;
  const int masked = secret && !revealed;
  for (int i = 0; i < length; i++) {
    const int visible = !masked || (reveal_last && i == length - 1);
    if (visible) shown[used++] = text[i];
    else used += (size_t)snprintf(shown + used, sizeof shown - used, MASK_DOT);
  }
  shown[used] = 0;
  lv_label_set_text(view->field_label, shown);
  memset(shown, 0, sizeof shown);
  lv_obj_update_layout(view->field_label);
  const int overflowing = lv_obj_get_width(view->field_label) > FIELD_TEXT_WIDTH;
  lv_obj_align(view->field_label, overflowing ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID,
    overflowing ? -CURSOR_ROOM : 0, 0);
  lv_obj_align_to(view->cursor, view->field_label, LV_ALIGN_OUT_RIGHT_MID,
    length ? ui_px(2) : ui_px(-2), 0);
}

static void refresh_keys(void) {
  for (int row = 0; row < CHARACTER_ROWS; row++) {
    const int count = row_length(row);
    for (int column = 0; column < COLUMNS; column++) {
      lv_obj_t *key = view->character_keys[row][column];
      if (column >= count) {
        lv_obj_add_flag(key, LV_OBJ_FLAG_HIDDEN);
        continue;
      }
      lv_obj_remove_flag(key, LV_OBJ_FLAG_HIDDEN);
      const char label[2] = {shown_character(row_characters(row)[column]), 0};
      lv_label_set_text(lv_obj_get_child(key, 0), label);
      const int focused = focus_action < 0 && row == focus_row && column == focus_column;
      style_key(key, focus_shown && focused, COLOUR_TEXT_1);
    }
  }
  place_action_keys();
  const int letters = layout == LAYOUT_LETTERS;
  const char *labels[ACTION_COUNT] = {
    shift == SHIFT_LOCKED ? "Caps" : "Shift", letters ? "#+=" : "abc", "Space", "Delete",
    revealed ? "Hide" : "Show", done_text,
  };
  for (int action = 0; action < ACTION_COUNT; action++) {
    lv_obj_t *key = view->action_keys[action];
    lv_label_set_text(lv_obj_get_child(key, 0), labels[action]);
    uint32_t colour = COLOUR_TEXT_1;
    if (action == ACTION_SHIFT && !letters) colour = COLOUR_TEXT_3;
    if (action == ACTION_SHIFT && letters && shift != SHIFT_OFF) colour = COLOUR_PRIMARY;
    if (action == ACTION_DONE) {
      colour = characters() >= minimum_length ? COLOUR_PRIMARY : COLOUR_TEXT_3;
    }
    if (action_shown(action)) lv_obj_remove_flag(key, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(key, LV_OBJ_FLAG_HIDDEN);
    style_key(key, focus_shown && action == focus_action, colour);
  }
}

static void style_key(lv_obj_t *key, int focused, uint32_t text_colour) {
  lv_obj_set_style_bg_color(key, lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(key, 0),
    lv_color_hex(focused ? COLOUR_ON_PRIMARY : text_colour), 0);
}

static const char *row_characters(int row) {
  return layout == LAYOUT_LETTERS ? letter_rows[row] : symbol_rows[row];
}

static int row_length(int row) {
  return (int)strlen(row_characters(row));
}

static char shown_character(char character) {
  const int upper = layout == LAYOUT_LETTERS && shift != SHIFT_OFF;
  return upper ? (char)toupper((unsigned char)character) : character;
}

static void place_action_keys(void) {
  for (int action = 0; action < ACTION_COUNT; action++) {
    if (!action_shown(action)) continue;
    const int column = action_start(action);
    lv_obj_set_x(view->action_keys[action], key_left(column));
    lv_obj_set_width(view->action_keys[action], keys_width(column, action_span(action)));
  }
}

static int action_span(int action) {
  return secret ? secret_spans[action] : plain_spans[action];
}

static int action_shown(int action) {
  return action_span(action) > 0;
}

static int next_shown_action(int delta) {
  int next = focus_action;
  do next = ui_wrap_row(next, ACTION_COUNT, delta);
  while (!action_shown(next));
  return next;
}

static int action_start(int action) {
  int start = 0;
  for (int i = 0; i < action; i++) start += action_span(i);
  return start;
}

static int action_at(int column) {
  for (int action = ACTION_COUNT - 1; action >= 0; action--) {
    if (action_shown(action) && column >= action_start(action)) return action;
  }
  return 0;
}

static int action_middle(int action) {
  return action_start(action) + (action_span(action) - 1) / 2;
}

static int characters(void) {
  return unicode ? ui_utf8_characters(text) : length;
}

static void keep_unicode(const char *value) {
  int count = 0;
  for (const char *at = value; *at && count < maximum_length;) {
    uint32_t point;
    const int size = ui_utf8_sequence(at, &point);
    if (!size) {
      at++;
      continue;
    }
    if (ui_utf8_printable(point)) {
      if (length + size >= TEXT_LIMIT) break;
      memcpy(text + length, at, (size_t)size);
      length += size;
      count++;
    }
    at += size;
  }
}

static void keep_ascii(const char *value) {
  const unsigned char *at = (const unsigned char *)value;
  for (; *at && length < maximum_length; at++) {
    if (*at >= 0x20 && *at < 0x7f) text[length++] = (char)*at;
  }
}

#include <stdio.h>
#include <string.h>
#include "ui_remote_buttons.h"
#include "ui_settings_rows.h"

#define PLACE_PAGE_ROWS 6
#define CHANNEL_LIMIT 200
#define NOT_FOUND -1

struct button {
  enum ui_key key;
  const char *name;
};

static const struct button buttons[UI_BUTTON_COUNT] = {
  [UI_BUTTON_NETFLIX] = {UI_KEY_NETFLIX, "Netflix button"},
  [UI_BUTTON_APPS] = {UI_KEY_APPS, "Apps button"},
  [UI_BUTTON_EXTRA + 0] = {UI_KEY_EXTRA_1, "Extra button 1"},
  [UI_BUTTON_EXTRA + 1] = {UI_KEY_EXTRA_2, "Extra button 2"},
  [UI_BUTTON_EXTRA + 2] = {UI_KEY_EXTRA_3, "Extra button 3"},
  [UI_BUTTON_EXTRA + 3] = {UI_KEY_EXTRA_4, "Extra button 4"},
  [UI_BUTTON_EXTRA + 4] = {UI_KEY_EXTRA_5, "Extra button 5"},
  [UI_BUTTON_EXTRA + 5] = {UI_KEY_EXTRA_6, "Extra button 6"},
  [UI_BUTTON_EXTRA + 6] = {UI_KEY_EXTRA_7, "Extra button 7"},
  [UI_BUTTON_EXTRA + 7] = {UI_KEY_EXTRA_8, "Extra button 8"},
};
static const char *const key_jobs[UI_KEY_COUNT] = {
  [UI_KEY_UP] = "moves up", [UI_KEY_DOWN] = "moves down", [UI_KEY_LEFT] = "moves left",
  [UI_KEY_RIGHT] = "moves right", [UI_KEY_OK] = "selects",
  [UI_KEY_VOLUME_UP] = "changes the volume", [UI_KEY_VOLUME_DOWN] = "changes the volume",
  [UI_KEY_MUTE] = "mutes the sound", [UI_KEY_MENU] = "opens the menu",
  [UI_KEY_GUIDE] = "opens the Guide", [UI_KEY_INFO] = "shows programme details",
  [UI_KEY_CHANNEL_UP] = "changes the channel", [UI_KEY_CHANNEL_DOWN] = "changes the channel",
  [UI_KEY_PLAY_PAUSE] = "plays and pauses", [UI_KEY_STOP] = "stops playback",
  [UI_KEY_REWIND] = "rewinds", [UI_KEY_FAST_FORWARD] = "fast forwards",
  [UI_KEY_RECORD] = "records", [UI_KEY_BLUE] = "opens Help", [UI_KEY_CLEAR] = "clears a number",
  [UI_KEY_POWER] = "turns the box on and off", [UI_KEY_MIC] = "starts voice search",
  [UI_KEY_NUMBER_MODE] = "turns on the number buttons",
  [UI_KEY_TEXT] = "turns subtitles on and off",
};
static const char *const remove_titles[] = {"Cancel", "Remove"};
#define REMOVE_ROWS ((int)(sizeof remove_titles / sizeof remove_titles[0]))
static const char *const place_titles[UI_BUTTON_PLACE_COUNT] = {
  [UI_BUTTON_NOTHING] = "Nothing", [UI_BUTTON_LIVE_TV] = "Live TV", [UI_BUTTON_GUIDE] = "Guide",
  [UI_BUTTON_RECORDINGS] = "Recordings", [UI_BUTTON_RADIO] = "Radio", [UI_BUTTON_GAMES] = "Games",
  [UI_BUTTON_SEARCH] = "Search", [UI_BUTTON_CHANNEL] = "A favourite channel",
};
static const enum ui_place opens[UI_BUTTON_PLACE_COUNT] = {
  [UI_BUTTON_LIVE_TV] = UI_PLACE_LIVE_TV, [UI_BUTTON_GUIDE] = UI_PLACE_GUIDE,
  [UI_BUTTON_RECORDINGS] = UI_PLACE_RECORDINGS, [UI_BUTTON_RADIO] = UI_PLACE_RADIO,
  [UI_BUTTON_GAMES] = UI_PLACE_GAMES,
};
static const char buttons_note[] =
  "Press one of these buttons at any time to open the place you choose.";
static const char remove_lead[] = "The button then does nothing on this box.";
static const char games_hidden_text[] =
  "Games are hidden from the menu. To show them, go to Settings › Games";
static const char radio_hidden_text[] = "Radio is hidden from the menu. To show it, go to "
  "Settings › Channels › Radio";
static const char no_stations_text[] = "No radio stations";

static struct ui_button_choice choices[UI_BUTTON_COUNT] = {
  [UI_BUTTON_NETFLIX] = {.place = UI_BUTTON_GUIDE},
  [UI_BUTTON_APPS] = {.place = UI_BUTTON_RECORDINGS},
};
static int learnt[UI_BUTTON_COUNT] = {[UI_BUTTON_NETFLIX] = 1, [UI_BUTTON_APPS] = 1};
static int open_button;
static lv_obj_t *button_list;
static lv_obj_t *button_note;
static lv_obj_t *remove_rows[REMOVE_ROWS];
static lv_obj_t *button_rows[UI_BUTTON_COUNT];
static lv_obj_t *place_list;
static lv_obj_t *place_rows[UI_BUTTON_PLACE_COUNT];
static lv_obj_t *channel_list;
static lv_obj_t *channel_note;

static int button_of(enum ui_key key);
static int button_at_row(int row);
static const char *article(int button);
static const char *key_job(enum ui_key key);
static void refresh_buttons(int focus);
static int open_choice(const struct ui_button_choice *choice);
static const char *blocked_reason(enum ui_button_place place);
static void explain_unset(int button);
static const char *place_value(enum ui_button_place place);
static const char *choice_summary(const struct ui_button_choice *choice);
static int offered_channels(int *indices);
static int channel_of(const char *uuid);
static void save(const struct ui_button_choice *choice);
static void refresh_places(int focus);
static void refresh_channels(int focus);
static void place_channel_note(int count);

int ui_remote_button_key(enum ui_key key) {
  return button_of(key) != NOT_FOUND;
}

void ui_remote_button_press(enum ui_key key) {
  const int button = button_of(key);
  if (button == NOT_FOUND) return;
  const struct ui_button_choice *choice = &choices[button];
  const char *reason = blocked_reason(choice->place);
  if (reason) ui_show_line_refusal(reason);
  else if (!open_choice(choice)) explain_unset(button);
}

void ui_set_button_choice(int button, const struct ui_button_choice *choice) {
  if (button < 0 || button >= UI_BUTTON_COUNT) return;
  choices[button] = *choice;
  ui_settings_refresh_buttons();
}

void ui_set_button_learnt(int button, int is_learnt) {
  if (button < UI_BUTTON_EXTRA || button >= UI_BUTTON_COUNT) return;
  learnt[button] = is_learnt != 0;
  ui_settings_refresh_buttons();
}

void ui_remote_buttons_create(const struct ui_button_pages *pages) {
  button_list = ui_settings_list(pages->buttons, UI_BUTTON_PAGE_ROWS);
  for (int i = 0; i < UI_BUTTON_COUNT; i++) {
    button_rows[i] = ui_settings_row_create(button_list, buttons[i].name);
  }
  button_note = ui_settings_note_create(pages->buttons, UI_BUTTON_EXTRA);
  ui_set_wrapped_text(button_note, buttons_note);
  place_list = ui_settings_list(pages->places, PLACE_PAGE_ROWS);
  for (int i = 0; i < UI_BUTTON_PLACE_COUNT; i++) {
    place_rows[i] = ui_settings_choice_create(place_list, place_titles[i]);
  }
  channel_list = ui_settings_list(pages->channels, UI_BUTTON_CHANNEL_PAGE_ROWS);
  channel_note = ui_settings_note_create(pages->channels, UI_BUTTON_CHANNEL_PAGE_ROWS);
  lv_obj_t *question = ui_settings_question_create(pages->remove);
  ui_set_wrapped_text(question, remove_lead);
  lv_obj_t *remove_list = ui_settings_question_list(pages->remove, question);
  for (int i = 0; i < REMOVE_ROWS; i++) {
    remove_rows[i] = ui_settings_row_create(remove_list, remove_titles[i]);
  }
}

void ui_remote_buttons_refresh(const struct ui_button_focus *focus) {
  refresh_buttons(focus->button);
  for (int i = 0; i < REMOVE_ROWS; i++) ui_settings_row_focus(remove_rows[i], i == focus->remove);
  lv_obj_set_style_text_color(lv_obj_get_child(remove_rows[REMOVE_ROWS - 1], 0),
    lv_color_hex(focus->remove == REMOVE_ROWS - 1 ? COLOUR_ON_PRIMARY : COLOUR_RECORD), 0);
  refresh_places(focus->place);
  refresh_channels(focus->channel);
}

const char *ui_remote_buttons_summary(void) {
  static char text[UI_TEXT];
  int used = 0;
  for (int i = 0; i < UI_BUTTON_COUNT; i++) {
    used += learnt[i] && choices[i].place != UI_BUTTON_NOTHING;
  }
  if (!used) return "Off";
  snprintf(text, sizeof text, "%d in use", used);
  return text;
}

int ui_remote_button_rows(void) {
  return ui_remote_button_row_of(UI_BUTTON_COUNT);
}

int ui_remote_button_row_of(int button) {
  int row = 0;
  for (int i = 0; i < button; i++) row += learnt[i];
  return row;
}

int ui_remote_buttons_room(void) {
  return ui_remote_button_rows() < UI_BUTTON_COUNT;
}

int ui_remote_button_removable(int row) {
  return button_at_row(row) >= UI_BUTTON_EXTRA;
}

void ui_remote_button_open(int row) {
  const int button = button_at_row(row);
  if (button != NOT_FOUND) open_button = button;
}

void ui_remote_button_remove(void) {
  ui_settings_remove_button(open_button);
}

uint32_t ui_remote_button_colour(enum ui_key key) {
  if (key == UI_KEY_RED) return COLOUR_RECORD;
  if (key == UI_KEY_GREEN) return COLOUR_KEY_GREEN;
  return key == UI_KEY_YELLOW ? COLOUR_KEY_YELLOW : 0;
}

void ui_remote_button_in_use_text(enum ui_key key, char *out, size_t size) {
  const int button = button_of(key);
  if (button == NOT_FOUND) {
    snprintf(out, size, "That button already %s. Press a different button", key_job(key));
    return;
  }
  const struct ui_button_choice *choice = &choices[button];
  const int gone = choice->place == UI_BUTTON_CHANNEL && channel_of(choice->channel) == NOT_FOUND;
  if (choice->place == UI_BUTTON_NOTHING || gone) {
    snprintf(out, size, "That button is already %s%s. Press a different button", article(button),
      buttons[button].name);
    return;
  }
  snprintf(out, size, "That button already opens %s%s. Press a different button",
    choice->place == UI_BUTTON_GUIDE ? "the " : "", choice_summary(choice));
}

const char *ui_remote_button_title(void) {
  return buttons[open_button].name;
}

int ui_remote_button_place_row(void) {
  return choices[open_button].place;
}

enum ui_button_place_step ui_remote_button_choose_place(int row) {
  if (row == UI_BUTTON_CHANNEL) {
    return ui_remote_button_channel_count() ? UI_BUTTON_PLACE_CHANNELS : UI_BUTTON_PLACE_UNREADY;
  }
  save(&(struct ui_button_choice){.place = (enum ui_button_place)row});
  return UI_BUTTON_PLACE_SAVED;
}

int ui_remote_button_channel_count(void) {
  int indices[CHANNEL_LIMIT];
  return offered_channels(indices);
}

int ui_remote_button_channel_row(void) {
  int indices[CHANNEL_LIMIT];
  const int count = offered_channels(indices);
  const struct ui_button_choice *choice = &choices[open_button];
  for (int row = 0; row < count && choice->place == UI_BUTTON_CHANNEL; row++) {
    if (!strcmp(ui_channel_uuid_at(indices[row]), choice->channel)) return row;
  }
  return 0;
}

void ui_remote_button_choose_channel(int row) {
  int indices[CHANNEL_LIMIT];
  if (row < 0 || row >= offered_channels(indices)) return;
  struct ui_button_choice choice = {.place = UI_BUTTON_CHANNEL};
  snprintf(choice.channel, sizeof choice.channel, "%s", ui_channel_uuid_at(indices[row]));
  save(&choice);
}

lv_obj_t *ui_remote_buttons_list(void) {
  return button_list;
}

lv_obj_t *ui_remote_button_places_list(void) {
  return place_list;
}

lv_obj_t *ui_remote_button_channels_list(void) {
  return channel_list;
}

static int button_of(enum ui_key key) {
  for (int i = 0; i < UI_BUTTON_COUNT; i++) {
    if (buttons[i].key == key) return i;
  }
  return NOT_FOUND;
}

static int button_at_row(int row) {
  for (int i = 0; row >= 0 && i < UI_BUTTON_COUNT; i++) {
    if (learnt[i] && row-- == 0) return i;
  }
  return NOT_FOUND;
}

static const char *article(int button) {
  return button < UI_BUTTON_EXTRA ? "the " : "";
}

static const char *key_job(enum ui_key key) {
  if (key >= UI_KEY_DIGIT_0 && key <= UI_KEY_DIGIT_9) return "types a number";
  return key_jobs[key] ? key_jobs[key] : "has a use";
}

static int open_choice(const struct ui_button_choice *choice) {
  if (choice->place == UI_BUTTON_NOTHING) return 0;
  if (choice->place == UI_BUTTON_CHANNEL) {
    const int channel = channel_of(choice->channel);
    if (channel == NOT_FOUND) return 0;
    ui_close_overlays();
    return ui_watch_channel(ui_channel_number_at(channel));
  }
  if (choice->place == UI_BUTTON_SEARCH) {
    ui_close_overlays();
    ui_open_search();
    return 1;
  }
  if (choice->place == UI_BUTTON_LIVE_TV && ui_return_to_live()) return 1;
  ui_open_place(opens[choice->place]);
  return 1;
}

static const char *blocked_reason(enum ui_button_place place) {
  if (place == UI_BUTTON_GAMES && !ui_games_menu_shown()) return games_hidden_text;
  if (place != UI_BUTTON_RADIO) return NULL;
  if (!ui_radio_menu()) return radio_hidden_text;
  return ui_radio_station_count() ? NULL : no_stations_text;
}

static void explain_unset(int button) {
  char text[UI_LONG_TEXT];
  snprintf(text, sizeof text, "Set %s%s in Settings › Power and remote › Remote buttons",
    article(button), buttons[button].name);
  ui_show_line_refusal(text);
}

static const char *place_value(enum ui_button_place place) {
  if (place == UI_BUTTON_CHANNEL && !ui_remote_button_channel_count()) {
    return "Choose favourites first";
  }
  if (place == UI_BUTTON_RADIO && ui_radio_menu() && !ui_radio_station_count()) {
    return no_stations_text;
  }
  return blocked_reason(place) ? "Hidden from the menu" : "";
}

static const char *choice_summary(const struct ui_button_choice *choice) {
  const int channel = choice->place == UI_BUTTON_CHANNEL ? channel_of(choice->channel) : NOT_FOUND;
  return channel == NOT_FOUND ? place_titles[choice->place] : ui_channel_label(channel);
}

static int offered_channels(int *indices) {
  int order[CHANNEL_LIMIT];
  const int favourites = ui_favourite_order(order);
  int count = 0;
  for (int at = 0; at < favourites; at++) {
    const int offered = !ui_channel_radio_at(order[at]) && !ui_channel_hidden_at(order[at]);
    if (offered) indices[count++] = order[at];
  }
  return count;
}

static int channel_of(const char *uuid) {
  for (int i = 0; uuid[0] && i < ui_channel_total(); i++) {
    if (!strcmp(ui_channel_uuid_at(i), uuid)) return i;
  }
  return NOT_FOUND;
}

static void save(const struct ui_button_choice *choice) {
  choices[open_button] = *choice;
  ui_settings_save_button(open_button, choice);
}

static void refresh_buttons(int focus) {
  int row = 0;
  for (int i = 0; i < UI_BUTTON_COUNT; i++) {
    if (!learnt[i]) {
      lv_obj_add_flag(button_rows[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(button_rows[i], LV_OBJ_FLAG_HIDDEN);
    ui_settings_row_set_value(button_rows[i], choice_summary(&choices[i]));
    ui_settings_row_focus(button_rows[i], row == focus);
    if (row++ == focus) ui_scroll_row_into_view(button_list, button_rows[i]);
  }
  const int shown = row < UI_BUTTON_PAGE_ROWS ? row : UI_BUTTON_PAGE_ROWS;
  lv_obj_set_y(button_note, ui_settings_row_y(shown) + ui_px(8));
}

static void refresh_places(int focus) {
  for (int i = 0; i < UI_BUTTON_PLACE_COUNT; i++) {
    const char *value = place_value((enum ui_button_place)i);
    const int chosen = choices[open_button].place == (enum ui_button_place)i;
    ui_settings_row_set_value(place_rows[i], value);
    ui_settings_row_mark_chosen(place_rows[i], chosen);
    ui_settings_row_focus(place_rows[i], i == focus);
  }
  if (!ui_remote_button_channel_count()) {
    ui_settings_row_dim(place_rows[UI_BUTTON_CHANNEL], focus == UI_BUTTON_CHANNEL);
  }
  if (focus >= 0) ui_scroll_row_into_view(place_list, place_rows[focus]);
}

static void refresh_channels(int focus) {
  int indices[CHANNEL_LIMIT];
  const int count = offered_channels(indices);
  const struct ui_button_choice *choice = &choices[open_button];
  while ((int)lv_obj_get_child_count(channel_list) < count) {
    ui_settings_numbered_choice_create(channel_list);
  }
  for (int i = 0; i < (int)lv_obj_get_child_count(channel_list); i++) {
    lv_obj_t *row = lv_obj_get_child(channel_list, i);
    if (i >= count) {
      lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
    ui_settings_numbered_choice_set(row, ui_channel_number_at(indices[i]),
      ui_channel_label(indices[i]));
    ui_settings_row_mark_chosen(row, choice->place == UI_BUTTON_CHANNEL &&
      !strcmp(choice->channel, ui_channel_uuid_at(indices[i])));
    ui_settings_row_focus(row, i == focus);
  }
  place_channel_note(count);
  if (focus >= 0 && focus < count) {
    ui_scroll_row_into_view(channel_list, lv_obj_get_child(channel_list, focus));
  }
}

static void place_channel_note(int count) {
  char text[UI_LONG_TEXT];
  snprintf(text, sizeof text, "%s%s then opens this channel.",
    open_button < UI_BUTTON_EXTRA ? "The " : "", ui_remote_button_title());
  ui_set_wrapped_text(channel_note, text);
  const int shown = count < UI_BUTTON_CHANNEL_PAGE_ROWS ? count : UI_BUTTON_CHANNEL_PAGE_ROWS;
  lv_obj_set_y(channel_note, ui_settings_row_y(shown) + ui_px(8));
}

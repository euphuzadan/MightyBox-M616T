#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "own_stream_rules.h"
#include "ui_kids_art.h"
#include "ui_kids_settings.h"
#include "ui_settings_rows.h"

#define LEAD_RISE ui_px(34)
#define LIST_PAD ui_px(4)
#define LEAD_WIDTH ui_px(880)
#define TICK_SIZE ui_px(26)
#define TICK_ROOM ui_px(46)
#define THUMB_WIDTH ui_px(72)
#define THUMB_HEIGHT ui_px(40)
#define THUMB_CORNER ui_px(6)
#define THUMB_ROOM ui_px(90)
#define NUMBER_ROOM ui_px(52)
#define ROW_TICK 2
#define ROW_LEAD 3
#define SERIES_LIMIT 200
#define SHOW_ROWS 2
#define TIME_TEXT 16
#define NOON 720

enum bedtime_row { BEDTIME_ON, BEDTIME_WEEKDAYS, BEDTIME_WEEKENDS, BEDTIME_MORNING };

enum intro_row { INTRO_PLAYS, INTRO_MUSIC, INTRO_ROWS };

struct series {
  char title[UI_LONG_TEXT];
  int episodes;
};

enum lock_row { LOCK_OFF, LOCK_ON, LOCK_AND_OPEN, LOCK_ROWS };

static const char *const show_titles[SHOW_ROWS] = {
  "Show Kids in the menu", "Don't show Kids in the menu",
};
static const char *const lock_titles[LOCK_ROWS] = {
  "Off", "On", "On, and open Kids when the box turns on",
};
static const char *const bedtime_titles[UI_KIDS_BEDTIME_ROWS] = {
  "Stop the kids menu at bedtime", "Sunday to Thursday", "Friday and Saturday",
  "Open again in the morning",
};
static const char *const intro_titles[INTRO_ROWS] = {"Play the intro", "Play music"};
static const char *const buttons_titles[UI_KIDS_SEQUENCE_COUNT] = {
  "Menu 3 times", "Menu, Text, Menu, Text", "Menu, Text, Info, Menu, Text, Info", "Arrows only",
};
static const char buttons_note[] = "Press them on the kids screen, then type the PIN. On any "
  "remote you can also press Up, Up, Down, Down, Left, Right, Left, Right.";
static const char lock_note[] = "Leaving the kids menu then needs the Settings PIN. With On, the "
  "full menu stays until someone opens Kids again. Share with other devices pauses while the lock "
  "is on.";
static const char found_recordings_lead[] =
  "Children's series that you record are added until you change this list.";
static const char channels_lead[] =
  "A programme above the rating limit stays locked, also on a chosen channel.";
static const char recordings_lead[] =
  "New episodes of a chosen series are added. A new series is not added until you choose it.";
static const char games_lead[] = "Each game starts at the difficulty last played.";
static const char limit_note[] = "A programme above this stays locked, also on a chosen channel.";
static const char bedtime_note[] =
  "Programmes and games stop at bedtime. A message shows 10 minutes and 1 minute before.";
static const char bedtime_from_menu_note[] =
  "Programmes and games stop at bedtime. A message shows 10 minutes and 1 minute before. "
  "Bedtime works while Kids is open. For each night, choose “On, and open Kids when the "
  "box turns on”.";

static const char *const *limits;
static lv_obj_t *show_rows[SHOW_ROWS];
static lv_obj_t *lock_rows[LOCK_ROWS];
static lv_obj_t *buttons_rows[UI_KIDS_SEQUENCE_COUNT];
static lv_obj_t *leads[UI_KIDS_PAGES];
static lv_obj_t *limit_rows[UI_LIMIT_COUNT];
static lv_obj_t *bedtime_rows[UI_KIDS_BEDTIME_ROWS];
static lv_obj_t *bedtime_note_label;
static lv_obj_t *intro_rows[INTRO_ROWS];
static lv_obj_t *lists[UI_KIDS_PAGES];
static lv_obj_t *counts[UI_KIDS_PAGES];
static lv_obj_t *no_recordings;
static struct series series[SERIES_LIMIT];
static int series_count;
static struct ui_kids_rules wanted;
static uint32_t *thumb_pixels[UI_KIDS_BUILT_IN_GAMES];
static lv_image_dsc_t thumbs[UI_KIDS_BUILT_IN_GAMES];

static void build_pick_page(lv_obj_t *page, enum ui_kids_page which, const char *lead);
static lv_obj_t *pick_row(lv_obj_t *list, int index);
static void show_pick(lv_obj_t *row, const char *title, const char *value, int chosen);
static void colour_pick(lv_obj_t *row, int focused);
static void show_channels(int focus);
static void show_series(int focus);
static void show_games(int focus);
static void show_bedtime(int focus);
static void show_intro(int focus);
static void choose_intro(int row);
static void finish_list(enum ui_kids_page page, int count, int focus);
static void gather_series(void);
static void add_series(const char *title, int episodes);
static int compare_series(const void *a, const void *b);
static void add_thumb(lv_obj_t *row, int game);
static const char *game_id(int row);
static const char *game_name(int row);
static const char *chosen_text(int count);
static void choose_lock(int row);
static void save_with_lock(ui_pin_done_fn when_pin_chosen);
static void lock_after_pin(int passed);
static void bedtime_after_pin(int passed);
static int lock_row(void);
static int toggle_channel(int row);
static int toggle_series(int row);
static int toggle_game(int row);
static int save(void);
static void time_text(int minute, char *out, size_t size);
static void arrows(int minute, char *out, size_t size);

void ui_kids_settings_create(lv_obj_t *const *pages, const char *const *limit_titles) {
  limits = limit_titles;
  lv_obj_t *show = ui_settings_list(pages[UI_KIDS_PAGE_SHOW], SHOW_ROWS);
  for (int i = 0; i < SHOW_ROWS; i++) {
    show_rows[i] = ui_settings_choice_create(show, show_titles[i]);
  }
  lv_obj_t *lock = ui_settings_list(pages[UI_KIDS_PAGE_LOCK], LOCK_ROWS);
  for (int i = 0; i < LOCK_ROWS; i++) {
    lock_rows[i] = ui_settings_choice_create(lock, lock_titles[i]);
  }
  ui_set_wrapped_text(ui_settings_note_create(pages[UI_KIDS_PAGE_LOCK], LOCK_ROWS), lock_note);
  lv_obj_t *buttons = ui_settings_list(pages[UI_KIDS_PAGE_BUTTONS], UI_KIDS_SEQUENCE_COUNT);
  for (int i = 0; i < UI_KIDS_SEQUENCE_COUNT; i++) {
    buttons_rows[i] = ui_settings_choice_create(buttons, buttons_titles[i]);
  }
  ui_set_wrapped_text(ui_settings_note_create(pages[UI_KIDS_PAGE_BUTTONS], UI_KIDS_SEQUENCE_COUNT),
    buttons_note);
  build_pick_page(pages[UI_KIDS_PAGE_CHANNELS], UI_KIDS_PAGE_CHANNELS, channels_lead);
  build_pick_page(pages[UI_KIDS_PAGE_RECORDINGS], UI_KIDS_PAGE_RECORDINGS, recordings_lead);
  no_recordings = ui_empty_text_create(pages[UI_KIDS_PAGE_RECORDINGS]);
  ui_empty_text_set(no_recordings, "No recordings yet", "");
  lv_obj_set_pos(no_recordings, 0, ui_settings_row_y(1));
  build_pick_page(pages[UI_KIDS_PAGE_GAMES], UI_KIDS_PAGE_GAMES, games_lead);
  lv_obj_t *limit = ui_settings_list(pages[UI_KIDS_PAGE_LIMIT], UI_LIMIT_COUNT);
  for (int i = 0; i < UI_LIMIT_COUNT; i++) {
    limit_rows[i] = ui_settings_choice_create(limit, limits[i]);
  }
  ui_set_wrapped_text(ui_settings_note_create(pages[UI_KIDS_PAGE_LIMIT], UI_LIMIT_COUNT),
    limit_note);
  lv_obj_t *bedtime = ui_settings_list(pages[UI_KIDS_PAGE_BEDTIME], UI_KIDS_BEDTIME_ROWS);
  for (int i = 0; i < UI_KIDS_BEDTIME_ROWS; i++) {
    bedtime_rows[i] = ui_settings_row_create(bedtime, bedtime_titles[i]);
  }
  bedtime_note_label = ui_settings_note_create(pages[UI_KIDS_PAGE_BEDTIME], UI_KIDS_BEDTIME_ROWS);
  lv_obj_t *intro = ui_settings_list(pages[UI_KIDS_PAGE_INTRO], INTRO_ROWS);
  for (int i = 0; i < INTRO_ROWS; i++) {
    intro_rows[i] = ui_settings_row_create(intro, intro_titles[i]);
  }
}

void ui_kids_settings_refresh(enum ui_kids_page page, int row) {
  const struct ui_kids_rules *rules = ui_kids_saved_rules();
  for (int i = 0; page == UI_KIDS_PAGE_SHOW && i < SHOW_ROWS; i++) {
    ui_settings_row_mark_chosen(show_rows[i], i == (rules->opens == UI_KIDS_OFF));
    ui_settings_row_focus(show_rows[i], i == row);
  }
  for (int i = 0; page == UI_KIDS_PAGE_LOCK && i < LOCK_ROWS; i++) {
    ui_settings_row_mark_chosen(lock_rows[i], i == lock_row());
    ui_settings_row_focus(lock_rows[i], i == row);
  }
  for (int i = 0; page == UI_KIDS_PAGE_BUTTONS && i < UI_KIDS_SEQUENCE_COUNT; i++) {
    ui_settings_row_mark_chosen(buttons_rows[i], i == (int)rules->buttons);
    ui_settings_row_focus(buttons_rows[i], i == row);
  }
  for (int i = 0; page == UI_KIDS_PAGE_LIMIT && i < UI_LIMIT_COUNT; i++) {
    ui_settings_row_mark_chosen(limit_rows[i], i == (int)rules->limit);
    ui_settings_row_focus(limit_rows[i], i == row);
  }
  if (page == UI_KIDS_PAGE_CHANNELS) show_channels(row);
  if (page == UI_KIDS_PAGE_RECORDINGS) show_series(row);
  if (page == UI_KIDS_PAGE_GAMES) show_games(row);
  if (page == UI_KIDS_PAGE_BEDTIME) show_bedtime(row);
  if (page == UI_KIDS_PAGE_INTRO) show_intro(row);
}

int ui_kids_settings_rows(enum ui_kids_page page) {
  if (page == UI_KIDS_PAGE_SHOW) return SHOW_ROWS;
  if (page == UI_KIDS_PAGE_LOCK) return LOCK_ROWS;
  if (page == UI_KIDS_PAGE_BUTTONS) return UI_KIDS_SEQUENCE_COUNT;
  if (page == UI_KIDS_PAGE_CHANNELS) return ui_channel_total();
  if (page == UI_KIDS_PAGE_GAMES) return UI_KIDS_BUILT_IN_GAMES + ui_games_file_count();
  if (page == UI_KIDS_PAGE_LIMIT) return UI_LIMIT_COUNT;
  if (page == UI_KIDS_PAGE_BEDTIME) return ui_kids_rules()->bedtime.on ? UI_KIDS_BEDTIME_ROWS : 1;
  if (page == UI_KIDS_PAGE_INTRO) return ui_kids_intro_plays() ? INTRO_ROWS : 1;
  gather_series();
  return series_count;
}

int ui_kids_settings_first_row(enum ui_kids_page page) {
  const struct ui_kids_rules *rules = ui_kids_saved_rules();
  if (page == UI_KIDS_PAGE_SHOW) return rules->opens == UI_KIDS_OFF;
  if (page == UI_KIDS_PAGE_LOCK) return lock_row() == LOCK_OFF ? LOCK_ON : lock_row();
  if (page == UI_KIDS_PAGE_BUTTONS) return (int)rules->buttons;
  return page == UI_KIDS_PAGE_LIMIT ? (int)rules->limit : 0;
}

lv_obj_t *ui_kids_settings_list(enum ui_kids_page page) {
  return lists[page];
}

int ui_kids_settings_choose(enum ui_kids_page page, int row) {
  wanted = *ui_kids_saved_rules();
  if (page == UI_KIDS_PAGE_SHOW) {
    if (row) wanted.opens = UI_KIDS_OFF;
    else if (wanted.opens == UI_KIDS_OFF) wanted.opens = UI_KIDS_FROM_MENU;
    save();
    return 1;
  }
  if (page == UI_KIDS_PAGE_LOCK) {
    choose_lock(row);
    return !ui_pin_showing();
  }
  if (page == UI_KIDS_PAGE_BUTTONS) {
    wanted.buttons = (enum ui_kids_sequence)row;
    save();
    return 1;
  }
  if (page == UI_KIDS_PAGE_CHANNELS) return toggle_channel(row);
  if (page == UI_KIDS_PAGE_RECORDINGS) return toggle_series(row);
  if (page == UI_KIDS_PAGE_GAMES) return toggle_game(row);
  if (page == UI_KIDS_PAGE_LIMIT) {
    wanted.limit = ui_rating_limit_checked(row);
    save();
    return 1;
  }
  if (page == UI_KIDS_PAGE_INTRO) {
    choose_intro(row);
    return 0;
  }
  if (row != BEDTIME_ON) return 0;
  wanted.bedtime.on = !ui_kids_rules()->bedtime.on;
  if (wanted.bedtime.on) save_with_lock(bedtime_after_pin);
  else save();
  return 0;
}

int ui_kids_settings_step(int row, int step) {
  wanted = *ui_kids_saved_rules();
  if (row == BEDTIME_ON) return 0;
  int *time = row == BEDTIME_WEEKDAYS ? &wanted.bedtime.weekdays
    : row == BEDTIME_WEEKENDS ? &wanted.bedtime.weekends : &wanted.bedtime.morning;
  *time += step * UI_KIDS_TIME_STEP;
  if (ui_kids_bedtime_valid(&wanted.bedtime)) save();
  return 1;
}

const char *ui_kids_menu_summary(void) {
  if (ui_kids_saved_rules()->opens == UI_KIDS_OFF) return "Off";
  return ui_kids_rules()->locked ? "On, locked" : "On";
}

const char *ui_kids_shown_summary(void) {
  return ui_kids_saved_rules()->opens == UI_KIDS_OFF ? "Off" : "On";
}

const char *ui_kids_lock_summary(void) {
  const struct ui_kids_rules *rules = ui_kids_saved_rules();
  if (!rules->locked) return "Off";
  return ui_settings_lock_on() ? "On" : "Needs a PIN";
}

const char *ui_kids_channels_summary(void) {
  return chosen_text(ui_kids_saved_rules()->channel_count);
}

const char *ui_kids_buttons_summary(void) {
  return buttons_titles[ui_kids_saved_rules()->buttons];
}

const char *ui_kids_recordings_summary(void) {
  int recordings = 0;
  ui_recordings_all(&recordings);
  if (!recordings && !ui_kids_saved_rules()->series_count) return "No recordings yet";
  return chosen_text(ui_kids_saved_rules()->series_count);
}

const char *ui_kids_games_summary(void) {
  return chosen_text(ui_kids_saved_rules()->game_count);
}

const char *ui_kids_limit_summary(void) {
  return limits[ui_rating_limit_checked((int)ui_kids_saved_rules()->limit)];
}

const char *ui_kids_bedtime_summary(void) {
  static char text[UI_TEXT];
  const struct ui_kids_bedtime *bedtime = &ui_kids_saved_rules()->bedtime;
  if (!ui_kids_rules()->bedtime.on) return "Off";
  char weekdays[TIME_TEXT];
  char weekends[TIME_TEXT];
  time_text(bedtime->weekdays, weekdays, sizeof weekdays);
  time_text(bedtime->weekends, weekends, sizeof weekends);
  if (bedtime->weekdays == bedtime->weekends) snprintf(text, sizeof text, "%s", weekdays);
  else snprintf(text, sizeof text, "%s, %s Friday and Saturday", weekdays, weekends);
  return text;
}

const char *ui_kids_intro_summary(void) {
  if (!ui_kids_intro_plays()) return "Off";
  return ui_kids_intro_music() ? "On" : "On, no music";
}

static void build_pick_page(lv_obj_t *page, enum ui_kids_page which, const char *lead) {
  counts[which] = ui_text(page, ui_fonts.meta, COLOUR_TEXT_3, "");
  lv_obj_align(counts[which], LV_ALIGN_TOP_RIGHT, -ROW_INSET,
    ui_settings_heading_line(ui_fonts.meta));
  lv_obj_t *text = ui_text(page, ui_fonts.meta, COLOUR_TEXT_2, "");
  ui_set_wrapped_text(text, lead);
  lv_obj_set_style_max_width(text, LEAD_WIDTH, 0);
  lv_obj_set_pos(text, ui_px(4), ui_settings_row_y(1) - LEAD_RISE);
  leads[which] = text;
  lists[which] = ui_settings_list(page, UI_KIDS_LIST_PAGE_ROWS);
  lv_obj_set_y(lists[which], ui_settings_row_y(1) - LIST_PAD);
  lv_obj_set_height(lists[which], lv_obj_get_style_height(lists[which], 0) + 2 * LIST_PAD);
  lv_obj_set_style_pad_ver(lists[which], LIST_PAD, 0);
}

static lv_obj_t *pick_row(lv_obj_t *list, int index) {
  while ((int)lv_obj_get_child_count(list) <= index) {
    lv_obj_t *row = ui_settings_row_create(list, "");
    lv_obj_align(ui_kids_icon_create(row, UI_KIDS_ICON_TICK, TICK_SIZE, COLOUR_TEXT_2),
      LV_ALIGN_RIGHT_MID, 0, 0);
  }
  lv_obj_t *row = lv_obj_get_child(list, index);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
  return row;
}

static void show_pick(lv_obj_t *row, const char *title, const char *value, int chosen) {
  lv_label_set_text(lv_obj_get_child(row, 0), title);
  ui_settings_row_set_value(row, value);
  lv_obj_align(lv_obj_get_child(row, 1), LV_ALIGN_RIGHT_MID, chosen ? -TICK_ROOM : 0, ui_px(-1));
  lv_obj_t *tick = lv_obj_get_child(row, ROW_TICK);
  if (chosen) lv_obj_remove_flag(tick, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(tick, LV_OBJ_FLAG_HIDDEN);
}

static void colour_pick(lv_obj_t *row, int focused) {
  ui_settings_row_focus(row, focused);
  lv_obj_set_style_image_recolor(lv_obj_get_child(row, ROW_TICK),
    lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_2), 0);
}

static void show_channels(int focus) {
  const int count = ui_channel_total();
  for (int i = 0; i < count; i++) {
    lv_obj_t *row = pick_row(lists[UI_KIDS_PAGE_CHANNELS], i);
    if (lv_obj_get_child_count(row) == ROW_LEAD) {
      lv_obj_t *number = ui_text(row, ui_fonts.body, COLOUR_TEXT_2, "");
      lv_obj_align(number, LV_ALIGN_LEFT_MID, 0, ui_px(-1));
      lv_obj_add_flag(number, UI_SETTINGS_LEAD_FLAG);
      lv_obj_align(lv_obj_get_child(row, 0), LV_ALIGN_LEFT_MID, NUMBER_ROOM, ui_px(-1));
    }
    const int blocked = ui_channel_blocked_at(i);
    const int stream = own_stream_is_id(ui_channel_uuid_at(i));
    show_pick(row, ui_channel_label(i), stream ? "Internet stream" : blocked ? "Blocked" : "",
      !blocked && ui_kids_channel_chosen(ui_kids_saved_rules(), ui_channel_uuid_at(i)));
    lv_label_set_text_fmt(lv_obj_get_child(row, ROW_LEAD), "%d", ui_channel_number_at(i));
    colour_pick(row, i == focus);
    lv_obj_set_style_text_color(lv_obj_get_child(row, ROW_LEAD),
      lv_color_hex(i == focus ? COLOUR_ON_PRIMARY : COLOUR_TEXT_2), 0);
    lv_obj_set_style_text_opa(lv_obj_get_child(row, ROW_LEAD), LV_OPA_COVER, 0);
    if (blocked || stream) ui_settings_row_dim(row, i == focus);
  }
  finish_list(UI_KIDS_PAGE_CHANNELS, count, focus);
}

static void show_series(int focus) {
  ui_set_wrapped_text(leads[UI_KIDS_PAGE_RECORDINGS],
    ui_kids_saved_rules()->own_series ? recordings_lead : found_recordings_lead);
  gather_series();
  for (int i = 0; i < series_count; i++) {
    char episodes[UI_TEXT] = "";
    if (series[i].episodes == 1) snprintf(episodes, sizeof episodes, "1 recording");
    if (series[i].episodes > 1) {
      snprintf(episodes, sizeof episodes, "%d episodes", series[i].episodes);
    }
    lv_obj_t *row = pick_row(lists[UI_KIDS_PAGE_RECORDINGS], i);
    show_pick(row, series[i].title, episodes,
      ui_kids_series_chosen(ui_kids_saved_rules(), series[i].title));
    colour_pick(row, i == focus);
  }
  if (series_count) lv_obj_add_flag(no_recordings, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(no_recordings, LV_OBJ_FLAG_HIDDEN);
  finish_list(UI_KIDS_PAGE_RECORDINGS, series_count, focus);
}

static void show_games(int focus) {
  const int count = UI_KIDS_BUILT_IN_GAMES + ui_games_file_count();
  for (int i = 0; i < count; i++) {
    lv_obj_t *row = pick_row(lists[UI_KIDS_PAGE_GAMES], i);
    if (i < UI_KIDS_BUILT_IN_GAMES && lv_obj_get_child_count(row) == ROW_LEAD) add_thumb(row, i);
    show_pick(row, game_name(i), "", ui_kids_game_chosen(ui_kids_saved_rules(), game_id(i)));
    colour_pick(row, i == focus);
  }
  finish_list(UI_KIDS_PAGE_GAMES, count, focus);
}

static void finish_list(enum ui_kids_page page, int count, int focus) {
  lv_obj_t *list = lists[page];
  for (int i = count; i < (int)lv_obj_get_child_count(list); i++) {
    lv_obj_add_flag(lv_obj_get_child(list, i), LV_OBJ_FLAG_HIDDEN);
  }
  lv_label_set_text(counts[page], page == UI_KIDS_PAGE_CHANNELS ? ui_kids_channels_summary()
    : page == UI_KIDS_PAGE_GAMES ? ui_kids_games_summary()
    : count ? ui_kids_recordings_summary() : "");
  if (focus >= 0 && focus < count) ui_settings_show_row(list, lv_obj_get_child(list, focus));
}

static void show_bedtime(int focus) {
  const struct ui_kids_bedtime *bedtime = &ui_kids_saved_rules()->bedtime;
  const int on = ui_kids_rules()->bedtime.on;
  const int times[UI_KIDS_BEDTIME_ROWS] = {0, bedtime->weekdays, bedtime->weekends,
    bedtime->morning};
  const int each_night = ui_kids_saved_rules()->opens == UI_KIDS_AT_POWER_ON;
  ui_set_wrapped_text(bedtime_note_label, each_night ? bedtime_note : bedtime_from_menu_note);
  ui_settings_row_set_value(bedtime_rows[BEDTIME_ON], on ? "On" : "Off");
  for (int i = 0; i < UI_KIDS_BEDTIME_ROWS; i++) {
    char value[TIME_TEXT + 16];
    arrows(times[i], value, sizeof value);
    if (i != BEDTIME_ON) ui_settings_row_set_value(bedtime_rows[i], value);
    ui_settings_row_focus(bedtime_rows[i], i == focus);
    if (i != BEDTIME_ON && !on) ui_settings_row_dim(bedtime_rows[i], 0);
  }
}

static void show_intro(int focus) {
  const int values[INTRO_ROWS] = {ui_kids_intro_plays(), ui_kids_intro_music()};
  for (int i = 0; i < INTRO_ROWS; i++) {
    ui_settings_row_set_value(intro_rows[i], values[i] ? "On" : "Off");
    ui_settings_row_focus(intro_rows[i], i == focus);
  }
  if (ui_kids_intro_plays()) lv_obj_remove_flag(intro_rows[INTRO_MUSIC], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(intro_rows[INTRO_MUSIC], LV_OBJ_FLAG_HIDDEN);
}

static void choose_intro(int row) {
  const int plays = ui_kids_intro_plays();
  const int music = ui_kids_intro_music();
  if (row == INTRO_PLAYS) ui_kids_save_intro(!plays, music);
  if (row == INTRO_MUSIC) ui_kids_save_intro(plays, !music);
}

static void gather_series(void) {
  int count = 0;
  const struct ui_recording *recordings = ui_recordings_all(&count);
  const struct ui_kids_rules *rules = ui_kids_saved_rules();
  series_count = 0;
  for (int i = 0; i < count; i++) add_series(recordings[i].title, 1);
  for (int i = 0; i < rules->series_count; i++) add_series(rules->series[i], 0);
  qsort(series, (size_t)series_count, sizeof series[0], compare_series);
}

static void add_series(const char *title, int episodes) {
  if (!title[0]) return;
  for (int i = 0; i < series_count; i++) {
    if (strcasecmp(series[i].title, title)) continue;
    series[i].episodes += episodes;
    return;
  }
  if (series_count == SERIES_LIMIT) return;
  struct series *fresh = &series[series_count++];
  snprintf(fresh->title, sizeof fresh->title, "%s", title);
  fresh->episodes = episodes;
}

static int compare_series(const void *a, const void *b) {
  return strcasecmp(((const struct series *)a)->title, ((const struct series *)b)->title);
}

static void add_thumb(lv_obj_t *row, int game) {
  if (!thumb_pixels[game]) {
    uint32_t *pixels = malloc((size_t)(THUMB_WIDTH * THUMB_HEIGHT) * sizeof *pixels);
    const struct ui_kids_picture_request request = {game, "", pixels, THUMB_WIDTH, THUMB_HEIGHT};
    if (!pixels || ui_kids_load_picture(&request)) {
      free(pixels);
      return;
    }
    ui_kids_round_corners(pixels, THUMB_WIDTH, THUMB_HEIGHT, THUMB_CORNER);
    thumb_pixels[game] = pixels;
    ui_describe_argb(&thumbs[game], pixels, THUMB_WIDTH, THUMB_HEIGHT);
  }
  lv_obj_t *image = lv_image_create(row);
  lv_image_set_src(image, &thumbs[game]);
  lv_obj_align(image, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_add_flag(image, UI_SETTINGS_LEAD_FLAG);
  lv_obj_align(lv_obj_get_child(row, 0), LV_ALIGN_LEFT_MID, THUMB_ROOM, ui_px(-1));
}

static const char *game_id(int row) {
  if (row < UI_KIDS_BUILT_IN_GAMES) return ui_kids_built_in_games[row];
  const struct ui_game_file *file = ui_games_file_at(row - UI_KIDS_BUILT_IN_GAMES);
  return file ? file->path : "";
}

static const char *game_name(int row) {
  if (row < UI_KIDS_BUILT_IN_GAMES) return ui_games_built_in_name(row);
  const struct ui_game_file *file = ui_games_file_at(row - UI_KIDS_BUILT_IN_GAMES);
  return file ? file->name : "";
}

static const char *chosen_text(int count) {
  static char texts[3][UI_TEXT];
  static int next;
  if (!count) return "None chosen";
  char *text = texts[next++ % 3];
  snprintf(text, sizeof texts[0], "%d chosen", count);
  return text;
}

static void choose_lock(int row) {
  wanted.locked = row != LOCK_OFF;
  if (row == LOCK_AND_OPEN) wanted.opens = UI_KIDS_AT_POWER_ON;
  if (row == LOCK_ON) wanted.opens = UI_KIDS_FROM_MENU;
  if (row == LOCK_OFF) save();
  else save_with_lock(lock_after_pin);
}

static void save_with_lock(ui_pin_done_fn when_pin_chosen) {
  wanted.locked = 1;
  if (wanted.opens == UI_KIDS_OFF) wanted.opens = UI_KIDS_FROM_MENU;
  if (ui_settings_lock_on()) save();
  else ui_pin_open(UI_PIN_CHOOSE, when_pin_chosen);
}

static void lock_after_pin(int passed) {
  if (!passed) return;
  ui_settings_mark_unlocked();
  if (!save()) ui_settings_close_page();
}

static void bedtime_after_pin(int passed) {
  if (!passed) return;
  ui_settings_mark_unlocked();
  save();
}

static int lock_row(void) {
  const struct ui_kids_rules *rules = ui_kids_saved_rules();
  if (!rules->locked) return LOCK_OFF;
  return rules->opens == UI_KIDS_AT_POWER_ON ? LOCK_AND_OPEN : LOCK_ON;
}

static int toggle_channel(int row) {
  const char *uuid = ui_channel_uuid_at(row);
  if (!uuid[0]) return 0;
  const int full = ui_channel_blocked_at(row) ||
    ui_kids_choose_channel(&wanted, uuid, !ui_kids_channel_chosen(&wanted, uuid));
  if (full) ui_play_menu_sound("error");
  else save();
  return 0;
}

static int toggle_series(int row) {
  if (row >= series_count) return 0;
  const char *title = series[row].title;
  if (ui_kids_choose_series(&wanted, title, !ui_kids_series_chosen(&wanted, title))) {
    ui_play_menu_sound("error");
  } else {
    save();
  }
  return 0;
}

static int toggle_game(int row) {
  const char *game = game_id(row);
  if (ui_kids_choose_game(&wanted, game, !ui_kids_game_chosen(&wanted, game))) {
    ui_play_menu_sound("error");
  } else {
    save();
  }
  return 0;
}

static int save(void) {
  const int failed = ui_kids_save(&wanted);
  if (failed) ui_play_menu_sound("error");
  return failed;
}

static void arrows(int minute, char *out, size_t size) {
  char at[TIME_TEXT];
  time_text(minute, at, sizeof at);
  snprintf(out, size, "\xe2\x80\xb9  %s  \xe2\x80\xba", at);
}

static void time_text(int minute, char *out, size_t size) {
  const int hour = minute / 60;
  if (ui_settings_clock_24_hour()) {
    snprintf(out, size, "%02d:%02d", hour, minute % 60);
    return;
  }
  snprintf(out, size, "%d:%02d%s", hour % 12 ? hour % 12 : 12, minute % 60,
    minute < NOON ? "am" : "pm");
}

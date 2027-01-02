#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "ui_guide_internal.h"
#include "ui_internal.h"
#include "ui_media_internal.h"
#include "ui_up_next_rules.h"

#define MAX_RECORDINGS 1000
#define VISIBLE_ROWS RECORDINGS_ROWS
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define ROW_HEIGHT RECORDINGS_ROW_HEIGHT
#define ROW_GAP RECORDINGS_ROW_GAP
#define ROW_WIDTH (CONTENT_WIDTH - ui_px(8))
#define TEXT_X ui_px(24)
#define NAME_TOP RECORDINGS_NAME_TOP
#define NOW_TOP RECORDINGS_NOW_TOP
#define BAR_TOP RECORDINGS_BAR_TOP
#define BAR_HEIGHT ui_px(3)
#define LINE_WIDTH (CONTENT_WIDTH - ui_px(60) - TEXT_X)
#define END_WIDTH (LINE_WIDTH * 2 / 5)
#define DETAIL_WIDTH (LINE_WIDTH - END_WIDTH - ui_px(24))
#define FOLDER_RESERVE ui_px(150)
#define LIST_Y RECORDINGS_LIST_Y
#define PANEL_HEIGHT RECORDINGS_PANEL_HEIGHT
#define HEADING_Y ui_px(14)
#define TAB_COUNT 4
#define FOOTER_Y RECORDINGS_FOOTER_Y
#define SHEET_WIDTH MENU_DIALOG_WIDTH
#define SHEET_ROW_HEIGHT ui_px(52)
#define SHEET_ROWS 7
#define SHEET_SHOWN_ROWS 6
#define SHEET_ROW_GAP ui_px(6)
#define SHEET_LINE (SHEET_WIDTH - ui_px(48))
#define DOT_SIZE ui_px(10)
#define COLOUR_RECORDING 0xff5a5f
#define DAY_SECONDS 86400
#define WEEKDAY_NAME_DAYS 6
#define LOCK_SIZE ui_px(18)
#define LOCK_GAP ui_px(12)
#define PIN_SIZE ui_px(20)
#define PIN_GAP ui_px(10)
#define DAMAGED_SIZE ui_px(18)
#define DAMAGED_GAP ui_px(6)
#define DAMAGED_RISE ui_px(16)
#define DAMAGED_WORD "Damaged"

enum sort_order { SORT_NEWEST, SORT_OLDEST, SORT_TITLE, SORT_LAST_WATCHED, SORT_COUNT };

enum sheet_kind {
  SHEET_NONE,
  SHEET_RESUME,
  SHEET_RECORDING,
  SHEET_FOLDER,
  SHEET_DELETE,
  SHEET_DELETE_FOLDER,
  SHEET_STOP,
  SHEET_DELETED_ITEM,
  SHEET_DELETED_ALL,
  SHEET_DELETE_NOW,
  SHEET_EMPTY_DELETED,
};

enum choice {
  CHOICE_CONTINUE,
  CHOICE_RESTART,
  CHOICE_PLAY,
  CHOICE_OPEN,
  CHOICE_MARK_WATCHED,
  CHOICE_MARK_UNWATCHED,
  CHOICE_DELETE,
  CHOICE_STOP,
  CHOICE_CANCEL,
  CHOICE_CONFIRM_DELETE,
  CHOICE_FOLDER_MARK_WATCHED,
  CHOICE_FOLDER_MARK_UNWATCHED,
  CHOICE_FOLDER_DELETE,
  CHOICE_CONFIRM_FOLDER_DELETE,
  CHOICE_KEEP_RECORDING,
  CHOICE_CONFIRM_STOP,
  CHOICE_PROTECT,
  CHOICE_UNPROTECT,
  CHOICE_MOVE_TO_DELETED,
  CHOICE_MOVE_FOLDER_TO_DELETED,
  CHOICE_RESTORE,
  CHOICE_DELETE_NOW,
  CHOICE_CONFIRM_DELETE_NOW,
  CHOICE_RESTORE_ALL,
  CHOICE_EMPTY_DELETED,
  CHOICE_CONFIRM_EMPTY_DELETED,
  CHOICE_PLAY_ALL,
  CHOICE_PIN,
  CHOICE_UNPIN,
  CHOICE_PIN_FOLDER,
  CHOICE_UNPIN_FOLDER,
  CHOICE_RECORD_NEXT_AIRING,
  CHOICE_NONE,
};

enum tab { TAB_RECORDINGS, TAB_SCHEDULED, TAB_DELETED, TAB_MEDIA };

struct entry {
  int folder;
  int index;
  int count;
  int unwatched;
  int recording_now;
  int64_t newest;
  int64_t oldest;
  int64_t played;
  int pinned;
};

struct damaged_mark {
  lv_obj_t *triangle;
  lv_obj_t *word;
};

struct row_widgets {
  lv_obj_t *box;
  lv_obj_t *dot;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *badge;
  lv_obj_t *badge_label;
  lv_obj_t *chevron;
  lv_obj_t *end;
  lv_obj_t *progress;
  lv_obj_t *lock;
  lv_obj_t *pin;
  lv_obj_t *chip;
  struct damaged_mark damaged;
};

struct sheet_widgets {
  lv_obj_t *backdrop;
  lv_obj_t *card;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *note;
  struct damaged_mark damaged;
  lv_obj_t *bar;
  lv_obj_t *list;
  lv_obj_t *rows[SHEET_ROWS];
  lv_obj_t *labels[SHEET_ROWS];
};

static const char *const sort_names[SORT_COUNT] = {"Newest first", "Oldest first", "A–Z",
  "Last watched"};
static const char *const choice_names[] = {
  "", "Start from the beginning", "Play", "Open", "Mark as watched", "Mark as unwatched",
  "Delete", "End recording", "Cancel", "Delete", "Mark all as watched", "Mark all as unwatched",
  "", "", "Keep recording", "End recording",
  "Protect from auto-delete", "Allow auto-delete", "Move to Deleted", "Move to Deleted",
  "Restore", "Delete now", "Delete now", "Restore all", "Empty Deleted", "Empty Deleted",
  "Play all", "Pin to top", "Unpin", "Pin to top", "Unpin", "",
};

static lv_obj_t *panel;
static lv_obj_t *heading;
static lv_obj_t *sort_label;
static lv_obj_t *empty_label;
static lv_obj_t *red_hint;
static lv_obj_t *green_hint;
static lv_obj_t *yellow_hint;
static lv_obj_t *options_hint;
static lv_obj_t *search_hint;
static lv_obj_t *page_hint;
static lv_obj_t *disk_label;
static struct row_widgets rows[ROW_SLOTS];
static struct ui_row_pool row_pool;
static struct sheet_widgets sheet;
static struct ui_recording data[MAX_RECORDINGS];
static int data_count;
static struct ui_recording deleted[MAX_RECORDINGS];
static int deleted_count;
static char doomed[MAX_RECORDINGS][UI_TEXT];
static int doomed_count;
static int doomed_in_deleted;
static int keep_deleted = 1;
static char recordings_key[UI_LONG_TEXT * 2];
static struct entry entries[MAX_RECORDINGS];
static int entry_count;
static enum sort_order sort_order;
static int64_t clock_now;
static int unwatched_only;
static int in_folder;
static char folder_title[UI_LONG_TEXT];
static char parent_key[UI_LONG_TEXT * 2];
static int selected;
static int top;
static int page_focused;
static int tabs_focused;
static enum tab active_tab;
static lv_obj_t *tab_track;
static lv_obj_t *tab_boxes[TAB_COUNT];
static lv_obj_t *tab_labels[TAB_COUNT];
static lv_obj_t *hint_bar;
static enum sheet_kind sheet_kind;
static enum choice sheet_choices[SHEET_ROWS];
static int sheet_count;
static int sheet_selected;
static int sheet_target;
static char continue_text[UI_TEXT];
static char delete_folder_text[UI_TEXT];
static char next_airing_text[UI_TEXT];

static void build_header(void);
static void build_rows(void);
static lv_obj_t *single_line_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour,
  int width);
static lv_obj_t *build_progress(lv_obj_t *row);
static void build_footer(void);
static enum choice red_action(void);
static void render_red_hint(void);
static void show_hint(lv_obj_t *hint, int shown, const char *text);
static void render_deleted_chrome(void);
static void render_deleted_row(struct row_widgets *row, const struct ui_recording *recording);
static const struct ui_recording *recording_of(const struct entry *entry);
static const struct ui_recording *sheet_recording(void);
static int sheet_on_deleted(void);
static int sheet_on_tab(void);
static void deleted_colour_key(enum ui_key key);
static void open_deleted_options(void);
static void confirm_empty_deleted(void);
static void confirm_delete_now(int target);
static void restore_all_deleted(void);
static void delete_deleted(int target);
static void empty_deleted(void);
static void delete_for_good(int target);
static void delete_folder_for_good(int target);
static void add_doomed(const struct ui_recording *recording);
static void delete_doomed_after_pin(int in_deleted);
static void delete_doomed(int passed);
static int index_of_uuid(const char *uuid, const struct ui_recording *list, int count);
static void leave_empty_deleted(void);
static int tab_visible(int tab);
static void step_tab(int step);
static int tab_items(void);
static void describe_deleted_total(char *out, size_t size);
static void format_deleted_day(int64_t when, char *out, size_t size);
static int64_t local_day(int64_t when);
static void add_deleted_entry(int index);
static int list_has_focus(void);
static int compare_order(const struct entry *left, const struct entry *right);
static void place_pin(struct row_widgets *row, int title_width);
static void play_all(int target);
static void unpin(int target);
static int delete_all_takes(const struct ui_recording *recording);
static void build_sheet(lv_obj_t *screen);
static void rebuild(void);
static void add_entry(int index);
static int passes_filter(const struct ui_recording *recording);
static int same_title(const struct ui_recording *a, const struct ui_recording *b);
static int title_total(int index);
static int compare_entries(const void *a, const void *b);
static void entry_key(const struct entry *entry, char *out, size_t size);
static void restore_selection(const char *key);
static void render(void);
static void render_row(struct row_widgets *row, const struct entry *entry, int focused);
static void render_folder_row(struct row_widgets *row, const struct entry *entry);
static void render_recording_row(struct row_widgets *row, const struct ui_recording *recording);
static void describe_end(const struct ui_recording *recording, char *out, size_t size);
static int protected_reserve(const struct entry *entry);
static int rating_reserve(struct row_widgets *row, const struct entry *entry);
static enum ui_rating locked_rating(const struct ui_recording *recording);
static void show_progress(struct row_widgets *row, const struct ui_recording *recording);
static void show_dot(struct row_widgets *row, uint32_t colour);
static void place_row(struct row_widgets *row, int title_width, int folder);
static void build_damaged_mark(struct damaged_mark *mark, lv_obj_t *parent);
static void show_damaged_mark(const struct damaged_mark *mark, int shown);
static void place_damaged_mark(const struct damaged_mark *mark, int x, int line_top);
static int damaged_mark_width(void);
static int text_width(const char *text, const lv_font_t *font);
static int shows_damage(const struct ui_recording *recording);
static void show_damaged_detail(const struct ui_recording *recording, char *detail, size_t size);
static void fit_sheet_list(void);
static void describe_next_airing(int64_t start);
static void render_chrome(void);
static void build_tabs(void);
static void render_tabs(void);
static void style_tab(int index);
static int list_handle_key(enum ui_key key);
static int tab_bar_handle_key(enum ui_key key);
static int scheduled_tab_handle_key(enum ui_key key);
static int media_tab_handle_key(enum ui_key key);
static int on_own_view(void);
static void switch_tab(enum tab tab);
static void leave_tab_bar(void);
static void leave_tab_bar_to_last_row(void);
static void settle_focus(void);
static void move_selection(int delta);
static void page_selection(int step);
static void page_from_tab_bar(enum ui_key key);
static void open_folder(const struct entry *entry);
static void close_folder(void);
static void activate_entry(void);
static int focused_folder(void);
static void open_options(void);
static void open_sheet(enum sheet_kind kind, int target, const enum choice *choices, int count);
static void close_sheet(void);
static void render_sheet(void);
static int sheet_handle_key(enum ui_key key);
static void choose(enum choice picked);
static void for_each_in_folder(int target, enum ui_recording_action action);
static int folder_members(int target, int deletable_only, int *members);
static int folder_sheet_open(void);
static const char *episodes_word(int count);
static const char *recordings_word(int count);
static void sheet_key(char *out, size_t size);
static void relocate_sheet(const char *key);
static void recording_key(const struct ui_recording *recording, char *out, size_t size);
static void cycle_sort(void);
static void toggle_filter(void);
static int has_progress(const struct ui_recording *recording);
static int progress_percent(const struct ui_recording *recording);
static void format_day(int64_t start, char *out, size_t size);
static int64_t now_seconds(void);
static void format_length(int seconds, char *out, size_t size);
static void format_minutes(int seconds, char *out, size_t size);
static void format_position(int seconds, char *out, size_t size);
static void format_size(int64_t bytes, char *out, size_t size);
static void describe_recording(const struct ui_recording *recording, int in_folder_view,
  char *out, size_t size);
static void style_choice(int slot, int focused, enum choice picked);
static void describe_episode_line(const struct ui_recording *recording, char *out, size_t size);

lv_obj_t *ui_recordings_create(lv_obj_t *screen) {
  panel = ui_panel(screen);
  ui_widen_for_rings(panel);
  lv_obj_set_y(panel, CONTENT_Y - RECORDINGS_RAISE);
  lv_obj_set_height(panel, PANEL_HEIGHT);
  build_header();
  build_tabs();
  build_rows();
  build_footer();
  ui_scheduled_create(panel);
  ui_media_create(panel);
  build_sheet(screen);
  render();
  return panel;
}

void ui_recordings_set(const struct ui_recording *recordings, int count) {
  char key[UI_LONG_TEXT * 2] = "";
  char open_sheet_key[UI_LONG_TEXT * 2] = "";
  if (selected < entry_count) entry_key(&entries[selected], key, sizeof key);
  sheet_key(open_sheet_key, sizeof open_sheet_key);
  if (count > MAX_RECORDINGS) count = MAX_RECORDINGS;
  memcpy(data, recordings, sizeof data[0] * (size_t)count);
  data_count = count;
  rebuild();
  restore_selection(key);
  if (open_sheet_key[0]) relocate_sheet(open_sheet_key);
  render();
}

void ui_recordings_set_deleted(const struct ui_recording *recordings, int count) {
  char key[UI_LONG_TEXT * 2] = "";
  char open_sheet_key[UI_LONG_TEXT * 2] = "";
  const int showing = active_tab == TAB_DELETED;
  if (showing && selected < entry_count) entry_key(&entries[selected], key, sizeof key);
  if (sheet_on_deleted()) sheet_key(open_sheet_key, sizeof open_sheet_key);
  deleted_count = count > MAX_RECORDINGS ? MAX_RECORDINGS : count;
  memcpy(deleted, recordings, sizeof deleted[0] * (size_t)deleted_count);
  if (open_sheet_key[0]) relocate_sheet(open_sheet_key);
  if (showing) {
    rebuild();
    restore_selection(key);
    if (!deleted_count) leave_empty_deleted();
  }
  render();
}

int ui_recordings_keep_deleted(void) {
  return keep_deleted;
}

void ui_recordings_set_keep_deleted(int keep) {
  keep_deleted = keep != 0;
}

void ui_recordings_set_next_airing(const char *recording_uuid, int64_t start) {
  if (sheet_kind != SHEET_RECORDING || strcmp(data[sheet_target].uuid, recording_uuid)) return;
  if (sheet_count == SHEET_ROWS || start <= now_seconds()) return;
  for (int i = 0; i < sheet_count; i++) {
    if (sheet_choices[i] == CHOICE_RECORD_NEXT_AIRING) return;
  }
  int at = 1;
  while (at < sheet_count && sheet_choices[at] == CHOICE_RESTART) at++;
  memmove(&sheet_choices[at + 1], &sheet_choices[at],
    sizeof sheet_choices[0] * (size_t)(sheet_count - at));
  sheet_choices[at] = CHOICE_RECORD_NEXT_AIRING;
  sheet_count++;
  if (sheet_selected >= at) sheet_selected++;
  describe_next_airing(start);
  render();
}

static void describe_next_airing(int64_t start) {
  const int days = ui_guide_days_between(now_seconds(), start);
  const time_t when = (time_t)start;
  struct tm local;
  localtime_r(&when, &local);
  char day[UI_TEXT];
  char at[UI_TEXT];
  if (days == 0) snprintf(day, sizeof day, "today");
  else if (days == 1) snprintf(day, sizeof day, "tomorrow");
  else strftime(day, sizeof day, days <= WEEKDAY_NAME_DAYS ? "%A" : "%-d %B", &local);
  ui_guide_format_time(start, ui_settings_clock_24_hour(), 0, at, sizeof at);
  snprintf(next_airing_text, sizeof next_airing_text, "Record the next airing, %.24s %.12s", day, at);
}

int ui_recordings_deletable_count(void) {
  int count = 0;
  for (int i = 0; i < data_count; i++) count += delete_all_takes(&data[i]);
  return count;
}

void ui_recordings_delete_all(void) {
  const enum ui_recording_action action = keep_deleted
    ? UI_RECORDING_DELETE
    : UI_RECORDING_DELETE_NOW;
  const int count = data_count;
  for (int i = 0; i < count; i++) {
    if (delete_all_takes(&data[i])) ui_request_recording(i, action);
  }
}

static int delete_all_takes(const struct ui_recording *recording) {
  return !recording->protected && !recording->recording_now;
}

void ui_recordings_set_clock(int64_t now) {
  clock_now = now;
}

void ui_recordings_set_disk(double free_gb) {
  if (free_gb <= 0) {
    lv_label_set_text(disk_label, "");
    return;
  }
  lv_label_set_text_fmt(disk_label, "%.0fGB free", free_gb);
}

int ui_recordings_focusable(void) {
  return 1;
}

int ui_recordings_paged(void) {
  return active_tab == TAB_MEDIA ? ui_media_paged() : tab_items() > VISIBLE_ROWS;
}

void ui_recordings_schedule_changed(void) {
  if (panel) render();
}

int ui_recordings_choices_open(void) {
  return sheet_kind != SHEET_NONE || ui_media_sheet_open();
}

void ui_recordings_close_choices(void) {
  close_sheet();
  ui_scheduled_close_sheet();
  ui_media_close_sheet();
}

int ui_recordings_in_folder(void) {
  return in_folder;
}

int ui_recordings_on_scheduled(void) {
  return active_tab == TAB_SCHEDULED;
}

int ui_recordings_on_media(void) {
  return active_tab == TAB_MEDIA;
}

int ui_recordings_on_deleted(void) {
  return active_tab == TAB_DELETED;
}

int ui_recordings_handle_key(enum ui_key key) {
  if (ui_scheduled_typing()) {
    const int kept = ui_scheduled_handle_key(key);
    render();
    return kept;
  }
  if (sheet_kind != SHEET_NONE) return sheet_handle_key(key);
  if (active_tab == TAB_MEDIA) {
    const int stays = tabs_focused && key != UI_KEY_GREEN ? tab_bar_handle_key(key)
      : media_tab_handle_key(key);
    render();
    return stays;
  }
  if (active_tab == TAB_DELETED &&
    (key == UI_KEY_RED || key == UI_KEY_GREEN || key == UI_KEY_YELLOW)) {
    deleted_colour_key(key);
    render();
    return 1;
  }
  if (key == UI_KEY_YELLOW && active_tab == TAB_SCHEDULED) {
    ui_scheduled_handle_key(key);
    render();
    return 1;
  }
  if (key == UI_KEY_RED && active_tab == TAB_SCHEDULED && !tabs_focused) {
    ui_scheduled_handle_key(key);
    render();
    return 1;
  }
  if (key == UI_KEY_GREEN || key == UI_KEY_YELLOW) {
    if (active_tab == TAB_SCHEDULED && key == UI_KEY_GREEN && !tabs_focused) {
      ui_scheduled_handle_key(key);
    }
    if (active_tab == TAB_RECORDINGS && key == UI_KEY_GREEN) cycle_sort();
    if (active_tab == TAB_RECORDINGS && key == UI_KEY_YELLOW) toggle_filter();
    render();
    return 1;
  }
  const int kept = tabs_focused ? tab_bar_handle_key(key)
    : active_tab == TAB_SCHEDULED ? scheduled_tab_handle_key(key)
    : list_handle_key(key);
  render();
  return kept;
}

void ui_recordings_focus(int focused) {
  const int arriving = focused && !page_focused;
  page_focused = focused;
  if (!focused) close_sheet();
  if (!focused && active_tab == TAB_MEDIA) ui_media_focus(0);
  if (!focused && ui_scheduled_typing()) ui_scheduled_stop_typing();
  if (arriving) tabs_focused = 0;
  render();
}

void ui_recordings_show_tab(int scheduled) {
  close_sheet();
  if (in_folder) close_folder();
  switch_tab(scheduled ? TAB_SCHEDULED : TAB_RECORDINGS);
  tabs_focused = 0;
  settle_focus();
  render();
}

void ui_recordings_open_recording(int index) {
  if (index < 0 || index >= data_count) return;
  const struct ui_recording *recording = &data[index];
  if (!has_progress(recording) || recording->watched) {
    ui_watch_recording(index, UI_RECORDING_PLAY);
    return;
  }
  ui_open_place(UI_PLACE_RECORDINGS);
  static const enum choice resume[] = {CHOICE_CONTINUE, CHOICE_RESTART};
  open_sheet(SHEET_RESUME, index, resume, 2);
  render();
}

void ui_recordings_open_folder(const char *title) {
  ui_open_place(UI_PLACE_RECORDINGS);
  for (int i = 0; i < entry_count; i++) {
    if (!entries[i].folder || strcasecmp(data[entries[i].index].title, title)) continue;
    open_folder(&entries[i]);
    break;
  }
  render();
}

void ui_recordings_show_recording(const struct ui_recording *recording) {
  char key[UI_LONG_TEXT * 2];
  recording_key(recording, key, sizeof key);
  ui_recordings_open_folder(recording->title);
  restore_selection(key);
  render();
}

int ui_recordings_index_of(const char *uuid) {
  for (int i = 0; uuid[0] && i < data_count; i++) {
    if (!strcmp(data[i].uuid, uuid)) return i;
  }
  return -1;
}

void ui_recordings_name_result(struct ui_voice_result *result) {
  if (result->recording < 0 || result->recording >= data_count) return;
  recording_key(&data[result->recording], result->target, sizeof result->target);
}

int ui_recordings_index_of_result(const struct ui_voice_result *result) {
  char key[UI_LONG_TEXT * 2];
  for (int i = 0; result->target[0] && i < data_count; i++) {
    recording_key(&data[i], key, sizeof key);
    if (!strcmp(key, result->target)) return i;
  }
  return -1;
}

const struct ui_recording *ui_recordings_find(const char *uuid) {
  const int index = ui_recordings_index_of(uuid);
  return index < 0 ? NULL : &data[index];
}

const struct ui_recording *ui_recordings_all(int *count) {
  *count = data_count;
  return data;
}

const struct ui_recording *ui_recordings_next_episode(const char *uuid, int include_watched) {
  const int next = ui_up_next_pick(data, data_count, ui_recordings_index_of(uuid),
    include_watched);
  return next < 0 ? NULL : &data[next];
}

void ui_recordings_describe_episode(const struct ui_recording *recording,
  struct ui_episode_text *text) {
  char day[UI_TEXT];
  char length[UI_TEXT];
  format_day(recording->start_time, day, sizeof day);
  describe_episode_line(recording, text->episode, sizeof text->episode);
  const int resumes = has_progress(recording) && !recording->watched;
  const int left = recording->duration_seconds - (resumes ? recording->position_seconds : 0);
  format_minutes(left, length, sizeof length);
  const int dated = strcmp(text->episode, day) != 0;
  snprintf(text->detail, sizeof text->detail, "%s%s%s · %s%s", dated ? day : "",
    dated ? " · " : "", recording->channel, length, resumes ? " left" : "");
}

static void describe_episode_line(const struct ui_recording *recording, char *out, size_t size) {
  if (recording->subtitle[0]) {
    snprintf(out, size, "%s", recording->subtitle);
    return;
  }
  if (recording->season > 0 && recording->episode > 0) {
    snprintf(out, size, "Season %d, episode %d", recording->season, recording->episode);
    return;
  }
  if (recording->episode > 0) {
    snprintf(out, size, "Episode %d", recording->episode);
    return;
  }
  format_day(recording->start_time, out, size);
}

static int list_handle_key(enum ui_key key) {
  if (key == UI_KEY_LEFT || key == UI_KEY_BACK) {
    if (!in_folder) return 0;
    close_folder();
  }
  if (key == UI_KEY_UP) move_selection(-1);
  if (key == UI_KEY_DOWN) move_selection(1);
  if (ui_page_step(key)) page_selection(ui_page_step(key));
  if (key == UI_KEY_OK) activate_entry();
  if (key == UI_KEY_RIGHT && focused_folder()) activate_entry();
  if (key == UI_KEY_INFO) open_options();
  if (key == UI_KEY_RED && red_action() != CHOICE_NONE) {
    const enum choice action = red_action();
    open_options();
    choose(action);
  }
  return 1;
}

static int tab_bar_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || (key == UI_KEY_LEFT && active_tab == TAB_RECORDINGS)) return 0;
  if (key == UI_KEY_LEFT) step_tab(-1);
  if (key == UI_KEY_RIGHT) step_tab(1);
  if (key == UI_KEY_INFO && active_tab == TAB_DELETED) open_deleted_options();
  if (key == UI_KEY_DOWN || key == UI_KEY_OK) leave_tab_bar();
  if (key == UI_KEY_UP) leave_tab_bar_to_last_row();
  if (ui_page_step(key) > 0) page_from_tab_bar(key);
  return 1;
}

static void page_from_tab_bar(enum ui_key key) {
  leave_tab_bar();
  if (tabs_focused) return;
  if (active_tab == TAB_SCHEDULED) scheduled_tab_handle_key(key);
  else if (active_tab == TAB_MEDIA) media_tab_handle_key(key);
  else list_handle_key(key);
}

static int media_tab_handle_key(enum ui_key key) {
  if ((key == UI_KEY_UP || ui_page_step(key) < 0) && ui_media_at_top() &&
    !ui_media_sheet_open()) {
    tabs_focused = 1;
    return 1;
  }
  return ui_media_handle_key(key);
}

static int scheduled_tab_handle_key(enum ui_key key) {
  if ((key == UI_KEY_UP || ui_page_step(key) < 0) && ui_scheduled_at_top()) {
    tabs_focused = 1;
    return 1;
  }
  if ((key == UI_KEY_LEFT || key == UI_KEY_BACK) && ui_scheduled_at_root()) return 0;
  ui_scheduled_handle_key(key);
  return 1;
}

static void switch_tab(enum tab tab) {
  if (tab == active_tab) return;
  if (active_tab == TAB_SCHEDULED) ui_scheduled_close();
  if (tab == TAB_DELETED) {
    recordings_key[0] = 0;
    if (entry_count) entry_key(&entries[selected], recordings_key, sizeof recordings_key);
  }
  const int leaving_deleted = active_tab == TAB_DELETED;
  active_tab = tab;
  if (leaving_deleted || tab == TAB_DELETED) {
    rebuild();
    selected = 0;
    top = 0;
    if (leaving_deleted) restore_selection(recordings_key);
  }
  if (tab == TAB_SCHEDULED) ui_scheduled_open();
  ui_media_show(tab == TAB_MEDIA);
}

static int on_own_view(void) {
  return active_tab == TAB_SCHEDULED || active_tab == TAB_MEDIA;
}

static void step_tab(int step) {
  int tab = (int)active_tab + step;
  while (tab >= 0 && tab < TAB_COUNT && !tab_visible(tab)) tab += step;
  if (tab >= 0 && tab < TAB_COUNT) switch_tab((enum tab)tab);
}

static int tab_visible(int tab) {
  return tab != TAB_DELETED || deleted_count > 0;
}

static void leave_empty_deleted(void) {
  close_sheet();
  switch_tab(TAB_RECORDINGS);
  tabs_focused = 0;
}

static int tab_items(void) {
  if (active_tab == TAB_MEDIA) return ui_media_items();
  return active_tab == TAB_SCHEDULED ? ui_scheduled_items() : entry_count;
}

static void leave_tab_bar(void) {
  if (tab_items()) tabs_focused = 0;
}

static void leave_tab_bar_to_last_row(void) {
  leave_tab_bar();
  if (tabs_focused) return;
  if (active_tab == TAB_SCHEDULED) {
    ui_scheduled_select_last();
    return;
  }
  if (active_tab == TAB_MEDIA) {
    ui_media_select_last();
    return;
  }
  selected = entry_count - 1;
  ui_row_pool_glide(&row_pool);
}

static void settle_focus(void) {
  const int count = tab_items();
  const int at_root = active_tab == TAB_SCHEDULED ? !ui_scheduled_in_folder()
    : active_tab == TAB_MEDIA ? !ui_media_in_folder() : !in_folder;
  if (!count && at_root) tabs_focused = 1;
}

static void build_header(void) {
  heading = ui_breadcrumb_create(panel, CONTENT_WIDTH - ui_px(300));
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, ui_px(4), HEADING_Y);
  sort_label = ui_text(panel, ui_fonts.meta, COLOUR_TEXT_3, "");
  const int sort_y = ui_top_on_baseline(ui_fonts.meta, ui_fonts.section, HEADING_Y);
  lv_obj_align(sort_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET, sort_y);
}

static void build_rows(void) {
  ui_row_pool_create(&row_pool, panel, VISIBLE_ROWS, ROW_HEIGHT, ROW_GAP);
  ui_row_pool_place(&row_pool, 0, LIST_Y, CONTENT_WIDTH, VISIBLE_ROWS);
  for (int i = 0; i < ROW_SLOTS; i++) {
    struct row_widgets *row = &rows[i];
    row->box = lv_obj_create(row_pool.holder);
    lv_obj_remove_style_all(row->box);
    lv_obj_set_size(row->box, ROW_WIDTH, ROW_HEIGHT);
    lv_obj_set_pos(row->box, ui_px(4), ui_row_pool_slot_y(&row_pool, i));
    lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row->box, ui_px(20), 0);
    lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
    row->dot = lv_obj_create(row->box);
    lv_obj_remove_style_all(row->dot);
    lv_obj_set_size(row->dot, DOT_SIZE, DOT_SIZE);
    lv_obj_set_style_radius(row->dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(row->dot, LV_OPA_COVER, 0);
    lv_obj_align(row->dot, LV_ALIGN_LEFT_MID, 0, 0);
    row->title = single_line_text(row->box, ui_fonts.section, COLOUR_TEXT_1, LINE_WIDTH);
    lv_obj_align(row->title, LV_ALIGN_TOP_LEFT, TEXT_X, NAME_TOP);
    row->detail = single_line_text(row->box, ui_fonts.meta, COLOUR_TEXT_2, DETAIL_WIDTH);
    lv_obj_align(row->detail, LV_ALIGN_TOP_LEFT, TEXT_X, NOW_TOP);
    row->end = single_line_text(row->box, ui_fonts.meta, COLOUR_TEXT_3, END_WIDTH);
    lv_obj_set_style_text_align(row->end, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(row->end, LV_ALIGN_TOP_LEFT, TEXT_X + LINE_WIDTH - END_WIDTH, NOW_TOP);
    build_damaged_mark(&row->damaged, row->box);
    row->chevron = ui_text(row->box, ui_fonts.title, COLOUR_TEXT_3, "›");
    lv_obj_align(row->chevron, LV_ALIGN_RIGHT_MID, 0, ui_px(-2));
    row->badge = lv_obj_create(row->box);
    lv_obj_remove_style_all(row->badge);
    lv_obj_set_size(row->badge, LV_SIZE_CONTENT, ui_px(28));
    lv_obj_set_style_radius(row->badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(row->badge, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(row->badge, lv_color_hex(COLOUR_PRIMARY), 0);
    lv_obj_set_style_pad_hor(row->badge, ui_px(12), 0);
    lv_obj_align(row->badge, LV_ALIGN_RIGHT_MID, ui_px(-32), 0);
    row->badge_label = ui_text(row->badge, ui_fonts.meta, COLOUR_ON_PRIMARY, "");
    lv_obj_align(row->badge_label, LV_ALIGN_LEFT_MID, 0, 0);
    row->progress = build_progress(row->box);
    row->lock = ui_glyph_create(row->box, LOCK_SIZE);
    lv_obj_set_style_text_color(row->lock, lv_color_hex(COLOUR_TEXT_2), 0);
    lv_obj_set_style_text_color(row->lock, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
    lv_obj_align(row->lock, LV_ALIGN_TOP_LEFT, TEXT_X + LINE_WIDTH - LOCK_SIZE,
      NAME_TOP + ui_px(6));
    row->chip = ui_rating_chip_create(row->box, 1);
    row->pin = ui_glyph_create(row->box, PIN_SIZE);
    lv_obj_set_style_text_color(row->pin, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  }
  empty_label = ui_text(panel, ui_fonts.body, COLOUR_TEXT_3, "");
  lv_obj_align(empty_label, LV_ALIGN_TOP_LEFT, ui_px(12), LIST_Y + ui_px(12));
}

static lv_obj_t *single_line_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour,
  int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(label, width, lv_font_get_line_height(font));
  return label;
}

static lv_obj_t *build_progress(lv_obj_t *row) {
  lv_obj_t *bar = lv_bar_create(row);
  lv_obj_set_size(bar, DETAIL_WIDTH, BAR_HEIGHT);
  lv_obj_align(bar, LV_ALIGN_TOP_LEFT, TEXT_X, BAR_TOP);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_ON_PRIMARY), LV_PART_MAIN | LV_STATE_USER_1);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  return bar;
}

static void build_footer(void) {
  lv_obj_t *hints = ui_hint_bar(panel, CONTENT_WIDTH - ui_px(130), FOOTER_Y);
  hint_bar = hints;
  red_hint = ui_colour_hint(hints, COLOUR_RECORD, "Delete");
  green_hint = ui_colour_hint(hints, COLOUR_KEY_GREEN, "Sort");
  yellow_hint = ui_colour_hint(hints, COLOUR_KEY_YELLOW, "Unwatched");
  options_hint = ui_key_hint(hints, "Info", "Options");
  search_hint = ui_key_hint(hints, "Text", "Search");
  page_hint = ui_page_hint_slot(hints);
  disk_label = ui_text(panel, ui_fonts.meta, COLOUR_TEXT_2, "");
  const int hint_line_top = (RECORDINGS_HINT_HEIGHT - lv_font_get_line_height(ui_fonts.meta)) / 2;
  lv_obj_align(disk_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET, FOOTER_Y + hint_line_top);
}

static void build_sheet(lv_obj_t *screen) {
  sheet.backdrop = ui_modal_tint(screen);
  sheet.card = ui_card(sheet.backdrop, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(sheet.card, ui_px(24), 0);
  lv_obj_set_style_bg_color(sheet.card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(sheet.card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet.card, ui_px(6), 0);
  lv_obj_center(sheet.card);
  sheet.title = ui_text(sheet.card, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_label_set_long_mode(sheet.title, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(sheet.title, lv_font_get_line_height(lv_obj_get_style_text_font(sheet.title, 0)));
  lv_obj_set_width(sheet.title, SHEET_WIDTH - ui_px(48));
  sheet.detail = ui_text(sheet.card, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_label_set_long_mode(sheet.detail, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(sheet.detail, SHEET_WIDTH - ui_px(48));
  lv_obj_set_style_pad_bottom(sheet.detail, ui_px(10), 0);
  lv_obj_set_height(sheet.detail, lv_font_get_line_height(ui_fonts.meta) + ui_px(10));
  build_damaged_mark(&sheet.damaged, sheet.detail);
  sheet.note = ui_text(sheet.card, ui_fonts.meta, COLOUR_TEXT_2, "The part already recorded is kept");
  lv_obj_set_style_margin_bottom(sheet.note, ui_px(10), 0);
  sheet.bar = lv_bar_create(sheet.card);
  lv_obj_set_size(sheet.bar, SHEET_WIDTH - ui_px(48), ui_px(4));
  lv_bar_set_range(sheet.bar, 0, 100);
  lv_obj_set_style_bg_color(sheet.bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sheet.bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(sheet.bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(sheet.bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(sheet.bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_margin_bottom(sheet.bar, ui_px(12), 0);
  sheet.list = lv_obj_create(sheet.card);
  lv_obj_remove_style_all(sheet.list);
  lv_obj_set_width(sheet.list, SHEET_LINE);
  lv_obj_set_flex_flow(sheet.list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(sheet.list, SHEET_ROW_GAP, 0);
  lv_obj_set_scroll_dir(sheet.list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(sheet.list, LV_SCROLLBAR_MODE_OFF);
  for (int i = 0; i < SHEET_ROWS; i++) {
    lv_obj_t *row = lv_obj_create(sheet.list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, SHEET_WIDTH - ui_px(48), SHEET_ROW_HEIGHT);
    lv_obj_set_style_radius(row, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row, ui_px(18), 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    sheet.labels[i] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
    lv_obj_align(sheet.labels[i], LV_ALIGN_LEFT_MID, 0, 0);
    sheet.rows[i] = row;
  }
}

static void rebuild(void) {
  entry_count = 0;
  if (active_tab == TAB_DELETED) {
    for (int i = 0; i < deleted_count; i++) add_deleted_entry(i);
    return;
  }
  for (int i = 0; i < data_count; i++) {
    if (!passes_filter(&data[i])) continue;
    if (in_folder && strcasecmp(data[i].title, folder_title)) continue;
    add_entry(i);
  }
  qsort(entries, (size_t)entry_count, sizeof entries[0], compare_entries);
  if (in_folder && entry_count == 0) close_folder();
}

static void add_deleted_entry(int index) {
  int at = entry_count++;
  while (at > 0 && deleted[entries[at - 1].index].deleted_at < deleted[index].deleted_at) {
    entries[at] = entries[at - 1];
    at--;
  }
  entries[at] = (struct entry){.index = index, .count = 1};
}

static void add_entry(int index) {
  const struct ui_recording *recording = &data[index];
  const int folder = !in_folder && title_total(index) > 1;
  for (int i = 0; folder && i < entry_count; i++) {
    struct entry *existing = &entries[i];
    if (!existing->folder || !same_title(&data[existing->index], recording)) continue;
    existing->count++;
    existing->unwatched += !recording->watched;
    existing->recording_now |= recording->recording_now;
    if (recording->start_time > existing->newest) {
      existing->newest = recording->start_time;
      existing->index = index;
    }
    if (recording->start_time < existing->oldest) existing->oldest = recording->start_time;
    if (recording->played_at > existing->played) existing->played = recording->played_at;
    return;
  }
  struct entry *entry = &entries[entry_count++];
  entry->folder = folder;
  entry->index = index;
  entry->count = 1;
  entry->unwatched = !recording->watched;
  entry->recording_now = recording->recording_now;
  entry->newest = recording->start_time;
  entry->oldest = recording->start_time;
  entry->played = recording->played_at;
  entry->pinned = folder ? recording->series_pinned
    : recording->pinned || (!in_folder && recording->series_pinned);
}

static int passes_filter(const struct ui_recording *recording) {
  return !unwatched_only || !recording->watched;
}

static int same_title(const struct ui_recording *a, const struct ui_recording *b) {
  return strcasecmp(a->title, b->title) == 0;
}

static int title_total(int index) {
  int total = 0;
  for (int i = 0; i < data_count && total < 2; i++) total += same_title(&data[i], &data[index]);
  return total;
}

static int compare_entries(const void *a, const void *b) {
  const struct entry *left = a;
  const struct entry *right = b;
  if (left->pinned != right->pinned) return right->pinned - left->pinned;
  return compare_order(left, right);
}

static int compare_order(const struct entry *left, const struct entry *right) {
  const enum sort_order order = in_folder && sort_order == SORT_TITLE ? SORT_OLDEST : sort_order;
  if (order == SORT_TITLE) {
    const int by_title = strcasecmp(data[left->index].title, data[right->index].title);
    if (by_title) return by_title;
  }
  if (order == SORT_LAST_WATCHED && left->played != right->played) {
    return left->played > right->played ? -1 : 1;
  }
  if (order == SORT_OLDEST) return left->oldest < right->oldest ? -1 : left->oldest > right->oldest;
  return left->newest > right->newest ? -1 : left->newest < right->newest;
}

static void entry_key(const struct entry *entry, char *out, size_t size) {
  const struct ui_recording *recording = recording_of(entry);
  if (entry->folder) snprintf(out, size, "folder:%s", recording->title);
  else recording_key(recording, out, size);
}

static const struct ui_recording *recording_of(const struct entry *entry) {
  return active_tab == TAB_DELETED ? &deleted[entry->index] : &data[entry->index];
}

static void recording_key(const struct ui_recording *recording, char *out, size_t size) {
  snprintf(out, size, "%s", recording->uuid[0] ? recording->uuid : recording->path);
}

static const char *episodes_word(int count) {
  return count == 1 ? "episode" : "episodes";
}

static const char *recordings_word(int count) {
  return count == 1 ? "recording" : "recordings";
}

static int folder_sheet_open(void) {
  return sheet_kind == SHEET_FOLDER || sheet_kind == SHEET_DELETE_FOLDER;
}

static void sheet_key(char *out, size_t size) {
  out[0] = 0;
  if (sheet_kind == SHEET_NONE || sheet_on_tab()) return;
  if (folder_sheet_open()) entry_key(&entries[sheet_target], out, size);
  else recording_key(sheet_recording(), out, size);
}

static const struct ui_recording *sheet_recording(void) {
  if (sheet_on_deleted()) return &deleted[sheet_target];
  return folder_sheet_open() ? &data[entries[sheet_target].index] : &data[sheet_target];
}

static int sheet_on_deleted(void) {
  return sheet_kind == SHEET_DELETED_ITEM || sheet_kind == SHEET_DELETE_NOW;
}

static int sheet_on_tab(void) {
  return sheet_kind == SHEET_DELETED_ALL || sheet_kind == SHEET_EMPTY_DELETED;
}

static void relocate_sheet(const char *key) {
  char candidate[UI_LONG_TEXT * 2];
  const int folder = folder_sheet_open();
  const struct ui_recording *list = sheet_on_deleted() ? deleted : data;
  const int count = folder ? entry_count : sheet_on_deleted() ? deleted_count : data_count;
  for (int i = 0; i < count; i++) {
    if (folder) entry_key(&entries[i], candidate, sizeof candidate);
    else recording_key(&list[i], candidate, sizeof candidate);
    if (strcmp(candidate, key)) continue;
    sheet_target = i;
    return;
  }
  close_sheet();
}

static void restore_selection(const char *key) {
  char candidate[UI_LONG_TEXT * 2];
  for (int i = 0; key[0] && i < entry_count; i++) {
    entry_key(&entries[i], candidate, sizeof candidate);
    if (strcmp(candidate, key)) continue;
    selected = i;
    return;
  }
  if (selected >= entry_count) selected = entry_count ? entry_count - 1 : 0;
}

static void render(void) {
  settle_focus();
  if (selected < top) top = selected;
  if (selected >= top + VISIBLE_ROWS) top = selected - VISIBLE_ROWS + 1;
  const int last_top = entry_count > VISIBLE_ROWS ? entry_count - VISIBLE_ROWS : 0;
  if (top > last_top) top = last_top;
  const int lit = page_focused && !tabs_focused;
  if (on_own_view()) lv_obj_add_flag(row_pool.holder, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(row_pool.holder, LV_OBJ_FLAG_HIDDEN);
  ui_row_pool_show_list(&row_pool, top, entry_count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int at = ui_row_pool_index(&row_pool, i);
    if (on_own_view() || at < 0 || at >= entry_count) {
      lv_obj_add_flag(rows[i].box, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(rows[i].box, LV_OBJ_FLAG_HIDDEN);
    render_row(&rows[i], &entries[at], lit && at == selected);
  }
  render_chrome();
  render_tabs();
  render_sheet();
  ui_scheduled_page_focus(page_focused && active_tab == TAB_SCHEDULED);
  ui_scheduled_focus(page_focused && active_tab == TAB_SCHEDULED && !tabs_focused);
  if (active_tab == TAB_MEDIA) ui_media_focus(lit);
}

static void render_row(struct row_widgets *row, const struct entry *entry, int focused) {
  lv_obj_add_flag(row->badge, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(row->chevron, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(row->progress, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(row->dot, LV_OBJ_FLAG_HIDDEN);
  ui_glyph_set(row->lock, UI_GLYPH_NONE, 0);
  show_damaged_mark(&row->damaged, 0);
  ui_rating_chip_set(row->chip, UI_RATING_NONE);
  lv_label_set_text(row->end, "");
  if (active_tab == TAB_DELETED) render_deleted_row(row, recording_of(entry));
  else if (entry->folder) render_folder_row(row, entry);
  else render_recording_row(row, &data[entry->index]);
  const int reserve = entry->folder ? FOLDER_RESERVE
    : protected_reserve(entry) + rating_reserve(row, entry);
  const int title_width = LINE_WIDTH - reserve - (entry->pinned ? PIN_SIZE + PIN_GAP : 0);
  place_row(row, title_width, entry->folder);
  ui_glyph_set(row->pin, entry->pinned ? UI_GLYPH_PIN : UI_GLYPH_NONE, 0);
  if (entry->pinned) place_pin(row, title_width);
  ui_style_row(row->box, focused);
}

static void render_folder_row(struct row_widgets *row, const struct entry *entry) {
  const struct ui_recording *newest = &data[entry->index];
  lv_label_set_text(row->title, newest->title);
  lv_obj_set_style_text_color(row->title, lv_color_hex(COLOUR_TEXT_1), 0);
  char day[UI_TEXT];
  format_day(entry->newest, day, sizeof day);
  char detail[UI_LONG_TEXT];
  snprintf(detail, sizeof detail, "%d %s · latest %s", entry->count, episodes_word(entry->count),
    day);
  lv_label_set_text(row->detail, detail);
  lv_obj_remove_flag(row->chevron, LV_OBJ_FLAG_HIDDEN);
  if (entry->recording_now) show_dot(row, COLOUR_RECORDING);
  if (!entry->unwatched) return;
  lv_label_set_text_fmt(row->badge_label, "%d new", entry->unwatched);
  lv_obj_remove_flag(row->badge, LV_OBJ_FLAG_HIDDEN);
}

static void render_recording_row(struct row_widgets *row, const struct ui_recording *recording) {
  const int episode = in_folder && recording->subtitle[0];
  char day[UI_TEXT];
  char detail[UI_LONG_TEXT * 2];
  char end[UI_LONG_TEXT];
  format_day(recording->start_time, day, sizeof day);
  lv_label_set_text(row->title, episode ? recording->subtitle : in_folder ? day : recording->title);
  lv_obj_set_style_text_color(row->title,
    lv_color_hex(recording->watched ? COLOUR_TEXT_2 : COLOUR_TEXT_1), 0);
  if (episode) snprintf(detail, sizeof detail, "%s · %s", day, recording->channel);
  else if (in_folder) snprintf(detail, sizeof detail, "%s", recording->channel);
  else if (recording->subtitle[0]) snprintf(detail, sizeof detail, "%s · %s", recording->subtitle, day);
  else snprintf(detail, sizeof detail, "%s · %s", recording->channel, day);
  lv_label_set_text(row->detail, detail);
  describe_end(recording, end, sizeof end);
  if (shows_damage(recording)) {
    char rest[UI_LONG_TEXT + 8];
    snprintf(rest, sizeof rest, " · %s", end);
    lv_label_set_text(row->end, rest);
    const int x = TEXT_X + LINE_WIDTH - text_width(rest, ui_fonts.meta) - damaged_mark_width();
    place_damaged_mark(&row->damaged, x, NOW_TOP);
    show_damaged_mark(&row->damaged, 1);
  } else lv_label_set_text(row->end, end);
  if (recording->protected) ui_glyph_set(row->lock, UI_GLYPH_LOCK, 0);
  ui_rating_chip_set(row->chip, locked_rating(recording));
  show_progress(row, recording);
  if (recording->recording_now) show_dot(row, COLOUR_RECORDING);
  else if (!recording->watched && !has_progress(recording)) show_dot(row, COLOUR_PRIMARY);
}

static void render_deleted_row(struct row_widgets *row, const struct ui_recording *recording) {
  char text[UI_LONG_TEXT * 2];
  char when[UI_TEXT];
  char length[UI_TEXT];
  lv_label_set_text(row->title, recording->title);
  lv_obj_set_style_text_color(row->title, lv_color_hex(COLOUR_TEXT_1), 0);
  format_day(recording->start_time, when, sizeof when);
  if (recording->subtitle[0]) {
    snprintf(text, sizeof text, "%s · %s", recording->subtitle, recording->channel);
  } else {
    snprintf(text, sizeof text, "%s · %s", recording->channel, when);
  }
  lv_label_set_text(row->detail, text);
  format_minutes(recording->duration_seconds, length, sizeof length);
  format_deleted_day(recording->deleted_at, when, sizeof when);
  snprintf(text, sizeof text, "Deleted%s%s · %s", when[0] ? " " : "", when, length);
  lv_label_set_text(row->end, text);
  if (recording->protected) ui_glyph_set(row->lock, UI_GLYPH_LOCK, 0);
}

static int rating_reserve(struct row_widgets *row, const struct entry *entry) {
  if (lv_obj_has_flag(row->chip, LV_OBJ_FLAG_HIDDEN)) return 0;
  lv_obj_update_layout(row->chip);
  const int width = lv_obj_get_width(row->chip);
  const int x = TEXT_X + LINE_WIDTH - protected_reserve(entry) - width;
  lv_obj_align(row->chip, LV_ALIGN_TOP_LEFT, x, NAME_TOP + ui_px(4));
  return width + LOCK_GAP;
}

static enum ui_rating locked_rating(const struct ui_recording *recording) {
  const struct ui_watch_subject subject = {0, ui_rating_checked(recording->rating), 0};
  const int locked = ui_parental_reason(ui_parental_current(), subject) == UI_LOCK_RATING;
  return locked ? subject.rating : UI_RATING_NONE;
}

static int protected_reserve(const struct entry *entry) {
  return recording_of(entry)->protected ? LOCK_SIZE + LOCK_GAP : 0;
}

static void describe_end(const struct ui_recording *recording, char *out, size_t size) {
  char length[UI_TEXT];
  if (recording->recording_now) {
    format_minutes(recording->duration_seconds, length, sizeof length);
    snprintf(out, size, "Recording · %s so far", length);
    return;
  }
  format_minutes(recording->duration_seconds, length, sizeof length);
  if (recording->watched) {
    snprintf(out, size, "Watched · %s", length);
    return;
  }
  if (!has_progress(recording)) {
    snprintf(out, size, "%s", length);
    return;
  }
  format_minutes(recording->duration_seconds - recording->position_seconds, length, sizeof length);
  snprintf(out, size, "%s left", length);
}

static void show_progress(struct row_widgets *row, const struct ui_recording *recording) {
  const int64_t planned = recording->stop_time - recording->start_time;
  if (recording->recording_now && planned > 0) {
    const int64_t elapsed = now_seconds() - recording->start_time;
    const int64_t percent = elapsed * 100 / planned;
    lv_bar_set_value(row->progress, percent < 2 ? 2 : percent > 100 ? 100 : (int32_t)percent,
      LV_ANIM_OFF);
    lv_obj_set_style_bg_color(row->progress, lv_color_hex(COLOUR_RECORDING), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(row->progress, lv_color_hex(COLOUR_RECORDING),
      LV_PART_INDICATOR | LV_STATE_USER_1);
    lv_obj_remove_flag(row->progress, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  if (recording->recording_now || recording->watched || !has_progress(recording)) return;
  lv_bar_set_value(row->progress, progress_percent(recording), LV_ANIM_OFF);
  lv_obj_set_style_bg_color(row->progress, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(row->progress, lv_color_hex(COLOUR_ON_PRIMARY),
    LV_PART_INDICATOR | LV_STATE_USER_1);
  lv_obj_remove_flag(row->progress, LV_OBJ_FLAG_HIDDEN);
}

static void show_dot(struct row_widgets *row, uint32_t colour) {
  const uint32_t on_focus = colour == COLOUR_PRIMARY ? COLOUR_ON_PRIMARY : colour;
  lv_obj_set_style_bg_color(row->dot, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_color(row->dot, lv_color_hex(on_focus), LV_STATE_USER_1);
  lv_obj_remove_flag(row->dot, LV_OBJ_FLAG_HIDDEN);
}

static void place_row(struct row_widgets *row, int title_width, int folder) {
  lv_obj_set_width(row->title, title_width);
  lv_obj_set_width(row->detail, folder ? title_width : DETAIL_WIDTH);
}

static void build_damaged_mark(struct damaged_mark *mark, lv_obj_t *parent) {
  mark->triangle = ui_glyph_create(parent, DAMAGED_SIZE);
  lv_obj_set_style_text_color(mark->triangle, lv_color_hex(COLOUR_WARNING), 0);
  lv_obj_set_style_text_color(mark->triangle, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  mark->word = ui_text(parent, ui_fonts.meta, COLOUR_WARNING, DAMAGED_WORD);
  show_damaged_mark(mark, 0);
}

static void show_damaged_mark(const struct damaged_mark *mark, int shown) {
  ui_glyph_set(mark->triangle, shown ? UI_GLYPH_WARNING : UI_GLYPH_NONE, 0);
  if (shown) lv_obj_remove_flag(mark->word, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(mark->word, LV_OBJ_FLAG_HIDDEN);
}

static void place_damaged_mark(const struct damaged_mark *mark, int x, int line_top) {
  const int baseline = line_top + lv_font_get_line_height(ui_fonts.meta) - ui_fonts.meta->base_line;
  lv_obj_align(mark->triangle, LV_ALIGN_TOP_LEFT, x, baseline - DAMAGED_RISE);
  lv_obj_align(mark->word, LV_ALIGN_TOP_LEFT, x + DAMAGED_SIZE + DAMAGED_GAP, line_top);
}

static int damaged_mark_width(void) {
  return DAMAGED_SIZE + DAMAGED_GAP + text_width(DAMAGED_WORD, ui_fonts.meta);
}

static int text_width(const char *text, const lv_font_t *font) {
  lv_point_t size;
  lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x;
}

static int shows_damage(const struct ui_recording *recording) {
  return recording->damaged && !recording->recording_now;
}

static void place_pin(struct row_widgets *row, int title_width) {
  const int text = text_width(lv_label_get_text(row->title), ui_fonts.section);
  const int width = text < title_width ? text : title_width;
  const int line = lv_font_get_line_height(ui_fonts.section);
  lv_obj_align(row->pin, LV_ALIGN_TOP_LEFT, TEXT_X + width + PIN_GAP,
    NAME_TOP + (line - PIN_SIZE) / 2);
}

static void render_chrome(void) {
  if (active_tab == TAB_MEDIA) {
    lv_obj_add_flag(disk_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sort_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(hint_bar, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(empty_label, "");
    return;
  }
  lv_obj_set_flag(disk_label, LV_OBJ_FLAG_HIDDEN, ui_scheduled_typing());
  if (active_tab == TAB_DELETED) {
    render_deleted_chrome();
    return;
  }
  const int recordings_tab = active_tab == TAB_RECORDINGS;
  if (in_folder) ui_breadcrumb_set(heading, "Recordings", folder_title);
  if (data_count && recordings_tab) lv_obj_remove_flag(sort_label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(sort_label, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text_fmt(sort_label, "%s · %s", sort_names[sort_order],
    unwatched_only ? "Unwatched" : "All");
  show_hint(green_hint, 1, "Sort");
  show_hint(yellow_hint, 1, unwatched_only ? "Show all" : "Unwatched");
  show_hint(search_hint, 1, "Search");
  if (!recordings_tab) lv_label_set_text(empty_label, "");
  else if (data_count == 0) lv_label_set_text(empty_label, "No recordings yet");
  else lv_label_set_text(empty_label, entry_count ? "" : "You’re all caught up");
  if (data_count && recordings_tab) lv_obj_remove_flag(hint_bar, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(hint_bar, LV_OBJ_FLAG_HIDDEN);
  render_red_hint();
  if (list_has_focus() && entry_count) lv_obj_remove_flag(options_hint, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(options_hint, LV_OBJ_FLAG_HIDDEN);
  ui_page_hint_fit(page_hint, entry_count, VISIBLE_ROWS);
}

static void render_deleted_chrome(void) {
  char total[UI_TEXT];
  describe_deleted_total(total, sizeof total);
  lv_label_set_text(sort_label, total);
  lv_label_set_text(empty_label, "");
  lv_obj_remove_flag(sort_label, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(hint_bar, LV_OBJ_FLAG_HIDDEN);
  show_hint(red_hint, page_focused, tabs_focused ? "Empty Deleted" : "Delete now");
  show_hint(green_hint, page_focused, tabs_focused ? "Restore all" : "Restore");
  show_hint(yellow_hint, 0, "");
  show_hint(options_hint, page_focused && sheet_kind == SHEET_NONE, "Options");
  show_hint(search_hint, 0, "Search");
  ui_page_hint_fit(page_hint, entry_count, VISIBLE_ROWS);
}

static void show_hint(lv_obj_t *hint, int shown, const char *text) {
  if (!shown) {
    lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(hint, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lv_obj_get_child(hint, 1), text);
}

static int list_has_focus(void) {
  return page_focused && !tabs_focused && sheet_kind == SHEET_NONE;
}

static void build_tabs(void) {
  tab_track = ui_tab_track(panel, TAB_COUNT, tab_boxes, tab_labels);
}

static void render_tabs(void) {
  const int scheduled_away = active_tab == TAB_SCHEDULED &&
    (ui_scheduled_in_folder() || ui_scheduled_typing());
  const int in_media = active_tab == TAB_MEDIA && ui_media_in_folder();
  const int visible = !in_folder && !scheduled_away && !in_media;
  if (!visible) {
    lv_obj_add_flag(tab_track, LV_OBJ_FLAG_HIDDEN);
    if (in_folder) lv_obj_remove_flag(heading, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(heading, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(tab_track, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(heading, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < TAB_COUNT; i++) style_tab(i);
}

static void style_tab(int index) {
  const int active = index == (int)active_tab;
  const int lit = active && tabs_focused && page_focused;
  ui_tab_style(tab_boxes[index], tab_labels[index], active, lit);
  if (index == TAB_RECORDINGS) {
    lv_label_set_text(tab_labels[index], "Recordings");
    return;
  }
  if (index == TAB_MEDIA) {
    lv_label_set_text(tab_labels[index], "Your media");
    return;
  }
  if (index == TAB_DELETED) {
    lv_label_set_text_fmt(tab_labels[index], "Deleted  %d", deleted_count);
    if (tab_visible(index)) lv_obj_remove_flag(tab_boxes[index], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(tab_boxes[index], LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const int count = ui_scheduled_count();
  if (count) lv_label_set_text_fmt(tab_labels[index], "Scheduled  %d", count);
  else lv_label_set_text(tab_labels[index], "Scheduled");
}

static enum choice red_action(void) {
  if (tabs_focused || active_tab != TAB_RECORDINGS || !entry_count || entries[selected].folder) {
    return CHOICE_NONE;
  }
  return data[entries[selected].index].recording_now ? CHOICE_STOP : CHOICE_DELETE;
}

static void render_red_hint(void) {
  const enum choice action = red_action();
  show_hint(red_hint, action != CHOICE_NONE, action == CHOICE_STOP ? "Stop" : "Delete");
}

static void move_selection(int delta) {
  if (delta < 0 && selected == 0 && !in_folder) {
    tabs_focused = 1;
    return;
  }
  selected = ui_step_row(selected, entry_count, delta);
  ui_row_pool_glide(&row_pool);
}

static void page_selection(int step) {
  if (step < 0 && selected == 0) {
    tabs_focused = !in_folder;
    return;
  }
  const struct ui_page_spot spot = ui_page_turn((struct ui_page_spot){selected, top}, entry_count,
    VISIBLE_ROWS, step);
  selected = spot.row;
  top = spot.top;
  ui_row_pool_glide(&row_pool);
}

static void open_folder(const struct entry *entry) {
  entry_key(entry, parent_key, sizeof parent_key);
  snprintf(folder_title, sizeof folder_title, "%s", data[entry->index].title);
  in_folder = 1;
  selected = 0;
  top = 0;
  rebuild();
}

static void close_folder(void) {
  in_folder = 0;
  top = 0;
  rebuild();
  restore_selection(parent_key);
}

static int focused_folder(void) {
  return entry_count && entries[selected].folder;
}

static void activate_entry(void) {
  if (!entry_count) return;
  if (active_tab == TAB_DELETED) {
    open_options();
    return;
  }
  const struct entry *entry = &entries[selected];
  if (entry->folder) {
    open_folder(entry);
    return;
  }
  const struct ui_recording *recording = &data[entry->index];
  if (!has_progress(recording) || recording->watched) {
    ui_watch_recording(entry->index, UI_RECORDING_PLAY);
    return;
  }
  static const enum choice resume[] = {CHOICE_CONTINUE, CHOICE_RESTART};
  open_sheet(SHEET_RESUME, entry->index, resume, 2);
}

static void open_options(void) {
  if (!entry_count) return;
  const struct entry *entry = &entries[selected];
  if (active_tab == TAB_DELETED) {
    static const enum choice deleted_choices[] = {CHOICE_RESTORE, CHOICE_DELETE_NOW};
    open_sheet(SHEET_DELETED_ITEM, entry->index, deleted_choices, 2);
    return;
  }
  if (entry->folder) {
    enum choice choices[5];
    int count = 0;
    choices[count++] = CHOICE_OPEN;
    if (ui_up_next_first(data, data_count, entry->index, 1) >= 0) {
      choices[count++] = CHOICE_PLAY_ALL;
    }
    choices[count++] = entry->unwatched ? CHOICE_FOLDER_MARK_WATCHED : CHOICE_FOLDER_MARK_UNWATCHED;
    choices[count++] = entry->pinned ? CHOICE_UNPIN_FOLDER : CHOICE_PIN_FOLDER;
    if (folder_members(selected, 1, NULL)) choices[count++] = CHOICE_FOLDER_DELETE;
    open_sheet(SHEET_FOLDER, selected, choices, count);
    return;
  }
  const struct ui_recording *recording = &data[entry->index];
  enum choice choices[6];
  int count = 0;
  const int resumable = has_progress(recording) && !recording->watched;
  if (resumable) choices[count++] = CHOICE_CONTINUE;
  choices[count++] = resumable ? CHOICE_RESTART : CHOICE_PLAY;
  choices[count++] = recording->watched ? CHOICE_MARK_UNWATCHED : CHOICE_MARK_WATCHED;
  choices[count++] = entry->pinned ? CHOICE_UNPIN : CHOICE_PIN;
  choices[count++] = recording->protected ? CHOICE_UNPROTECT : CHOICE_PROTECT;
  choices[count++] = recording->recording_now ? CHOICE_STOP : CHOICE_DELETE;
  open_sheet(SHEET_RECORDING, entry->index, choices, count);
  if (shows_damage(recording)) {
    ui_request_recording(entry->index, UI_RECORDING_FIND_NEXT_AIRING);
  }
}

static void deleted_colour_key(enum ui_key key) {
  if (!page_focused || key == UI_KEY_YELLOW || !entry_count) return;
  if (tabs_focused && key == UI_KEY_RED) confirm_empty_deleted();
  if (tabs_focused && key == UI_KEY_GREEN) restore_all_deleted();
  if (tabs_focused) return;
  if (key == UI_KEY_RED) confirm_delete_now(entries[selected].index);
  if (key == UI_KEY_GREEN) ui_request_deleted(entries[selected].index, UI_RECORDING_RESTORE);
}

static void open_deleted_options(void) {
  static const enum choice choices[] = {CHOICE_RESTORE_ALL, CHOICE_EMPTY_DELETED};
  open_sheet(SHEET_DELETED_ALL, 0, choices, 2);
}

static void confirm_empty_deleted(void) {
  static const enum choice confirm[] = {CHOICE_CANCEL, CHOICE_CONFIRM_EMPTY_DELETED};
  open_sheet(SHEET_EMPTY_DELETED, 0, confirm, 2);
}

static void confirm_delete_now(int target) {
  static const enum choice confirm[] = {CHOICE_CANCEL, CHOICE_CONFIRM_DELETE_NOW};
  open_sheet(SHEET_DELETE_NOW, target, confirm, 2);
}

static void restore_all_deleted(void) {
  const int count = deleted_count;
  for (int i = 0; i < count; i++) ui_request_deleted(i, UI_RECORDING_RESTORE);
  char message[UI_TEXT];
  snprintf(message, sizeof message, "%d %s restored", count, recordings_word(count));
  ui_show_message(message);
}

static void delete_deleted(int target) {
  doomed_count = 0;
  add_doomed(&deleted[target]);
  delete_doomed_after_pin(1);
}

static void empty_deleted(void) {
  doomed_count = 0;
  for (int i = 0; i < deleted_count; i++) add_doomed(&deleted[i]);
  delete_doomed_after_pin(1);
}

static void delete_for_good(int target) {
  doomed_count = 0;
  add_doomed(&data[target]);
  delete_doomed_after_pin(0);
}

static void delete_folder_for_good(int target) {
  int members[MAX_RECORDINGS];
  const int count = folder_members(target, 1, members);
  doomed_count = 0;
  for (int i = 0; i < count; i++) add_doomed(&data[members[i]]);
  delete_doomed_after_pin(0);
}

static void add_doomed(const struct ui_recording *recording) {
  if (!recording->uuid[0]) return;
  snprintf(doomed[doomed_count++], sizeof doomed[0], "%s", recording->uuid);
}

static void delete_doomed_after_pin(int in_deleted) {
  doomed_in_deleted = in_deleted;
  if (ui_settings_lock_on()) ui_pin_open(UI_PIN_DELETE_FOR_GOOD, delete_doomed);
  else delete_doomed(1);
}

static void delete_doomed(int passed) {
  const int count = passed ? doomed_count : 0;
  for (int i = 0; i < count; i++) {
    const int index = doomed_in_deleted ? index_of_uuid(doomed[i], deleted, deleted_count)
      : index_of_uuid(doomed[i], data, data_count);
    if (index < 0) continue;
    if (doomed_in_deleted) ui_request_deleted(index, UI_RECORDING_DELETE_NOW);
    else ui_request_recording(index, UI_RECORDING_DELETE_NOW);
  }
  doomed_count = 0;
}

static int index_of_uuid(const char *uuid, const struct ui_recording *list, int count) {
  for (int i = 0; i < count; i++) {
    if (!strcmp(list[i].uuid, uuid)) return i;
  }
  return -1;
}

static void open_sheet(enum sheet_kind kind, int target, const enum choice *choices, int count) {
  sheet_kind = kind;
  sheet_target = target;
  sheet_count = count > SHEET_ROWS ? SHEET_ROWS : count;
  memcpy(sheet_choices, choices, sizeof choices[0] * (size_t)sheet_count);
  sheet_selected = 0;
  lv_obj_scroll_to_y(sheet.list, 0, LV_ANIM_OFF);
}

static void close_sheet(void) {
  sheet_kind = SHEET_NONE;
  if (sheet.backdrop) lv_obj_add_flag(sheet.backdrop, LV_OBJ_FLAG_HIDDEN);
}

static void render_sheet(void) {
  if (sheet_kind == SHEET_NONE) {
    lv_obj_add_flag(sheet.backdrop, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const int folder_sheet = folder_sheet_open();
  const struct ui_recording *recording = sheet_recording();
  char title[UI_LONG_TEXT * 2];
  char detail[UI_LONG_TEXT * 2];
  snprintf(title, sizeof title, "%s", recording->title);
  describe_recording(recording, 0, detail, sizeof detail);
  if (recording->subtitle[0]) {
    char day[UI_TEXT];
    format_day(recording->start_time, day, sizeof day);
    snprintf(detail, sizeof detail, "%s · %s", recording->subtitle, day);
  }
  const int deletable = folder_sheet ? folder_members(sheet_target, 1, NULL) : 0;
  if (folder_sheet) {
    const struct entry *folder = &entries[sheet_target];
    snprintf(detail, sizeof detail, "%d %s", folder->count, episodes_word(folder->count));
    if (folder->unwatched) {
      snprintf(detail + strlen(detail), sizeof detail - strlen(detail), " · %d new",
        folder->unwatched);
    }
  }
  char size[UI_TEXT];
  format_size(recording->size_bytes, size, sizeof size);
  if (sheet_kind == SHEET_DELETE) {
    snprintf(title, sizeof title, keep_deleted ? "Move to Deleted?" : "Delete this recording?");
    snprintf(detail, sizeof detail, "%s%s%s%s", recording->title,
      recording->subtitle[0] ? " · " : "", recording->subtitle, size);
  }
  if (sheet_kind == SHEET_STOP) {
    snprintf(title, sizeof title, "End recording?");
    snprintf(detail, sizeof detail, "%s · %s", recording->title, recording->channel);
  }
  if (sheet_kind == SHEET_DELETE_FOLDER) {
    snprintf(title, sizeof title, keep_deleted ? "Move %d %s to Deleted?" : "Delete %d %s?",
      deletable, episodes_word(deletable));
    snprintf(detail, sizeof detail, "%s of %s%s",
      unwatched_only ? "Unwatched episodes" : "Every episode", recording->title,
      keep_deleted ? "" : ". This can’t be undone.");
  }
  if (sheet_kind == SHEET_DELETED_ITEM) {
    char when[UI_TEXT];
    format_deleted_day(recording->deleted_at, when, sizeof when);
    snprintf(detail, sizeof detail, "%s", recording->subtitle);
    if (!detail[0]) {
      char day[UI_TEXT];
      format_day(recording->start_time, day, sizeof day);
      snprintf(detail, sizeof detail, "%s · %s", recording->channel, day);
    }
    if (when[0]) snprintf(detail + strlen(detail), sizeof detail - strlen(detail),
      " · deleted %s", when);
  }
  if (sheet_kind == SHEET_DELETE_NOW) {
    snprintf(title, sizeof title, "Delete now?");
    snprintf(detail, sizeof detail, "%s%s. This can’t be undone.", recording->title, size);
  }
  if (sheet_on_tab()) {
    char total[UI_TEXT];
    describe_deleted_total(total, sizeof total);
    const int emptying = sheet_kind == SHEET_EMPTY_DELETED;
    snprintf(title, sizeof title, emptying ? "Empty Deleted?" : "Deleted");
    snprintf(detail, sizeof detail, "%s%s", total, emptying ? ". This can’t be undone." : "");
  }
  lv_label_set_text(sheet.title, title);
  show_damaged_detail(sheet_kind == SHEET_RECORDING ? recording : NULL, detail, sizeof detail);
  lv_label_set_text(sheet.detail, detail);
  const int stopping = sheet_kind == SHEET_STOP;
  lv_obj_set_flag(sheet.note, LV_OBJ_FLAG_HIDDEN, !stopping);
  lv_obj_set_style_pad_bottom(sheet.detail, stopping ? 0 : ui_px(10), 0);
  lv_obj_set_height(sheet.detail, lv_font_get_line_height(ui_fonts.meta) + (stopping ? 0 : ui_px(10)));
  const int show_bar = sheet_kind == SHEET_RESUME ||
    (sheet_kind == SHEET_RECORDING && has_progress(recording) && !recording->watched);
  if (show_bar) {
    lv_bar_set_value(sheet.bar, progress_percent(recording), LV_ANIM_OFF);
    lv_obj_remove_flag(sheet.bar, LV_OBJ_FLAG_HIDDEN);
    char position[UI_TEXT];
    format_position(recording->position_seconds, position, sizeof position);
    snprintf(continue_text, sizeof continue_text, "Continue from %s", position);
  } else {
    lv_obj_add_flag(sheet.bar, LV_OBJ_FLAG_HIDDEN);
  }
  if (folder_sheet) {
    snprintf(delete_folder_text, sizeof delete_folder_text, "Delete %d %s", deletable,
      episodes_word(deletable));
  }
  for (int i = 0; i < SHEET_ROWS; i++) {
    if (i >= sheet_count) {
      lv_obj_add_flag(sheet.rows[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(sheet.rows[i], LV_OBJ_FLAG_HIDDEN);
    style_choice(i, i == sheet_selected, sheet_choices[i]);
  }
  lv_obj_remove_flag(sheet.backdrop, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(sheet.backdrop);
  fit_sheet_list();
  ui_scroll_row_into_view(sheet.list, sheet.rows[sheet_selected]);
}

static void show_damaged_detail(const struct ui_recording *recording, char *detail, size_t size) {
  const int shown = recording && shows_damage(recording);
  show_damaged_mark(&sheet.damaged, shown);
  lv_obj_set_style_pad_left(sheet.detail, shown ? damaged_mark_width() : 0, 0);
  if (!shown) return;
  char rest[UI_LONG_TEXT * 2];
  snprintf(rest, sizeof rest, "%s", detail);
  snprintf(detail, size, " · %s", rest);
  place_damaged_mark(&sheet.damaged, -damaged_mark_width(), 0);
}

static void fit_sheet_list(void) {
  const int shown = sheet_count < SHEET_SHOWN_ROWS ? sheet_count : SHEET_SHOWN_ROWS;
  lv_obj_set_height(sheet.list, shown * (SHEET_ROW_HEIGHT + SHEET_ROW_GAP) - SHEET_ROW_GAP);
}

static void style_choice(int slot, int focused, enum choice picked) {
  const char *text = choice_names[picked];
  if (picked == CHOICE_CONTINUE) text = continue_text;
  if (picked == CHOICE_RECORD_NEXT_AIRING) text = next_airing_text;
  if (picked == CHOICE_FOLDER_DELETE || picked == CHOICE_CONFIRM_FOLDER_DELETE) {
    text = delete_folder_text;
  }
  lv_label_set_text(sheet.labels[slot], text);
  const int destructive = picked == CHOICE_DELETE || picked == CHOICE_CONFIRM_DELETE ||
    picked == CHOICE_FOLDER_DELETE || picked == CHOICE_CONFIRM_FOLDER_DELETE ||
    picked == CHOICE_STOP || picked == CHOICE_CONFIRM_STOP ||
    picked == CHOICE_DELETE_NOW || picked == CHOICE_CONFIRM_DELETE_NOW ||
    picked == CHOICE_EMPTY_DELETED || picked == CHOICE_CONFIRM_EMPTY_DELETED;
  const uint32_t resting = destructive ? COLOUR_RECORDING : COLOUR_TEXT_1;
  lv_obj_set_style_bg_color(sheet.rows[slot],
    lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
  lv_obj_set_style_text_color(sheet.labels[slot],
    lv_color_hex(focused ? COLOUR_ON_PRIMARY : resting), 0);
}

static int sheet_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) close_sheet();
  if (key == UI_KEY_UP) sheet_selected = ui_step_row(sheet_selected, sheet_count, -1);
  if (key == UI_KEY_DOWN) sheet_selected = ui_step_row(sheet_selected, sheet_count, 1);
  if (key == UI_KEY_OK) choose(sheet_choices[sheet_selected]);
  render();
  return 1;
}

static void choose(enum choice picked) {
  const int target = sheet_target;
  close_sheet();
  if (picked == CHOICE_CONTINUE) ui_watch_recording(target, UI_RECORDING_CONTINUE);
  if (picked == CHOICE_RESTART || picked == CHOICE_PLAY) {
    ui_watch_recording(target, UI_RECORDING_PLAY);
  }
  if (picked == CHOICE_OPEN) open_folder(&entries[target]);
  if (picked == CHOICE_MARK_WATCHED) ui_request_recording(target, UI_RECORDING_MARK_WATCHED);
  if (picked == CHOICE_MARK_UNWATCHED) ui_request_recording(target, UI_RECORDING_MARK_UNWATCHED);
  if (picked == CHOICE_CONFIRM_STOP) ui_request_recording(target, UI_RECORDING_STOP);
  if (picked == CHOICE_PROTECT) ui_request_recording(target, UI_RECORDING_PROTECT);
  if (picked == CHOICE_UNPROTECT) ui_request_recording(target, UI_RECORDING_UNPROTECT);
  if (picked == CHOICE_STOP) {
    static const enum choice confirm[] = {CHOICE_KEEP_RECORDING, CHOICE_CONFIRM_STOP};
    open_sheet(SHEET_STOP, target, confirm, 2);
  }
  if (picked == CHOICE_CONFIRM_DELETE) delete_for_good(target);
  if (picked == CHOICE_MOVE_TO_DELETED) ui_request_recording(target, UI_RECORDING_DELETE);
  if (picked == CHOICE_PLAY_ALL) play_all(entries[target].index);
  if (picked == CHOICE_PIN) ui_request_recording(target, UI_RECORDING_PIN);
  if (picked == CHOICE_UNPIN) unpin(target);
  if (picked == CHOICE_RECORD_NEXT_AIRING) {
    ui_request_recording(target, UI_RECORDING_RECORD_NEXT_AIRING);
  }
  if (picked == CHOICE_PIN_FOLDER) {
    ui_request_recording(entries[target].index, UI_RECORDING_PIN_SERIES);
  }
  if (picked == CHOICE_UNPIN_FOLDER) {
    ui_request_recording(entries[target].index, UI_RECORDING_UNPIN_SERIES);
  }
  if (picked == CHOICE_RESTORE) ui_request_deleted(target, UI_RECORDING_RESTORE);
  if (picked == CHOICE_DELETE_NOW) confirm_delete_now(target);
  if (picked == CHOICE_CONFIRM_DELETE_NOW) delete_deleted(target);
  if (picked == CHOICE_RESTORE_ALL) restore_all_deleted();
  if (picked == CHOICE_EMPTY_DELETED) confirm_empty_deleted();
  if (picked == CHOICE_CONFIRM_EMPTY_DELETED) empty_deleted();
  if (picked == CHOICE_FOLDER_MARK_WATCHED) for_each_in_folder(target, UI_RECORDING_MARK_WATCHED);
  if (picked == CHOICE_FOLDER_MARK_UNWATCHED) {
    for_each_in_folder(target, UI_RECORDING_MARK_UNWATCHED);
  }
  if (picked == CHOICE_CONFIRM_FOLDER_DELETE) delete_folder_for_good(target);
  if (picked == CHOICE_MOVE_FOLDER_TO_DELETED) for_each_in_folder(target, UI_RECORDING_DELETE);
  if (picked == CHOICE_DELETE) {
    const enum choice confirm[] = {CHOICE_CANCEL,
      keep_deleted ? CHOICE_MOVE_TO_DELETED : CHOICE_CONFIRM_DELETE};
    open_sheet(SHEET_DELETE, target, confirm, 2);
  }
  if (picked == CHOICE_FOLDER_DELETE) {
    const enum choice confirm[] = {CHOICE_CANCEL,
      keep_deleted ? CHOICE_MOVE_FOLDER_TO_DELETED : CHOICE_CONFIRM_FOLDER_DELETE};
    open_sheet(SHEET_DELETE_FOLDER, target, confirm, 2);
  }
}

static void unpin(int target) {
  ui_request_recording(target, UI_RECORDING_UNPIN);
  if (!in_folder) ui_request_recording(target, UI_RECORDING_UNPIN_SERIES);
}

static void play_all(int target) {
  const int unwatched = ui_up_next_first(data, data_count, target, 0);
  const int first = unwatched >= 0 ? unwatched : ui_up_next_first(data, data_count, target, 1);
  if (first < 0) return;
  const int resumes = has_progress(&data[first]) && !data[first].watched;
  ui_up_next_play_all(data[first].uuid, unwatched < 0);
  ui_watch_recording(first, resumes ? UI_RECORDING_CONTINUE : UI_RECORDING_PLAY);
}

static void for_each_in_folder(int target, enum ui_recording_action action) {
  int members[MAX_RECORDINGS];
  const int deleting = action == UI_RECORDING_DELETE;
  const int count = folder_members(target, deleting, members);
  for (int i = 0; i < count; i++) ui_request_recording(members[i], action);
}

static int folder_members(int target, int deletable_only, int *members) {
  int count = 0;
  const struct ui_recording *sample = &data[entries[target].index];
  for (int i = 0; i < data_count; i++) {
    const struct ui_recording *recording = &data[i];
    if (!same_title(recording, sample) || !passes_filter(recording)) continue;
    if (deletable_only && recording->recording_now) continue;
    if (members) members[count] = i;
    count++;
  }
  return count;
}

static void cycle_sort(void) {
  sort_order = (enum sort_order)((sort_order + 1) % SORT_COUNT);
  rebuild();
  selected = 0;
  top = 0;
  ui_sort_changed();
}

void ui_recordings_set_sort(int order) {
  if (order < 0 || order >= SORT_COUNT) return;
  sort_order = (enum sort_order)order;
  if (panel) rebuild();
}

int ui_recordings_sort(void) {
  return sort_order;
}

static void toggle_filter(void) {
  unwatched_only = !unwatched_only;
  rebuild();
  selected = 0;
  top = 0;
}

static int has_progress(const struct ui_recording *recording) {
  return recording->position_seconds > 0 && recording->duration_seconds > 0;
}

static int progress_percent(const struct ui_recording *recording) {
  if (recording->duration_seconds <= 0) return 0;
  const int percent = (int)(100LL * recording->position_seconds / recording->duration_seconds);
  return percent < 2 ? 2 : percent > 100 ? 100 : percent;
}

static void format_day(int64_t start, char *out, size_t size) {
  const time_t when = (time_t)start;
  const time_t now = (time_t)now_seconds();
  struct tm local;
  struct tm today;
  localtime_r(&when, &local);
  localtime_r(&now, &today);
  const int same_year = local.tm_year == today.tm_year;
  const int days_ago = today.tm_yday - local.tm_yday;
  if (same_year && days_ago == 0) {
    snprintf(out, size, "Today");
    return;
  }
  if (same_year && days_ago == 1) {
    snprintf(out, size, "Yesterday");
    return;
  }
  strftime(out, size, same_year ? "%A %-d %B" : "%-d %B %Y", &local);
}

static void describe_deleted_total(char *out, size_t size) {
  int64_t bytes = 0;
  for (int i = 0; i < deleted_count; i++) bytes += deleted[i].size_bytes;
  char total[UI_TEXT];
  format_size(bytes, total, sizeof total);
  snprintf(out, size, "%d %s%s", deleted_count, recordings_word(deleted_count), total);
}

static void format_deleted_day(int64_t when, char *out, size_t size) {
  out[0] = 0;
  if (when <= 0) return;
  const int64_t now = now_seconds();
  const int64_t days_ago = local_day(now) - local_day(when);
  const time_t at = (time_t)when;
  const time_t today = (time_t)now;
  struct tm local;
  struct tm current;
  localtime_r(&at, &local);
  localtime_r(&today, &current);
  if (days_ago <= 0) snprintf(out, size, "today");
  else if (days_ago == 1) snprintf(out, size, "yesterday");
  else if (days_ago < WEEKDAY_NAME_DAYS) strftime(out, size, "%A", &local);
  else strftime(out, size, local.tm_year == current.tm_year ? "%-d %B" : "%-d %B %Y", &local);
}

static int64_t local_day(int64_t when) {
  const time_t at = (time_t)when;
  struct tm local;
  localtime_r(&at, &local);
  return (when + local.tm_gmtoff) / DAY_SECONDS;
}

static int64_t now_seconds(void) {
  return clock_now ? clock_now : (int64_t)time(NULL);
}

static void format_length(int seconds, char *out, size_t size) {
  const int minutes = (seconds + 30) / 60;
  if (minutes >= 60 && minutes % 60) snprintf(out, size, "%dh %d min", minutes / 60, minutes % 60);
  else if (minutes >= 60) snprintf(out, size, "%dh", minutes / 60);
  else snprintf(out, size, "%d min", minutes < 1 ? 1 : minutes);
}

static void format_minutes(int seconds, char *out, size_t size) {
  const int minutes = (seconds + 30) / 60;
  if (minutes >= 60 && minutes % 60) snprintf(out, size, "%dh %d min", minutes / 60, minutes % 60);
  else if (minutes >= 60) snprintf(out, size, "%dh", minutes / 60);
  else snprintf(out, size, "%d min", minutes < 1 ? 1 : minutes);
}

static void format_position(int seconds, char *out, size_t size) {
  const int hours = seconds / 3600;
  const int minutes = seconds / 60 % 60;
  if (hours) snprintf(out, size, "%d:%02d:%02d", hours, minutes, seconds % 60);
  else snprintf(out, size, "%d:%02d", minutes, seconds % 60);
}

static void format_size(int64_t bytes, char *out, size_t size) {
  if (bytes <= 0) {
    out[0] = 0;
    return;
  }
  const double gigabytes = (double)bytes / 1e9;
  if (gigabytes >= 1) snprintf(out, size, " · %.1fGB", gigabytes);
  else snprintf(out, size, " · %.0fMB", (double)bytes / 1e6);
}

static void describe_recording(const struct ui_recording *recording, int in_folder_view,
  char *out, size_t size) {
  char day[UI_TEXT];
  char length[UI_TEXT];
  format_day(recording->start_time, day, sizeof day);
  format_length(recording->duration_seconds, length, sizeof length);
  if (recording->recording_now) {
    snprintf(out, size, "Recording now · %s · %s so far", recording->channel, length);
    return;
  }
  if (in_folder_view && recording->subtitle[0]) {
    snprintf(out, size, "%s · %s · %s", day, length, recording->channel);
    return;
  }
  if (in_folder_view) {
    snprintf(out, size, "%s · %s", recording->channel, length);
    return;
  }
  if (recording->subtitle[0]) {
    snprintf(out, size, "%s · %s · %s", recording->subtitle, day, length);
    return;
  }
  snprintf(out, size, "%s · %s · %s", recording->channel, day, length);
}

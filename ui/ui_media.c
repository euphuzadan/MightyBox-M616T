#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_media_internal.h"

#define ROW_HEIGHT RECORDINGS_ROW_HEIGHT
#define ROW_GAP RECORDINGS_ROW_GAP
#define ROW_WIDTH (CONTENT_WIDTH - ui_px(8))
#define ROW_PAD ui_px(20)
#define ROW_SLOTS (RECORDINGS_ROWS + UI_ROW_POOL_SPARE)
#define ICON_SIZE ui_px(32)
#define ICON_X ui_px(2)
#define TEXT_X ui_px(54)
#define LINE_WIDTH (CONTENT_WIDTH - ui_px(60) - TEXT_X)
#define END_WIDTH (LINE_WIDTH / 3)
#define DETAIL_WIDTH (LINE_WIDTH - END_WIDTH - ui_px(24))
#define BAR_WIDTH ui_px(442)
#define HEADING_Y ui_px(14)
#define HEADING_WIDTH (CONTENT_WIDTH - ui_px(300))
#define PARENT_WIDTH ui_px(240)
#define FOLDER_WIDTH (HEADING_WIDTH - PARENT_WIDTH - ui_px(50))
#define GRID_COLUMNS 5
#define GRID_ROWS 3
#define GRID_SLOT_ROWS (GRID_ROWS + UI_ROW_POOL_SPARE)
#define GRID_CELLS (GRID_SLOT_ROWS * GRID_COLUMNS)
#define TILE_WIDTH ui_px(170)
#define TILE_HEIGHT ui_px(128)
#define TILE_STEP ui_px(183)
#define TILE_GAP ui_px(19)
#define TILE_RADIUS ui_px(8)
#define GRID_DROP ui_px(2)
#define RING_WIDTH ui_px(4)
#define RING_GAP ui_px(3)
#define LEVEL_LIMIT 24
#define SLOW_LIST_MS 500
#define MESSAGE_MS 5000
#define NOTE_GAP ui_px(18)
#define EMPTY_TITLE_HEIGHT ui_px(32)

enum sheet_kind {
  SHEET_NONE, SHEET_RESUME, SHEET_FOLDER, SHEET_FILE, SHEET_PROBLEM, SHEET_UNREADABLE, SHEET_AWAY,
};

enum choice {
  CHOICE_CLOSE, CHOICE_CONTINUE, CHOICE_RESTART, CHOICE_PLAY, CHOICE_OPEN, CHOICE_PLAY_ALL,
  CHOICE_SHUFFLE,
};

enum list_purpose { LIST_FOLDER, LIST_PLAY_ALL, LIST_SHUFFLE };

struct level {
  char path[UI_MEDIA_PATH];
  char title[UI_LONG_TEXT];
  int selected;
  int top;
};

struct media_row {
  lv_obj_t *box;
  lv_obj_t *icon;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *end;
  lv_obj_t *chevron;
  lv_obj_t *progress;
  lv_obj_t *spinner;
};

struct tile {
  lv_obj_t *box;
  lv_obj_t *image;
  lv_obj_t *icon;
};

struct thumb {
  int index;
  unsigned request;
  int failed;
  uint32_t *pixels;
  lv_image_dsc_t image;
};

struct queue {
  const struct ui_media_shelf *shelf;
  int *order;
  int count;
  int at;
};

static struct ui_media_handlers handlers;
static unsigned newest_request;
static lv_obj_t *view;
static lv_obj_t *heading;
static lv_obj_t *sort_label;
static struct ui_row_pool list_pool;
static struct media_row rows[ROW_SLOTS];
static struct ui_row_pool grid_pool;
static struct tile tiles[GRID_CELLS];
static struct thumb thumbs[GRID_CELLS];
static lv_obj_t *note_label;
static lv_obj_t *empty_folder;
static lv_obj_t *wait_row;
static lv_obj_t *wait_spinner;
static lv_obj_t *wait_label;
static lv_obj_t *steps;
static lv_obj_t *hint_bar;
static lv_obj_t *green_hint;
static lv_obj_t *red_hint;
static lv_obj_t *options_hint;
static lv_obj_t *page_hint;
static struct ui_media_place places[UI_MEDIA_PLACE_LIMIT];
static int place_count;
static int scanning;
static struct level levels[LEVEL_LIMIT];
static int depth;
static char place_id[UI_MEDIA_PLACE_ID];
static struct ui_media_shelf shelf;
static struct ui_media_shelf gathered;
static enum ui_media_order list_order;
static int shown;
static int lit;
static int selected;
static int top;
static unsigned list_request;
static enum list_purpose list_purpose;
static char list_folder[UI_MEDIA_PATH];
static int list_waiting;
static int list_slow;
static int list_failed;
static lv_timer_t *slow_timer;
static unsigned details_request;
static char gathering_title[UI_LONG_TEXT];
static enum sheet_kind sheet_kind;
static enum choice sheet_choices[UI_MEDIA_SHEET_ROWS];
static struct queue queue;
static struct ui_media_shelf outside;
static struct ui_media_item outside_item;
static char outside_path[UI_MEDIA_PATH];
static char outside_title[UI_LONG_TEXT * 2];
static char outside_place[UI_MEDIA_PLACE_ID];
static struct ui_media_now now;
static int queue_from_seconds;
static int queue_picked;
static unsigned stick_visit;
static int playing;

static void build_heading(void);
static void build_rows(void);
static void build_row(struct media_row *row, int slot);
static lv_obj_t *build_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static lv_obj_t *build_progress(lv_obj_t *parent);
static void build_grid(void);
static void build_tile(struct tile *tile, int cell);
static void build_notes(void);
static void build_steps(void);
static void build_footer(void);
static void render(void);
static void render_rows(void);
static void render_place_row(struct media_row *row, const struct ui_media_place *place,
  int focused);
static void render_item_row(struct media_row *row, int index, int focused);
static void set_row_texts(struct media_row *row, const char *title, const char *detail,
  const char *end);
static void colour_row(struct media_row *row, int muted);
static void render_grid(void);
static void render_tile(struct tile *tile, int index, int focused);
static void render_chrome(void);
static void render_heading(void);
static void render_notes(void);
static void render_hints(void);
static void ask_for_details(void);
static void ask_for_thumbs(void);
static struct thumb *thumb_of(int index);
static void drop_thumb(struct thumb *thumb);
static void drop_thumbs(void);
static void drop_far_thumbs(int first, int last);
static int on_grid(void);
static int row_count(void);
static int rows_shown(void);
static void keep_selection_in_view(void);
static void move_selection(int delta);
static void page_selection(int step);
static int grid_key(enum ui_key key);
static void activate(void);
static void open_place(void);
static void open_item(int index);
static void open_level(const char *path, const char *title);
static void close_level(void);
static void leave_place(void);
static void ask_for_list(const char *folder, enum list_purpose purpose);
static void cancel_list(void);
static void list_is_slow(lv_timer_t *timer);
static void green_key(void);
static void red_key(void);
static void open_options(void);
static void open_sheet(enum sheet_kind kind, struct ui_media_sheet *sheet,
  const enum choice *choices, int count);
static void close_sheet(void);
static int describe_play(struct ui_media_play *play);
static void sheet_key(enum ui_key key);
static void choose(enum choice picked);
static const char *choice_text(enum choice picked);
static void open_resume(int index);
static void open_unreadable(void);
static void open_away(void);
static int resumable(const struct ui_media_item *item);
static void play_gathered(int shuffled);
static void open_slideshow(const struct ui_media_shelf *source, const char *title, int first);
static int fill_queue(const struct ui_media_shelf *source, enum ui_media_kind kind, int first,
  int shuffled);
static void drop_queue(void);
static const char *queue_place(void);
static const char *place_name(const char *id);
static void lost_message(const char *place, const char *what);
static void tell_outside_problem(const char *refusal);
static const struct ui_media_item *queue_item(int at);
static void describe_now(void);
static void mark_refused(int index, const char *refusal);
static const struct ui_media_place *current_place(void);
static void place_title(const struct ui_media_place *place, char *out, size_t size);
static void show(lv_obj_t *object, int visible);

void ui_media_create(lv_obj_t *panel) {
  view = lv_obj_create(panel);
  lv_obj_remove_style_all(view);
  lv_obj_set_size(view, CONTENT_WIDTH, RECORDINGS_PANEL_HEIGHT);
  ui_widen_for_rings(view);
  lv_obj_remove_flag(view, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < GRID_CELLS; i++) thumbs[i].index = -1;
  build_heading();
  build_rows();
  build_grid();
  build_notes();
  build_steps();
  build_footer();
  lv_obj_add_flag(view, LV_OBJ_FLAG_HIDDEN);
}

void ui_set_media_handlers(const struct ui_media_handlers *wanted) {
  handlers = *wanted;
}

const struct ui_media_handlers *ui_media_handlers(void) {
  return &handlers;
}

unsigned ui_media_next_request(void) {
  return ++newest_request;
}

void ui_media_show(int visible) {
  if (visible == shown) return;
  shown = visible;
  show(view, shown);
  if (shown) {
    if (handlers.open) handlers.open();
    render();
    return;
  }
  close_sheet();
  leave_place();
}

void ui_media_focus(int focused) {
  lit = focused;
  if (!lit && sheet_kind != SHEET_NONE) close_sheet();
  if (!lit) ui_media_cancel_waiting_start();
  if (shown) render();
}

int ui_media_in_folder(void) {
  return depth > 0;
}

int ui_media_items(void) {
  return depth ? 1 : place_count;
}

int ui_media_at_top(void) {
  return !depth && selected == 0;
}

int ui_media_paged(void) {
  return row_count() > rows_shown();
}

void ui_media_select_last(void) {
  selected = depth ? selected : place_count - 1;
  render();
}

void ui_media_select_item(const struct ui_media_shelf *source, int index) {
  if (source != &shelf || !depth || index < 0 || index >= shelf.count) return;
  selected = index;
  if (shown) render();
}

void ui_media_scan(void) {
  if (handlers.scan) handlers.scan();
}

void ui_media_set_places(const struct ui_media_place *next, int count, int still_scanning) {
  char focused[UI_MEDIA_PLACE_ID] = "";
  if (!depth && selected < place_count) {
    snprintf(focused, sizeof focused, "%s", places[selected].id);
  }
  if (ui_media_stick_changed(places, place_count, next, count)) stick_visit++;
  place_count = count < UI_MEDIA_PLACE_LIMIT ? count : UI_MEDIA_PLACE_LIMIT;
  memcpy(places, next, sizeof places[0] * (size_t)place_count);
  scanning = still_scanning;
  for (int i = 0; !depth && focused[0] && i < place_count; i++) {
    if (!strcmp(places[i].id, focused)) selected = i;
  }
  const struct ui_media_place *open = current_place();
  if (depth && !playing && (!open || !open->readable)) {
    ui_slideshow_showing() ? ui_media_place_lost("slideshow") : leave_place();
  }
  if (shown) ui_recordings_schedule_changed();
}

void ui_media_set_list(unsigned request, const struct ui_media_list *list) {
  if (!list_waiting || request != list_request) return;
  const enum list_purpose purpose = list_purpose;
  const int was_slow = list_slow;
  cancel_list();
  if (purpose != LIST_FOLDER && (!lit || !ui_on_menu_screen())) return;
  if (list->answer == UI_MEDIA_ANSWER_PLACE_GONE) {
    leave_place();
    if (shown) ui_recordings_schedule_changed();
    return;
  }
  struct ui_media_shelf *target = purpose == LIST_FOLDER ? &shelf : &gathered;
  if (target == &shelf) drop_thumbs();
  list_failed = list->answer != UI_MEDIA_ANSWER_OK || ui_media_shelf_fill(target, list, list_folder);
  if (purpose != LIST_FOLDER) {
    if (!list_failed) play_gathered(purpose == LIST_SHUFFLE);
    list_failed = 0;
    render();
    return;
  }
  if (list_failed) ui_media_shelf_free(&shelf);
  details_request = ui_media_next_request();
  if (was_slow) ui_scroll_refit();
  render();
  ui_scroll_hint_view();
}

void ui_media_set_details(unsigned request, int index, const struct ui_media_details *details) {
  if (request != details_request) return;
  ui_media_shelf_take_details(&shelf, index, details);
  if (shown) render();
}

void ui_media_set_picture(const struct ui_media_picture *picture) {
  if (ui_slideshow_take_picture(picture)) return;
  for (int i = 0; i < GRID_CELLS; i++) {
    struct thumb *thumb = &thumbs[i];
    if (thumb->index < 0 || !thumb->request || thumb->request != picture->request) continue;
    thumb->request = 0;
    thumb->failed = !picture->pixels;
    thumb->pixels = picture->pixels;
    if (thumb->pixels) ui_media_describe_picture(&thumb->image, picture);
    if (shown) render();
    return;
  }
  free(picture->pixels);
}

void ui_media_describe_picture(lv_image_dsc_t *image, const struct ui_media_picture *picture) {
  ui_describe_xrgb(image, picture->pixels, picture->width, picture->height);
}

int ui_media_handle_key(enum ui_key key) {
  ui_media_cancel_waiting_start();
  if (ui_slideshow_options_open()) {
    ui_slideshow_handle_key(key);
    return 1;
  }
  if (sheet_kind != SHEET_NONE) {
    sheet_key(key);
    return 1;
  }
  if (key == UI_KEY_GREEN) green_key();
  else if (key == UI_KEY_RED) red_key();
  else if (key == UI_KEY_INFO) open_options();
  else if (key == UI_KEY_BACK && !depth) return 0;
  else if (key == UI_KEY_BACK) close_level();
  else if (on_grid() && grid_key(key)) return 1;
  else if (key == UI_KEY_LEFT && !depth) return 0;
  else if (key == UI_KEY_LEFT) close_level();
  else if (key == UI_KEY_UP) move_selection(-1);
  else if (key == UI_KEY_DOWN) move_selection(1);
  else if (ui_page_step(key)) page_selection(ui_page_step(key));
  else if (key == UI_KEY_OK) activate();
  else if (key == UI_KEY_RIGHT) {
    if (!depth || (selected < shelf.count && shelf.items[selected].kind == UI_MEDIA_KIND_FOLDER)) {
      activate();
    }
  }
  render();
  return 1;
}

void ui_media_report_problem(const struct ui_media_shelf *source, int index,
  const char *refusal) {
  if (index < 0 || index >= source->count) return;
  const struct ui_media_item *item = &source->items[index];
  if (source == &shelf) mark_refused(index, refusal);
  char file[UI_MEDIA_PATH];
  if (source->names_are_paths) ui_media_title(item, file, sizeof file);
  else snprintf(file, sizeof file, "%s", item->name);
  struct ui_media_problem problem;
  ui_media_problem_of(item->kind, file, refusal, !source->names_are_paths, &problem);
  struct ui_media_sheet sheet = {.title = problem.title, .detail = problem.detail, .percent = -1};
  static const enum choice close_only[] = {CHOICE_CLOSE};
  open_sheet(SHEET_PROBLEM, &sheet, close_only, 1);
  render();
}

int ui_media_play_file(const struct ui_media_file *file) {
  if (strlen(file->path) >= sizeof outside_path) return -1;
  snprintf(outside_path, sizeof outside_path, "%s", file->path);
  snprintf(outside_title, sizeof outside_title, "%s", file->title);
  snprintf(outside_place, sizeof outside_place, "%s", file->place);
  outside_item = (struct ui_media_item){.name = outside_path, .title = outside_title,
    .kind = file->kind, .children = UI_MEDIA_UNKNOWN, .bytes = file->bytes};
  outside = (struct ui_media_shelf){.items = &outside_item, .count = 1, .names_are_paths = 1};
  queue_from_seconds = file->from_seconds;
  if (fill_queue(&outside, file->kind, 0, 0)) return -1;
  ui_watch_media();
  return 0;
}

void ui_media_place_lost(const char *what) {
  char lost[UI_MEDIA_PLACE_ID];
  snprintf(lost, sizeof lost, "%s", place_id);
  ui_slideshow_close();
  leave_place();
  ui_recordings_schedule_changed();
  lost_message(lost, what);
}

static void tell_outside_problem(const char *refusal) {
  struct ui_media_problem problem;
  ui_media_problem_of(outside_item.kind, outside_title, refusal, 0, &problem);
  ui_show_message_for(problem.title, MESSAGE_MS);
}

static void lost_message(const char *place, const char *what) {
  char message[UI_LONG_TEXT * 2];
  const char *name = place_name(place);
  if (!strncmp(place, "usb-", 4)) {
    snprintf(message, sizeof message, "The USB stick was removed, so the %s stopped", what);
  } else {
    snprintf(message, sizeof message, "%s is not on the network, so the %s stopped",
      name[0] ? name : "The home server", what);
  }
  ui_show_message_for(message, MESSAGE_MS);
}

const struct ui_media_now *ui_media_now(void) {
  return &now;
}

void ui_media_lock_key(char *out, size_t size) {
  struct ui_media_play file;
  const struct ui_media_item *item = queue_item(queue.at);
  if (describe_play(&file)) out[0] = 0;
  else ui_media_unlock_key(&file, item->bytes, stick_visit, out, size);
}

void ui_media_begin(int allowed) {
  struct ui_media_play play;
  if (describe_play(&play) || !handlers.play) return;
  play.video_allowed = allowed;
  handlers.play(&play);
}

int ui_media_change_track(int step) {
  const int next = ui_media_next(queue.at, queue.count, step, 0);
  if (next < 0) return 0;
  queue.at = next;
  queue_from_seconds = 0;
  queue_picked = 0;
  describe_now();
  ui_watch_media();
  return 1;
}

void ui_media_resume_here(int seconds) {
  queue_from_seconds = seconds;
}

void ui_media_expected_progress(int *position_seconds, int *length_seconds) {
  const struct ui_media_item *item = queue_item(queue.at);
  *position_seconds = queue_from_seconds;
  *length_seconds = item ? item->seconds : 0;
}

void ui_media_stopped(void) {
  playing = 0;
  if (queue.shelf == &shelf && queue.count) selected = queue.order[queue.at];
  drop_queue();
  if (shown) render();
}

void ui_media_set_facts(const struct ui_media_facts *facts) {
  if (!playing) return;
  queue_picked = 0;
  now.kind = facts->kind;
  if (now.kind == UI_MEDIA_KIND_MUSIC) {
    if (facts->title && facts->title[0]) {
      snprintf(now.title, sizeof now.title, "%s", facts->title);
    }
    ui_media_track_line(facts->artist, facts->album, now.line, sizeof now.line);
  }
  if (facts->sound_refused) {
    snprintf(now.line, sizeof now.line, "This video's sound can't play on the box");
  }
  ui_media_now_changed();
}

void ui_media_set_progress(int position_seconds, int length_seconds) {
  if (!playing) return;
  if (queue.shelf == &shelf) {
    struct ui_media_item *item = &shelf.items[queue.order[queue.at]];
    item->position_seconds = position_seconds;
    if (length_seconds > 0) item->seconds = length_seconds;
  }
  ui_player_set_progress(position_seconds, length_seconds);
}

void ui_media_ended(enum ui_media_end end, const char *refusal) {
  if (!playing) return;
  static const char *const what[] = {"", "video", "music", "slideshow"};
  if (end == UI_MEDIA_END_PLACE_GONE) {
    const char *stopped = what[now.kind];
    const int from_outside = queue.shelf == &outside;
    ui_leave_media();
    if (from_outside) lost_message(outside_place, stopped);
    else ui_media_place_lost(stopped);
    return;
  }
  if (end == UI_MEDIA_END_LOCKED) {
    now.kind = UI_MEDIA_KIND_VIDEO;
    ui_watch_media();
    return;
  }
  const struct ui_media_shelf *source = queue.shelf;
  const int item = queue.order[queue.at];
  const int refused = end == UI_MEDIA_END_REFUSED;
  if (refused && source == &shelf) mark_refused(item, refusal);
  if (end == UI_MEDIA_END_FINISHED && source == &shelf) shelf.items[item].position_seconds = 0;
  const int picked = refused && queue_picked;
  if (!picked && ui_media_change_track(1)) return;
  const int from_outside = source == &outside;
  ui_leave_media();
  if (refused && from_outside) tell_outside_problem(refusal);
  else if (refused) ui_media_report_problem(source, item, refusal);
}

static void build_heading(void) {
  heading = ui_breadcrumb_create(view, HEADING_WIDTH);
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, ui_px(4), HEADING_Y);
  sort_label = ui_text(view, ui_fonts.meta, COLOUR_TEXT_3, "");
  lv_obj_align(sort_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET,
    ui_top_on_baseline(ui_fonts.meta, ui_fonts.section, HEADING_Y));
}

static void build_rows(void) {
  ui_row_pool_create(&list_pool, view, RECORDINGS_ROWS, ROW_HEIGHT, ROW_GAP);
  ui_row_pool_place(&list_pool, 0, RECORDINGS_LIST_Y, CONTENT_WIDTH, RECORDINGS_ROWS);
  for (int i = 0; i < ROW_SLOTS; i++) build_row(&rows[i], i);
}

static void build_row(struct media_row *row, int slot) {
  row->box = lv_obj_create(list_pool.holder);
  lv_obj_remove_style_all(row->box);
  lv_obj_set_size(row->box, ROW_WIDTH, ROW_HEIGHT);
  lv_obj_set_pos(row->box, ui_px(4), ui_row_pool_slot_y(&list_pool, slot));
  lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row->box, ROW_PAD, 0);
  lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
  row->icon = ui_media_icon_create(row->box, ICON_SIZE, COLOUR_TEXT_2);
  lv_obj_set_style_text_color(row->icon, lv_color_hex(COLOUR_ON_PRIMARY), LV_STATE_USER_1);
  lv_obj_align(row->icon, LV_ALIGN_LEFT_MID, ICON_X, 0);
  row->title = build_text(row->box, ui_fonts.section, COLOUR_TEXT_1, LINE_WIDTH);
  lv_obj_align(row->title, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_NAME_TOP);
  row->detail = build_text(row->box, ui_fonts.meta, COLOUR_TEXT_2, DETAIL_WIDTH);
  lv_obj_align(row->detail, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_NOW_TOP);
  row->end = build_text(row->box, ui_fonts.meta, COLOUR_TEXT_3, END_WIDTH);
  lv_obj_set_style_text_align(row->end, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(row->end, LV_ALIGN_TOP_LEFT, TEXT_X + LINE_WIDTH - END_WIDTH, RECORDINGS_NOW_TOP);
  row->chevron = ui_text(row->box, ui_fonts.title, COLOUR_TEXT_3, "›");
  lv_obj_align(row->chevron, LV_ALIGN_RIGHT_MID, 0, ui_px(-2));
  row->progress = build_progress(row->box);
  row->spinner = ui_spinner(row->box);
  lv_obj_align(row->spinner, LV_ALIGN_RIGHT_MID, 0, 0);
}

static lv_obj_t *build_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
  lv_obj_set_size(label, width, lv_font_get_line_height(font));
  return label;
}

static lv_obj_t *build_progress(lv_obj_t *parent) {
  lv_obj_t *bar = lv_bar_create(parent);
  lv_obj_set_size(bar, BAR_WIDTH, ui_px(3));
  lv_obj_align(bar, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_BAR_TOP);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_ON_PRIMARY), LV_PART_MAIN | LV_STATE_USER_1);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_ON_PRIMARY),
    LV_PART_INDICATOR | LV_STATE_USER_1);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  return bar;
}

static void build_grid(void) {
  ui_row_pool_create(&grid_pool, view, GRID_ROWS, TILE_HEIGHT, TILE_GAP);
  ui_row_pool_place(&grid_pool, -RING_ROOM, RECORDINGS_LIST_Y + GRID_DROP,
    CONTENT_WIDTH + 2 * RING_ROOM, GRID_ROWS);
  for (int i = 0; i < GRID_CELLS; i++) build_tile(&tiles[i], i);
}

static void build_tile(struct tile *tile, int cell) {
  tile->box = lv_obj_create(grid_pool.holder);
  lv_obj_remove_style_all(tile->box);
  lv_obj_set_size(tile->box, TILE_WIDTH, TILE_HEIGHT);
  lv_obj_set_pos(tile->box, RING_ROOM + ROW_INSET + cell % GRID_COLUMNS * TILE_STEP,
    ui_row_pool_slot_y(&grid_pool, cell / GRID_COLUMNS));
  lv_obj_set_style_radius(tile->box, TILE_RADIUS, 0);
  lv_obj_set_style_bg_color(tile->box, lv_color_hex(COLOUR_SURFACE_1), 0);
  lv_obj_set_style_bg_opa(tile->box, LV_OPA_COVER, 0);
  lv_obj_set_style_outline_color(tile->box, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_outline_pad(tile->box, RING_GAP, 0);
  lv_obj_remove_flag(tile->box, LV_OBJ_FLAG_SCROLLABLE);
  tile->icon = ui_media_icon_create(tile->box, ICON_SIZE, COLOUR_TEXT_4);
  ui_media_icon_set(tile->icon, UI_MEDIA_ICON_PHOTO);
  lv_obj_center(tile->icon);
  tile->image = lv_image_create(tile->box);
  lv_obj_set_style_radius(tile->image, TILE_RADIUS, 0);
}

static void build_notes(void) {
  note_label = ui_text(view, ui_fonts.body, COLOUR_TEXT_3, "");
  lv_obj_set_width(note_label, ui_px(850));
  empty_folder = ui_empty_text_create(view);
  lv_obj_set_y(empty_folder, RECORDINGS_LIST_Y);
  ui_empty_text_set(empty_folder, "No videos, music or photos in this folder", "");
  wait_row = lv_obj_create(view);
  lv_obj_remove_style_all(wait_row);
  lv_obj_set_size(wait_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(wait_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(wait_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(wait_row, ui_px(14), 0);
  wait_spinner = ui_spinner(wait_row);
  wait_label = ui_text(wait_row, ui_fonts.body, COLOUR_TEXT_2, "");
}

static void build_steps(void) {
  static const struct {
    const char *text;
    int y;
    uint32_t colour;
  } lines[] = {
    {"USB stick: plug in an exFAT or FAT32 stick with videos, music or photos.", 112, COLOUR_TEXT_2},
    {"Computer or network drive: turn on media sharing on it. Its name then shows here.", 154,
      COLOUR_TEXT_2},
    {"Files play from the stick or the computer. Nothing is copied to the box.", 208,
      COLOUR_TEXT_3},
    {"Games on a USB stick are in Games › Your games.", 250, COLOUR_TEXT_3},
  };
  steps = lv_obj_create(view);
  lv_obj_remove_style_all(steps);
  lv_obj_set_size(steps, CONTENT_WIDTH, RECORDINGS_FOOTER_Y);
  lv_obj_remove_flag(steps, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *title = ui_empty_text_create(steps);
  lv_obj_set_y(title, RECORDINGS_LIST_Y);
  ui_empty_text_set(title, "Nothing to show yet", "");
  for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
    lv_obj_t *line = ui_text(steps, ui_fonts.body, lines[i].colour, "");
    lv_obj_set_width(line, ui_px(850));
    ui_set_wrapped_text(line, lines[i].text);
    lv_obj_set_pos(line, ui_px(8), ui_px(lines[i].y));
  }
}

static void build_footer(void) {
  hint_bar = ui_hint_bar(view, CONTENT_WIDTH, RECORDINGS_FOOTER_Y);
  red_hint = ui_colour_hint(hint_bar, COLOUR_KEY_RED, "Remove");
  green_hint = ui_colour_hint(hint_bar, COLOUR_KEY_GREEN, "Sort");
  options_hint = ui_key_hint(hint_bar, "Info", "Options");
  page_hint = ui_page_hint_slot(hint_bar);
}

static void render(void) {
  if (!view) return;
  keep_selection_in_view();
  render_rows();
  render_grid();
  render_chrome();
  render_notes();
  render_hints();
  if (!shown || !depth) return;
  ask_for_details();
  ask_for_thumbs();
}

static void render_rows(void) {
  const int listed = !on_grid();
  show(list_pool.holder, listed);
  if (!listed) return;
  const int count = row_count();
  ui_row_pool_show_list(&list_pool, top, count);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int at = ui_row_pool_index(&list_pool, i);
    const int filled = at >= 0 && at < count;
    show(rows[i].box, filled);
    if (!filled) continue;
    const int focused = lit && at == selected;
    if (depth) render_item_row(&rows[i], at, focused);
    else render_place_row(&rows[i], &places[at], focused);
    ui_style_row(rows[i].box, focused);
  }
}

static void render_place_row(struct media_row *row, const struct ui_media_place *place,
  int focused) {
  char name[UI_LONG_TEXT];
  char line[UI_LONG_TEXT];
  place_title(place, name, sizeof name);
  ui_media_place_line(place, line, sizeof line);
  const int away = ui_media_place_away(place);
  ui_media_icon_set(row->icon, !place->home ? UI_MEDIA_ICON_STICK
    : ui_media_place_is_drive(place) ? UI_MEDIA_ICON_DRIVE : UI_MEDIA_ICON_COMPUTER);
  colour_row(row, away && !focused);
  set_row_texts(row, name, line, "");
  show(row->chevron, !away);
  show(row->progress, 0);
  ui_spinner_show(row->spinner, 0);
}

static void render_item_row(struct media_row *row, int index, int focused) {
  static const enum ui_media_icon icons[] = {UI_MEDIA_ICON_FOLDER, UI_MEDIA_ICON_VIDEO,
    UI_MEDIA_ICON_MUSIC, UI_MEDIA_ICON_PHOTO};
  const struct ui_media_item *item = &shelf.items[index];
  char title[UI_MEDIA_PATH];
  char line[UI_LONG_TEXT * 4];
  char end[UI_TEXT];
  ui_media_title(item, title, sizeof title);
  ui_media_item_line(item, line, sizeof line);
  ui_media_item_end(item, end, sizeof end);
  ui_media_icon_set(row->icon, icons[item->kind]);
  colour_row(row, item->refusal[0] && !focused);
  set_row_texts(row, title, line, end);
  const int gathering = list_waiting && list_purpose != LIST_FOLDER && list_slow &&
    index == selected;
  show(row->chevron, item->kind == UI_MEDIA_KIND_FOLDER && !gathering);
  ui_spinner_show(row->spinner, gathering);
  const int bar = resumable(item) && !item->refusal[0];
  show(row->progress, bar);
  if (bar) {
    lv_bar_set_value(row->progress, item->position_seconds * 100 / item->seconds, LV_ANIM_OFF);
  }
}

static void set_row_texts(struct media_row *row, const char *title, const char *detail,
  const char *end) {
  char fitted[UI_MEDIA_PATH];
  ui_text_fit(fitted, sizeof fitted, row->title, title, LINE_WIDTH, 1);
  lv_label_set_text(row->title, fitted);
  ui_text_fit(fitted, sizeof fitted, row->detail, detail, DETAIL_WIDTH, 1);
  lv_label_set_text(row->detail, fitted);
  lv_label_set_text(row->end, end);
}

static void colour_row(struct media_row *row, int muted) {
  lv_obj_set_style_text_color(row->title, lv_color_hex(muted ? COLOUR_TEXT_4 : COLOUR_TEXT_1), 0);
  lv_obj_set_style_text_color(row->detail, lv_color_hex(muted ? COLOUR_TEXT_4 : COLOUR_TEXT_2), 0);
  lv_obj_set_style_text_color(row->end, lv_color_hex(muted ? COLOUR_TEXT_4 : COLOUR_TEXT_3), 0);
  lv_obj_set_style_text_color(row->icon, lv_color_hex(muted ? COLOUR_TEXT_4 : COLOUR_TEXT_2), 0);
}

static void render_grid(void) {
  const int visible = on_grid();
  show(grid_pool.holder, visible);
  if (!visible) return;
  ui_row_pool_show_list(&grid_pool, top, row_count());
  for (int i = 0; i < GRID_CELLS; i++) {
    const int row = ui_row_pool_index(&grid_pool, i / GRID_COLUMNS);
    const int index = row * GRID_COLUMNS + i % GRID_COLUMNS;
    const int filled = row >= 0 && index < shelf.count;
    show(tiles[i].box, filled);
    if (filled) render_tile(&tiles[i], index, lit && index == selected);
  }
}

static void render_tile(struct tile *tile, int index, int focused) {
  struct thumb *thumb = thumb_of(index);
  const int drawn = thumb && thumb->pixels;
  const void *source = drawn ? &thumb->image : NULL;
  if (lv_image_get_src(tile->image) != source) lv_image_set_src(tile->image, source);
  show(tile->image, drawn);
  show(tile->icon, thumb && thumb->failed);
  lv_obj_set_style_outline_width(tile->box, focused ? RING_WIDTH : 0, 0);
}

static void render_chrome(void) {
  show(heading, depth > 0);
  show(sort_label, depth > 0 && shelf.count > 0);
  if (!depth) return;
  render_heading();
  if (!on_grid()) {
    lv_label_set_text(sort_label, ui_media_order_name(list_order));
    return;
  }
  char title[UI_MEDIA_PATH];
  char fitted[UI_LONG_TEXT];
  ui_media_title(&shelf.items[selected], title, sizeof title);
  ui_text_fit(fitted, sizeof fitted, sort_label, title, ui_px(220), 1);
  lv_label_set_text_fmt(sort_label, "%s · %d of %d", fitted, selected + 1, shelf.count);
}

static void render_heading(void) {
  const lv_obj_t *label = lv_obj_get_child(heading, 0);
  char parent[UI_LONG_TEXT * 2];
  char folder[UI_LONG_TEXT * 2];
  ui_text_fit(parent, sizeof parent, label, depth > 1 ? levels[depth - 2].title : "Your media",
    PARENT_WIDTH, 1);
  ui_text_fit(folder, sizeof folder, label, levels[depth - 1].title, FOLDER_WIDTH, 1);
  ui_breadcrumb_set(heading, parent, folder);
}

static void render_notes(void) {
  const int loading = depth && list_waiting && list_slow && list_purpose == LIST_FOLDER;
  const int searching = !depth && scanning;
  const int empty = depth && !list_waiting && !shelf.count;
  const int games = depth == 1 && shelf.has_games && shelf.count < RECORDINGS_ROWS;
  const int list_bottom = RECORDINGS_LIST_Y + row_count() * (ROW_HEIGHT + ROW_GAP);
  show(steps, !depth && !place_count && !scanning);
  show(wait_row, loading || searching);
  ui_spinner_show(wait_spinner, loading || searching);
  lv_label_set_text(wait_label, searching ? "Scanning the home network" : "Loading the folder");
  lv_obj_set_pos(wait_row, ui_px(4), (loading ? RECORDINGS_LIST_Y : list_bottom) + NOTE_GAP);
  show(empty_folder, empty);
  show(note_label, games);
  lv_label_set_text(note_label, "Games on this stick are in Games › Your games.");
  lv_obj_set_pos(note_label, ui_px(4),
    list_bottom + (empty ? EMPTY_TITLE_HEIGHT : 0) + NOTE_GAP);
}

static void render_hints(void) {
  const int on_list = lit && sheet_kind != SHEET_UNREADABLE;
  const int away = !depth && selected < place_count && ui_media_place_away(&places[selected]);
  show(green_hint, depth ? shelf.count > 0 : !scanning);
  lv_label_set_text(lv_obj_get_child(green_hint, 1), depth ? "Sort" : "Scan again");
  show(red_hint, on_list && away);
  show(options_hint, on_list && depth && shelf.count > 0);
  ui_page_hint_fit(page_hint, row_count(), rows_shown());
}

static void ask_for_details(void) {
  if (on_grid() || list_waiting || !handlers.details) return;
  for (int i = top; i < top + RECORDINGS_ROWS && i < shelf.count; i++) {
    struct ui_media_item *item = &shelf.items[i];
    const int wanted = item->kind == UI_MEDIA_KIND_FOLDER ? item->children < 0
      : item->kind != UI_MEDIA_KIND_PHOTO;
    if (item->asked || !wanted) continue;
    item->asked = 1;
    char path[UI_MEDIA_PATH];
    if (ui_media_shelf_path(&shelf, i, path, sizeof path)) continue;
    char name[UI_MEDIA_PATH];
    snprintf(name, sizeof name, "%s", shelf.names_are_paths ? item->title : item->name);
    handlers.details(details_request, i, place_id, path, item->kind, name, item->bytes);
  }
}

static void ask_for_thumbs(void) {
  if (!on_grid() || !handlers.picture) return;
  const int first = top * GRID_COLUMNS;
  const int last = first + GRID_ROWS * GRID_COLUMNS - 1;
  drop_far_thumbs(first - GRID_COLUMNS, last + GRID_COLUMNS);
  for (int i = first; i <= last && i < shelf.count; i++) {
    if (thumb_of(i)) continue;
    struct thumb *thumb = thumb_of(-1);
    char path[UI_MEDIA_PATH];
    if (!thumb || ui_media_shelf_path(&shelf, i, path, sizeof path)) continue;
    thumb->index = i;
    thumb->request = ui_media_next_request();
    handlers.picture(thumb->request, place_id, path, TILE_WIDTH, TILE_HEIGHT, 1);
  }
}

static struct thumb *thumb_of(int index) {
  for (int i = 0; i < GRID_CELLS; i++) if (thumbs[i].index == index) return &thumbs[i];
  return NULL;
}

static void drop_thumb(struct thumb *thumb) {
  for (int i = 0; thumb->pixels && i < GRID_CELLS; i++) {
    if (lv_image_get_src(tiles[i].image) == &thumb->image) lv_image_set_src(tiles[i].image, NULL);
  }
  if (thumb->pixels) lv_image_cache_drop(&thumb->image);
  free(thumb->pixels);
  *thumb = (struct thumb){.index = -1};
}

static void drop_thumbs(void) {
  for (int i = 0; i < GRID_CELLS; i++) drop_thumb(&thumbs[i]);
  if (handlers.forget_pictures) handlers.forget_pictures();
}

static void drop_far_thumbs(int first, int last) {
  for (int i = 0; i < GRID_CELLS; i++) {
    const int index = thumbs[i].index;
    if (index >= 0 && (index < first || index > last)) drop_thumb(&thumbs[i]);
  }
}

static int on_grid(void) {
  return depth > 0 && ui_media_shows_grid(&shelf);
}

static int row_count(void) {
  if (!depth) return place_count;
  return on_grid() ? (shelf.count + GRID_COLUMNS - 1) / GRID_COLUMNS : shelf.count;
}

static int rows_shown(void) {
  return on_grid() ? GRID_ROWS : RECORDINGS_ROWS;
}

static void keep_selection_in_view(void) {
  if (list_waiting && list_purpose == LIST_FOLDER) return;
  const int count = depth ? shelf.count : place_count;
  if (selected >= count) selected = count - 1;
  if (selected < 0) selected = 0;
  const int row = on_grid() ? selected / GRID_COLUMNS : selected;
  const int last_top = row_count() > rows_shown() ? row_count() - rows_shown() : 0;
  if (row < top) top = row;
  if (row >= top + rows_shown()) top = row - rows_shown() + 1;
  if (top > last_top) top = last_top;
}

static void move_selection(int delta) {
  selected = ui_step_row(selected, row_count(), delta);
  ui_row_pool_glide(&list_pool);
}

static void page_selection(int step) {
  const int across = on_grid() ? GRID_COLUMNS : 1;
  const struct ui_page_spot spot = ui_page_turn((struct ui_page_spot){selected / across, top},
    row_count(), rows_shown(), step);
  selected = spot.row * across + selected % across;
  top = spot.top;
  ui_row_pool_glide(on_grid() ? &grid_pool : &list_pool);
}

static int grid_key(enum ui_key key) {
  const int column = selected % GRID_COLUMNS;
  if (key == UI_KEY_LEFT && column == 0) return 0;
  const int step = key == UI_KEY_LEFT ? -1 : key == UI_KEY_RIGHT ? 1
    : key == UI_KEY_UP ? -GRID_COLUMNS : key == UI_KEY_DOWN ? GRID_COLUMNS : 0;
  if (!step) return 0;
  const int next = selected + step;
  const int below = key == UI_KEY_DOWN && next >= shelf.count &&
    selected / GRID_COLUMNS < row_count() - 1;
  if (below) selected = shelf.count - 1;
  else if (next >= 0 && next < shelf.count) selected = next;
  ui_row_pool_glide(&grid_pool);
  render();
  return 1;
}

static void activate(void) {
  if (!depth) open_place();
  else if (selected < shelf.count) open_item(selected);
}

static void open_place(void) {
  if (selected >= place_count) return;
  const struct ui_media_place *place = &places[selected];
  if (!place->readable) {
    if (place->home) open_away();
    else open_unreadable();
    return;
  }
  char title[UI_LONG_TEXT];
  place_title(place, title, sizeof title);
  snprintf(place_id, sizeof place_id, "%s", place->id);
  open_level("", title);
}

static void open_item(int index) {
  const struct ui_media_item *item = &shelf.items[index];
  char title[UI_MEDIA_PATH];
  ui_media_title(item, title, sizeof title);
  if (item->kind == UI_MEDIA_KIND_FOLDER) {
    char path[UI_MEDIA_PATH];
    if (!ui_media_shelf_path(&shelf, index, path, sizeof path)) open_level(path, title);
    return;
  }
  if (item->kind == UI_MEDIA_KIND_PHOTO) {
    open_slideshow(&shelf, levels[depth - 1].title, index);
    return;
  }
  if (item->refusal[0]) {
    ui_media_report_problem(&shelf, index, item->refusal);
    return;
  }
  if (resumable(item)) {
    open_resume(index);
    return;
  }
  queue_from_seconds = 0;
  if (!fill_queue(&shelf, item->kind, index, 0)) ui_watch_media();
}

static void open_level(const char *path, const char *title) {
  if (depth == LEVEL_LIMIT) return;
  if (depth) {
    levels[depth - 1].selected = selected;
    levels[depth - 1].top = top;
  } else {
    levels[0].selected = 0;
  }
  struct level *level = &levels[depth++];
  *level = (struct level){0};
  snprintf(level->path, sizeof level->path, "%s", path);
  snprintf(level->title, sizeof level->title, "%s", title);
  selected = 0;
  top = 0;
  ask_for_list(path, LIST_FOLDER);
}

static void close_level(void) {
  if (depth <= 1) {
    char id[UI_MEDIA_PLACE_ID];
    snprintf(id, sizeof id, "%s", place_id);
    leave_place();
    for (int i = 0; i < place_count; i++) if (!strcmp(places[i].id, id)) selected = i;
    return;
  }
  depth--;
  selected = levels[depth - 1].selected;
  top = levels[depth - 1].top;
  ask_for_list(levels[depth - 1].path, LIST_FOLDER);
}

static void leave_place(void) {
  ui_slideshow_close();
  cancel_list();
  close_sheet();
  drop_thumbs();
  ui_media_shelf_free(&shelf);
  details_request = 0;
  depth = 0;
  selected = 0;
  top = 0;
}

static void ask_for_list(const char *folder, enum list_purpose purpose) {
  cancel_list();
  list_purpose = purpose;
  list_failed = 0;
  if (purpose == LIST_FOLDER) {
    drop_thumbs();
    const int kept_selected = selected;
    const int kept_top = top;
    ui_media_shelf_free(&shelf);
    selected = kept_selected;
    top = kept_top;
  }
  if (!handlers.list) return;
  list_waiting = 1;
  list_request = ui_media_next_request();
  slow_timer = lv_timer_create(list_is_slow, SLOW_LIST_MS, NULL);
  lv_timer_set_repeat_count(slow_timer, 1);
  snprintf(list_folder, sizeof list_folder, "%s", folder);
  handlers.list(list_request, place_id, list_folder, list_order, purpose != LIST_FOLDER);
}

static void cancel_list(void) {
  if (slow_timer) lv_timer_delete(slow_timer);
  slow_timer = NULL;
  list_waiting = 0;
  list_slow = 0;
}

static void list_is_slow(lv_timer_t *timer) {
  (void)timer;
  slow_timer = NULL;
  list_slow = 1;
  render();
}

static void green_key(void) {
  if (!depth) {
    if (!scanning) ui_media_scan();
    return;
  }
  if (!shelf.count || list_waiting) return;
  list_order = (enum ui_media_order)((list_order + 1) % UI_MEDIA_ORDER_COUNT);
  selected = 0;
  top = 0;
  ask_for_list(levels[depth - 1].path, LIST_FOLDER);
}

static void red_key(void) {
  if (depth || selected >= place_count || !ui_media_place_away(&places[selected])) return;
  if (handlers.forget_place) handlers.forget_place(places[selected].id);
  memmove(&places[selected], &places[selected + 1],
    sizeof places[0] * (size_t)(place_count - selected - 1));
  place_count--;
}

static void open_options(void) {
  if (!depth || selected >= shelf.count || list_waiting) return;
  const struct ui_media_item *item = &shelf.items[selected];
  if (item->kind == UI_MEDIA_KIND_PHOTO) {
    const struct ui_slideshow_source source = {&shelf, place_id, levels[depth - 1].title,
      selected};
    ui_slideshow_open_options(&source);
    return;
  }
  char title[UI_MEDIA_PATH];
  char line[UI_LONG_TEXT * 4];
  ui_media_title(item, title, sizeof title);
  ui_media_item_line(item, line, sizeof line);
  struct ui_media_sheet sheet = {.title = title, .detail = line, .percent = -1};
  if (item->kind == UI_MEDIA_KIND_FOLDER) {
    static const enum choice folder[] = {CHOICE_OPEN, CHOICE_PLAY_ALL, CHOICE_SHUFFLE};
    open_sheet(SHEET_FOLDER, &sheet, folder, item->children == 0 ? 1 : 3);
    return;
  }
  if (resumable(item)) {
    open_resume(selected);
    return;
  }
  static const enum choice file[] = {CHOICE_PLAY, CHOICE_SHUFFLE};
  open_sheet(SHEET_FILE, &sheet, file, item->kind == UI_MEDIA_KIND_MUSIC ? 2 : 1);
}

static void open_sheet(enum sheet_kind kind, struct ui_media_sheet *sheet,
  const enum choice *choices, int count) {
  sheet_kind = kind;
  sheet->count = count;
  for (int i = 0; i < count; i++) {
    sheet_choices[i] = choices[i];
    sheet->rows[i] = choice_text(choices[i]);
  }
  ui_media_sheet_show(sheet, 0);
}

static void close_sheet(void) {
  if (sheet_kind != SHEET_NONE) ui_media_sheet_hide();
  sheet_kind = SHEET_NONE;
}

void ui_media_close_sheet(void) {
  close_sheet();
}

void ui_media_cancel_waiting_start(void) {
  if (list_waiting && list_purpose != LIST_FOLDER) cancel_list();
  if (!ui_slideshow_showing() && !ui_slideshow_options_open()) ui_slideshow_close();
}

static void sheet_key(enum ui_key key) {
  if (key == UI_KEY_UP || key == UI_KEY_DOWN) ui_media_sheet_step(key == UI_KEY_UP ? -1 : 1);
  if (key == UI_KEY_RED && sheet_kind == SHEET_AWAY) {
    close_sheet();
    red_key();
  }
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT || key == UI_KEY_INFO) close_sheet();
  if (key == UI_KEY_OK) choose(sheet_choices[ui_media_sheet_row()]);
  render();
}

static void choose(enum choice picked) {
  close_sheet();
  if (picked == CHOICE_CLOSE || selected >= shelf.count) return;
  const struct ui_media_item *item = &shelf.items[selected];
  if (picked == CHOICE_OPEN) open_item(selected);
  if (picked == CHOICE_PLAY) {
    queue_from_seconds = 0;
    open_item(selected);
  }
  if (picked == CHOICE_CONTINUE || picked == CHOICE_RESTART) {
    queue_from_seconds = picked == CHOICE_CONTINUE ? item->position_seconds : 0;
    if (!fill_queue(&shelf, item->kind, selected, 0)) ui_watch_media();
  }
  if (picked == CHOICE_SHUFFLE && item->kind == UI_MEDIA_KIND_MUSIC) {
    queue_from_seconds = 0;
    if (!fill_queue(&shelf, item->kind, selected, 1)) ui_watch_media();
    return;
  }
  if (picked != CHOICE_PLAY_ALL && picked != CHOICE_SHUFFLE) return;
  char folder[UI_MEDIA_PATH];
  if (ui_media_shelf_path(&shelf, selected, folder, sizeof folder)) return;
  ui_media_title(item, gathering_title, sizeof gathering_title);
  ask_for_list(folder, picked == CHOICE_SHUFFLE ? LIST_SHUFFLE : LIST_PLAY_ALL);
}

static const char *choice_text(enum choice picked) {
  static char resume[UI_TEXT];
  static const char *const texts[] = {"Close", "", "Start from the beginning", "Play", "Open",
    "Play all", "Shuffle"};
  if (picked != CHOICE_CONTINUE) return texts[picked];
  char at[UI_TEXT / 2];
  ui_media_length(shelf.items[selected].position_seconds, at, sizeof at);
  snprintf(resume, sizeof resume, "Continue from %s", at);
  return resume;
}

static void open_resume(int index) {
  static const enum choice choices[] = {CHOICE_CONTINUE, CHOICE_RESTART};
  const struct ui_media_item *item = &shelf.items[index];
  char title[UI_MEDIA_PATH];
  char line[UI_LONG_TEXT * 4];
  ui_media_title(item, title, sizeof title);
  ui_media_item_line(item, line, sizeof line);
  struct ui_media_sheet sheet = {.title = title, .detail = line,
    .percent = item->position_seconds * 100 / item->seconds};
  open_sheet(SHEET_RESUME, &sheet, choices, 2);
}

static void open_unreadable(void) {
  static const enum choice choices[] = {CHOICE_CLOSE};
  struct ui_media_sheet sheet = {.title = "This USB stick can't be read",
    .detail = "Format it as exFAT or FAT32 on a computer, then copy your files to it. "
      "Formatting erases everything on the stick.", .percent = -1};
  open_sheet(SHEET_UNREADABLE, &sheet, choices, 1);
}

static void open_away(void) {
  static const enum choice choices[] = {CHOICE_CLOSE};
  char title[UI_LONG_TEXT * 2];
  snprintf(title, sizeof title, "%s is not on the network", places[selected].name);
  struct ui_media_sheet sheet = {.title = title,
    .detail = "Check that it is on and that media sharing is on. It then shows here again.",
    .percent = -1};
  open_sheet(SHEET_AWAY, &sheet, choices, 1);
}

static int resumable(const struct ui_media_item *item) {
  return item->kind == UI_MEDIA_KIND_VIDEO && item->position_seconds > 0 &&
    item->seconds > item->position_seconds;
}

static void play_gathered(int shuffled) {
  const enum ui_media_kind kind = ui_media_best_kind(&gathered);
  if (kind == UI_MEDIA_KIND_FOLDER) return;
  if (kind == UI_MEDIA_KIND_PHOTO) {
    open_slideshow(&gathered, gathering_title, -1);
    return;
  }
  queue_from_seconds = 0;
  if (!fill_queue(&gathered, kind, -1, shuffled)) ui_watch_media();
}

static void open_slideshow(const struct ui_media_shelf *source, const char *title, int first) {
  const struct ui_slideshow_source slides = {source, place_id, title, first};
  ui_slideshow_open(&slides);
}

static int fill_queue(const struct ui_media_shelf *source, enum ui_media_kind kind, int first,
  int shuffled) {
  int *matches = malloc(sizeof *matches * (size_t)(source->count + 1));
  int *order = malloc(sizeof *order * (size_t)(source->count + 1));
  if (!matches || !order) {
    free(matches);
    free(order);
    return -1;
  }
  int count = 0;
  int start = first < 0 ? -1 : 0;
  for (int i = 0; i < source->count; i++) {
    if (source->items[i].kind != kind) continue;
    if (i == first) start = count;
    matches[count++] = i;
  }
  if (kind == UI_MEDIA_KIND_VIDEO && first >= 0) {
    matches[0] = first;
    count = 1;
    start = 0;
  }
  ui_media_fill_order(order, count, start, shuffled, lv_tick_get());
  for (int i = 0; i < count; i++) order[i] = matches[order[i]];
  free(matches);
  drop_queue();
  queue = (struct queue){source, order, count, shuffled || start < 0 ? 0 : start};
  queue_picked = first >= 0;
  describe_now();
  return count ? 0 : -1;
}

static int describe_play(struct ui_media_play *play) {
  *play = (struct ui_media_play){.kind = now.kind, .from_seconds = queue_from_seconds};
  snprintf(play->place, sizeof play->place, "%s", queue_place());
  return !queue_item(queue.at) || ui_media_shelf_path(queue.shelf, queue.order[queue.at],
    play->path, sizeof play->path) ? -1 : 0;
}

static const char *queue_place(void) {
  return queue.shelf == &outside ? outside_place : place_id;
}

static const char *place_name(const char *id) {
  if (!strncmp(id, "usb-", 4)) return "USB stick";
  for (int i = 0; i < place_count; i++) if (!strcmp(places[i].id, id)) return places[i].name;
  return "";
}

static void drop_queue(void) {
  free(queue.order);
  queue = (struct queue){0};
}

static const struct ui_media_item *queue_item(int at) {
  return at >= 0 && at < queue.count ? &queue.shelf->items[queue.order[at]] : NULL;
}

static void describe_now(void) {
  const struct ui_media_item *item = queue_item(queue.at);
  const struct ui_media_item *next = queue_item(queue.at + 1);
  now = (struct ui_media_now){0};
  if (!item) return;
  playing = 1;
  now.kind = item->kind;
  char title[UI_MEDIA_PATH];
  ui_media_title(item, title, sizeof title);
  snprintf(now.title, sizeof now.title, "%.*s", (int)sizeof now.title - 4, title);
  if (item->kind == UI_MEDIA_KIND_MUSIC) {
    ui_media_track_line(item->artist, item->album, now.line, sizeof now.line);
  }
  if (!now.line[0]) {
    snprintf(now.line, sizeof now.line, "%s",
      queue.shelf == &outside ? place_name(outside_place) : levels[0].title);
  }
  if (!next) return;
  ui_media_title(next, title, sizeof title);
  snprintf(now.next, sizeof now.next, "Next: %.*s", (int)sizeof now.next - 12, title);
}

static void mark_refused(int index, const char *refusal) {
  struct ui_media_item *item = &shelf.items[index];
  if (refusal == item->refusal) return;
  snprintf(item->refusal, sizeof item->refusal, "%s", refusal && refusal[0] ? refusal : "unreadable");
}

static const struct ui_media_place *current_place(void) {
  for (int i = 0; depth && i < place_count; i++) {
    if (!strcmp(places[i].id, place_id)) return &places[i];
  }
  return NULL;
}

static void place_title(const struct ui_media_place *place, char *out, size_t size) {
  snprintf(out, size, "%s", place->home ? place->name : "USB stick");
}

static void show(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

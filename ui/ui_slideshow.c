#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_media_internal.h"

#define BANNER_WIDTH ui_px(720)
#define BANNER_HEIGHT ui_px(140)
#define BANNER_PAD_X ui_px(28)
#define BANNER_PAD_Y ui_px(20)
#define BANNER_INNER (BANNER_WIDTH - 2 * BANNER_PAD_X)
#define BANNER_SHOW_MS 5000
#define PROGRESS_ROOM ui_px(16)
#define TITLE_TO_LINE ui_px(34)
#define GLYPH_SIZE ui_px(24)
#define GLYPH_GAP ui_px(12)
#define COUNT_WIDTH ui_px(170)
#define USUAL_SECONDS 10

enum option_row { OPTION_SECONDS, OPTION_ORDER, OPTION_REPEAT, OPTION_COUNT };
enum photo_state { PHOTO_NONE, PHOTO_WAITING, PHOTO_READY, PHOTO_FAILED };

struct photo {
  enum photo_state state;
  int position;
  unsigned request;
  uint32_t *pixels;
  lv_image_dsc_t image;
};

static lv_obj_t *backdrop;
static lv_obj_t *photo_image;
static lv_obj_t *banner;
static lv_obj_t *title_label;
static lv_obj_t *glyph;
static lv_obj_t *state_label;
static lv_obj_t *count_label;
static lv_obj_t *progress;
static lv_timer_t *slide_timer;
static lv_timer_t *banner_timer;
static const struct ui_media_shelf *shelf;
static char place[UI_MEDIA_PLACE_ID];
static char title[UI_LONG_TEXT];
static int *order;
static int photo_count;
static struct photo shown;
static struct photo ahead;
static int waiting_for_ahead;
static int direction = 1;
static int failed_in_a_row;
static int paused;
static int options_open;
static struct ui_slideshow_choices choices = {USUAL_SECONDS, UI_SLIDES_BY_NAME, 1};

static void build_banner(void);
static int take_source(const struct ui_slideshow_source *source);
static void sort_photos(int first);
static int compare_photos(const void *left, const void *right);
static void go_to(int position);
static void go_by(int step);
static void ask_for(int position);
static void show_ahead(void);
static void ask_for_next(void);
static void photo_failed(void);
static void drop_photo(struct photo *photo);
static void start_slide_timer(void);
static void stop_slide_timer(void);
static void slide_over(lv_timer_t *timer);
static void toggle_pause(void);
static void show_banner(void);
static void render_banner(void);
static void hide_banner(lv_timer_t *timer);
static void cancel_banner_timer(void);
static void show_options(int row);
static void close_options(void);
static void change_option(int step);
static void options_key(enum ui_key key);
static int shown_item(void);

void ui_slideshow_create(lv_obj_t *screen) {
  backdrop = lv_obj_create(screen);
  lv_obj_remove_style_all(backdrop);
  lv_obj_set_size(backdrop, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(backdrop, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(backdrop, LV_OPA_COVER, 0);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
  photo_image = lv_image_create(backdrop);
  lv_obj_center(photo_image);
  build_banner();
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

void ui_set_slideshow_choices(const struct ui_slideshow_choices *wanted) {
  choices = ui_slideshow_checked(*wanted);
}

void ui_slideshow_open(const struct ui_slideshow_source *source) {
  if (take_source(source)) return;
  ui_stop_for_photos();
  ui_screensaver_stop();
  paused = 0;
  direction = 1;
  failed_in_a_row = 0;
  int first = 0;
  while (first < photo_count - 1 && order[first] != source->first) first++;
  go_to(first);
}

void ui_slideshow_open_options(const struct ui_slideshow_source *source) {
  if (take_source(source)) return;
  options_open = 1;
  show_options(OPTION_SECONDS);
}

void ui_slideshow_close(void) {
  const int was_showing = ui_slideshow_showing();
  const int item = shown_item();
  const struct ui_media_shelf *source = shelf;
  if (options_open) ui_media_sheet_hide();
  options_open = 0;
  stop_slide_timer();
  cancel_banner_timer();
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  drop_photo(&ahead);
  lv_image_set_src(photo_image, NULL);
  drop_photo(&shown);
  waiting_for_ahead = 0;
  free(order);
  order = NULL;
  shelf = NULL;
  if (was_showing && item >= 0) ui_media_select_item(source, item);
}

int ui_slideshow_showing(void) {
  return backdrop && !lv_obj_has_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
}

void ui_slideshow_cover(int covered) {
  if (!ui_slideshow_showing()) return;
  if (covered) hide_banner(NULL);
  else if (paused) show_banner();
}

int ui_slideshow_options_open(void) {
  return options_open;
}

int ui_slideshow_handle_key(enum ui_key key) {
  if (options_open) {
    options_key(key);
    return 1;
  }
  if (key == UI_KEY_OK || key == UI_KEY_PLAY_PAUSE) toggle_pause();
  if (key == UI_KEY_LEFT || key == UI_KEY_RIGHT) {
    go_by(key == UI_KEY_LEFT ? -1 : 1);
    show_banner();
  }
  if (key == UI_KEY_INFO) {
    stop_slide_timer();
    hide_banner(NULL);
    options_open = 1;
    show_options(OPTION_SECONDS);
  }
  const int leaves = key == UI_KEY_BACK || key == UI_KEY_EXIT || key == UI_KEY_STOP ||
    key == UI_KEY_MENU || key == UI_KEY_GUIDE;
  if (leaves) ui_slideshow_close();
  return key != UI_KEY_MENU && key != UI_KEY_GUIDE;
}

int ui_slideshow_take_picture(const struct ui_media_picture *picture) {
  if (ahead.state != PHOTO_WAITING || picture->request != ahead.request) return 0;
  if (!picture->pixels) {
    ahead.state = PHOTO_FAILED;
    if (waiting_for_ahead) photo_failed();
    return 1;
  }
  ahead.state = PHOTO_READY;
  ahead.pixels = picture->pixels;
  ui_media_describe_picture(&ahead.image, picture);
  if (waiting_for_ahead) show_ahead();
  return 1;
}

static void build_banner(void) {
  banner = ui_card(backdrop, BANNER_WIDTH, BANNER_HEIGHT);
  lv_obj_set_style_pad_hor(banner, BANNER_PAD_X, 0);
  lv_obj_set_style_pad_ver(banner, BANNER_PAD_Y, 0);
  lv_obj_align(banner, LV_ALIGN_BOTTOM_MID, 0, -SCREEN_PAD);
  const int body_line = lv_font_get_line_height(ui_fonts.body);
  const int header = BANNER_HEIGHT - 2 * BANNER_PAD_Y - PROGRESS_ROOM;
  const int title_y = (header - TITLE_TO_LINE - body_line) / 2;
  const int line_y = title_y + TITLE_TO_LINE;
  title_label = ui_text(banner, ui_fonts.section, COLOUR_TEXT_1, "");
  lv_obj_align(title_label, LV_ALIGN_TOP_LEFT, 0, title_y);
  glyph = ui_glyph_create(banner, GLYPH_SIZE);
  lv_obj_align(glyph, LV_ALIGN_TOP_LEFT, 0, line_y + (body_line - GLYPH_SIZE) / 2);
  state_label = ui_text(banner, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_obj_align(state_label, LV_ALIGN_TOP_LEFT, GLYPH_SIZE + GLYPH_GAP, line_y);
  count_label = ui_text(banner, ui_fonts.meta, COLOUR_TEXT_2, "");
  lv_obj_set_width(count_label, COUNT_WIDTH);
  lv_obj_set_style_text_align(count_label, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(count_label, LV_ALIGN_TOP_RIGHT, 0,
    line_y + body_line - lv_font_get_line_height(ui_fonts.meta) - ui_px(1));
  lv_obj_t *hints = ui_hint_bar(banner, LV_SIZE_CONTENT, title_y);
  ui_key_hint(hints, "Info", "Options");
  lv_obj_align(hints, LV_ALIGN_TOP_RIGHT, 0, title_y);
  progress = lv_bar_create(banner);
  lv_obj_set_size(progress, BANNER_INNER, ui_px(4));
  lv_obj_set_style_bg_color(progress, lv_color_hex(COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(progress, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(progress, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_align(progress, LV_ALIGN_BOTTOM_LEFT, 0, ui_px(-6));
}

static int take_source(const struct ui_slideshow_source *source) {
  int *photos = malloc(sizeof *photos * (size_t)(source->shelf->count + 1));
  if (!photos) return -1;
  int count = 0;
  for (int i = 0; i < source->shelf->count; i++) {
    if (source->shelf->items[i].kind == UI_MEDIA_KIND_PHOTO) photos[count++] = i;
  }
  if (!count) {
    free(photos);
    return -1;
  }
  free(order);
  order = photos;
  photo_count = count;
  shelf = source->shelf;
  snprintf(place, sizeof place, "%s", source->place);
  snprintf(title, sizeof title, "%s", source->title);
  sort_photos(source->first);
  return 0;
}

static void sort_photos(int first) {
  qsort(order, (size_t)photo_count, sizeof *order, compare_photos);
  if (choices.order != UI_SLIDES_SHUFFLED) return;
  int *mixed = malloc(sizeof *mixed * (size_t)photo_count);
  int *sorted = malloc(sizeof *sorted * (size_t)photo_count);
  if (mixed && sorted) {
    int at = 0;
    while (at < photo_count - 1 && order[at] != first) at++;
    memcpy(sorted, order, sizeof *sorted * (size_t)photo_count);
    ui_media_fill_order(mixed, photo_count, at, 1, lv_tick_get());
    for (int i = 0; i < photo_count; i++) order[i] = sorted[mixed[i]];
  }
  free(mixed);
  free(sorted);
}

static int compare_photos(const void *left, const void *right) {
  const struct ui_media_item *one = &shelf->items[*(const int *)left];
  const struct ui_media_item *other = &shelf->items[*(const int *)right];
  if (choices.order == UI_SLIDES_BY_DATE && one->modified != other->modified) {
    return one->modified < other->modified ? -1 : 1;
  }
  char first[UI_MEDIA_PATH];
  char second[UI_MEDIA_PATH];
  ui_media_title(one, first, sizeof first);
  ui_media_title(other, second, sizeof second);
  const int difference = ui_media_name_order(first, second);
  return difference ? difference : *(const int *)left - *(const int *)right;
}

static void go_by(int step) {
  const int from = waiting_for_ahead ? ahead.position : shown.position;
  const int next = ui_media_next(from, photo_count, step, choices.repeats);
  direction = step;
  if (next < 0) {
    if (step > 0) ui_slideshow_close();
    return;
  }
  go_to(next);
}

static void go_to(int position) {
  stop_slide_timer();
  waiting_for_ahead = 1;
  if (ahead.state == PHOTO_NONE || ahead.position != position) ask_for(position);
  if (ahead.state == PHOTO_READY) show_ahead();
  else if (ahead.state == PHOTO_FAILED) photo_failed();
}

static void ask_for(int position) {
  drop_photo(&ahead);
  ahead.position = position;
  ahead.state = PHOTO_FAILED;
  char path[UI_MEDIA_PATH];
  const struct ui_media_handlers *handlers = ui_media_handlers();
  if (!handlers->picture || ui_media_shelf_path(shelf, order[position], path, sizeof path)) return;
  ahead.state = PHOTO_WAITING;
  ahead.request = ui_media_next_request();
  handlers->picture(ahead.request, place, path, SCREEN_WIDTH, SCREEN_HEIGHT, 0);
}

static void show_ahead(void) {
  const int first = !ui_slideshow_showing();
  if (first && !ui_on_menu_screen()) {
    ui_slideshow_close();
    return;
  }
  waiting_for_ahead = 0;
  failed_in_a_row = 0;
  lv_image_set_src(photo_image, NULL);
  drop_photo(&shown);
  shown = ahead;
  ahead = (struct photo){0};
  lv_image_set_src(photo_image, &shown.image);
  lv_obj_center(photo_image);
  lv_obj_remove_flag(backdrop, LV_OBJ_FLAG_HIDDEN);
  render_banner();
  if (first) {
    show_banner();
    ui_scroll_hint_view();
  }
  start_slide_timer();
  ask_for_next();
}

static void ask_for_next(void) {
  const int next = ui_media_next(shown.position, photo_count, direction, choices.repeats);
  if (next >= 0 && next != shown.position) ask_for(next);
}

static void photo_failed(void) {
  const struct ui_media_shelf *source = shelf;
  const int item = order[ahead.position];
  const int first = !ui_slideshow_showing();
  if (first || ++failed_in_a_row >= photo_count) {
    ui_slideshow_close();
    ui_media_report_problem(source, item, "photo");
    return;
  }
  const int next = ui_media_next(ahead.position, photo_count, direction, choices.repeats);
  if (next < 0) {
    waiting_for_ahead = 0;
    drop_photo(&ahead);
    if (direction > 0) ui_slideshow_close();
    else start_slide_timer();
    return;
  }
  go_to(next);
}

static void drop_photo(struct photo *photo) {
  if (photo->pixels) lv_image_cache_drop(&photo->image);
  free(photo->pixels);
  *photo = (struct photo){0};
}

static void start_slide_timer(void) {
  stop_slide_timer();
  if (paused || options_open || photo_count < 2) return;
  slide_timer = lv_timer_create(slide_over, (uint32_t)choices.seconds * 1000, NULL);
  lv_timer_set_repeat_count(slide_timer, 1);
}

static void stop_slide_timer(void) {
  if (slide_timer) lv_timer_delete(slide_timer);
  slide_timer = NULL;
}

static void slide_over(lv_timer_t *timer) {
  (void)timer;
  slide_timer = NULL;
  go_by(1);
}

static void toggle_pause(void) {
  paused = !paused;
  if (paused) stop_slide_timer();
  else if (!waiting_for_ahead) start_slide_timer();
  show_banner();
}

static void show_banner(void) {
  if (!ui_slideshow_showing()) return;
  render_banner();
  lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
  cancel_banner_timer();
  if (paused) return;
  banner_timer = lv_timer_create(hide_banner, BANNER_SHOW_MS, NULL);
  lv_timer_set_repeat_count(banner_timer, 1);
}

static void render_banner(void) {
  char fitted[UI_LONG_TEXT];
  ui_text_fit(fitted, sizeof fitted, title_label, title, BANNER_INNER - COUNT_WIDTH, 1);
  lv_label_set_text(title_label, fitted);
  lv_label_set_text(state_label, paused ? "Paused" : "Slideshow");
  ui_glyph_set(glyph, paused ? UI_GLYPH_PAUSE : UI_GLYPH_PLAY, 0);
  lv_label_set_text_fmt(count_label, "%d / %d", shown.position + 1, photo_count);
  lv_bar_set_range(progress, 0, photo_count);
  lv_bar_set_value(progress, shown.position + 1, LV_ANIM_OFF);
}

static void hide_banner(lv_timer_t *timer) {
  if (timer) banner_timer = NULL;
  else cancel_banner_timer();
  lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
}

static void cancel_banner_timer(void) {
  if (banner_timer) lv_timer_delete(banner_timer);
  banner_timer = NULL;
}

static void show_options(int row) {
  char detail[UI_LONG_TEXT * 2];
  snprintf(detail, sizeof detail, "%s · %d %s", title, photo_count,
    photo_count == 1 ? "photo" : "photos");
  const struct ui_media_sheet sheet = {
    .title = "Slideshow", .detail = detail, .percent = -1,
    .rows = {"Show each photo for", "Order", "Repeat"},
    .values = {ui_slide_seconds_name(choices.seconds), ui_slide_order_name(choices.order),
      choices.repeats ? "On" : "Off"},
    .count = OPTION_COUNT,
  };
  ui_media_sheet_show(&sheet, row);
}

static void options_key(enum ui_key key) {
  if (key == UI_KEY_UP || key == UI_KEY_DOWN) ui_media_sheet_step(key == UI_KEY_UP ? -1 : 1);
  if (key == UI_KEY_LEFT || key == UI_KEY_RIGHT || key == UI_KEY_OK) {
    change_option(key == UI_KEY_LEFT ? -1 : 1);
  }
  const int closes = key == UI_KEY_BACK || key == UI_KEY_INFO || key == UI_KEY_EXIT ||
    key == UI_KEY_STOP || key == UI_KEY_MENU;
  if (closes) close_options();
}

static void change_option(int step) {
  const int row = ui_media_sheet_row();
  if (row == OPTION_SECONDS) choices.seconds = ui_slide_seconds_step(choices.seconds, step);
  if (row == OPTION_REPEAT) choices.repeats = !choices.repeats;
  if (row == OPTION_ORDER) {
    choices.order = (enum ui_slide_order)ui_wrap_row((int)choices.order, UI_SLIDE_ORDER_COUNT,
      step);
    const int item = shown_item();
    sort_photos(item);
    while (item >= 0 && order[shown.position] != item) {
      shown.position = (shown.position + 1) % photo_count;
    }
  }
  if (ui_media_handlers()->save_slideshow) ui_media_handlers()->save_slideshow(&choices);
  show_options(row);
}

static void close_options(void) {
  options_open = 0;
  ui_media_sheet_hide();
  if (!ui_slideshow_showing()) {
    ui_slideshow_close();
    return;
  }
  waiting_for_ahead = 0;
  ask_for_next();
  show_banner();
  start_slide_timer();
}

static int shown_item(void) {
  return order && shown.state == PHOTO_READY ? order[shown.position] : -1;
}

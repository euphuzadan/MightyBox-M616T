#ifndef FREETVBOX_UI_MEDIA_INTERNAL_H
#define FREETVBOX_UI_MEDIA_INTERNAL_H

#include "ui_internal.h"
#include "ui_media_rules.h"

#define UI_MEDIA_SHEET_ROWS 4

enum ui_media_icon {
  UI_MEDIA_ICON_FOLDER,
  UI_MEDIA_ICON_VIDEO,
  UI_MEDIA_ICON_MUSIC,
  UI_MEDIA_ICON_PHOTO,
  UI_MEDIA_ICON_STICK,
  UI_MEDIA_ICON_COMPUTER,
  UI_MEDIA_ICON_DRIVE,
  UI_MEDIA_ICON_COUNT,
};

struct ui_media_now {
  char title[UI_LONG_TEXT * 2];
  char line[UI_LONG_TEXT * 2];
  char next[UI_LONG_TEXT * 2];
  enum ui_media_kind kind;
};

struct ui_media_sheet {
  const char *title;
  const char *detail;
  int percent;
  const char *rows[UI_MEDIA_SHEET_ROWS];
  const char *values[UI_MEDIA_SHEET_ROWS];
  int count;
};

struct ui_slideshow_source {
  const struct ui_media_shelf *shelf;
  const char *place;
  const char *title;
  int first;
};

lv_obj_t *ui_media_icon_create(lv_obj_t *parent, int size, uint32_t colour);
void ui_media_icon_set(lv_obj_t *icon, enum ui_media_icon kind);
void ui_media_describe_picture(lv_image_dsc_t *image, const struct ui_media_picture *picture);

void ui_media_sheet_create(lv_obj_t *screen);
void ui_media_sheet_show(const struct ui_media_sheet *sheet, int selected);
void ui_media_sheet_hide(void);
int ui_media_sheet_open(void);
int ui_media_sheet_row(void);
void ui_media_sheet_step(int delta);

void ui_media_create(lv_obj_t *panel);
void ui_media_show(int shown);
void ui_media_focus(int lit);
int ui_media_in_folder(void);
int ui_media_items(void);
int ui_media_at_top(void);
int ui_media_paged(void);
void ui_media_select_last(void);
void ui_media_select_item(const struct ui_media_shelf *source, int index);
int ui_media_handle_key(enum ui_key key);
void ui_media_scan(void);
void ui_media_report_problem(const struct ui_media_shelf *source, int index,
  const char *refusal);
void ui_media_place_lost(const char *what);

const struct ui_media_now *ui_media_now(void);
void ui_media_lock_key(char *out, size_t size);
void ui_media_cancel_waiting_start(void);
void ui_media_close_sheet(void);
void ui_media_begin(int allowed);
int ui_media_change_track(int step);
void ui_media_stopped(void);
void ui_media_resume_here(int seconds);
void ui_media_expected_progress(int *position_seconds, int *length_seconds);
int ui_parental_media_allowed(enum ui_media_kind kind, const char *key);
int ui_parental_strict_media(enum ui_media_kind kind);

void ui_watch_media(void);
void ui_leave_media(void);
void ui_media_now_changed(void);
void ui_stop_for_photos(void);

const struct ui_media_handlers *ui_media_handlers(void);
unsigned ui_media_next_request(void);

void ui_slideshow_create(lv_obj_t *screen);
void ui_slideshow_open(const struct ui_slideshow_source *source);
void ui_slideshow_open_options(const struct ui_slideshow_source *source);
void ui_slideshow_close(void);
int ui_slideshow_showing(void);
void ui_slideshow_cover(int covered);
int ui_slideshow_options_open(void);
int ui_slideshow_handle_key(enum ui_key key);
int ui_slideshow_take_picture(const struct ui_media_picture *picture);

#endif

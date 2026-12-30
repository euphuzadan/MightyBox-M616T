#ifndef FREETVBOX_UI_SETTINGS_ROWS_H
#define FREETVBOX_UI_SETTINGS_ROWS_H

#include "ui_internal.h"

#define UI_SETTINGS_LEAD_FLAG LV_OBJ_FLAG_USER_1

lv_obj_t *ui_settings_list(lv_obj_t *page, int shown_rows);
int ui_settings_row_y(int row);
void ui_settings_close_page(void);
int ui_settings_heading_line(const lv_font_t *font);
void ui_settings_show_row(lv_obj_t *list, lv_obj_t *row);
lv_obj_t *ui_settings_row_create(lv_obj_t *list, const char *title);
lv_obj_t *ui_settings_noted_row_create(lv_obj_t *list);
void ui_settings_noted_row_set(lv_obj_t *row, const char *title, const char *note);
lv_obj_t *ui_settings_choice_create(lv_obj_t *list, const char *title);
lv_obj_t *ui_settings_numbered_choice_create(lv_obj_t *list);
void ui_settings_numbered_choice_set(lv_obj_t *row, int number, const char *title);
void ui_settings_row_set_value(lv_obj_t *row, const char *value);
void ui_settings_row_mark_chosen(lv_obj_t *row, int chosen);
void ui_settings_row_focus(lv_obj_t *row, int focused);
void ui_settings_row_dim(lv_obj_t *row, int row_focused);
lv_obj_t *ui_settings_question_create(lv_obj_t *page);
lv_obj_t *ui_settings_question_list(lv_obj_t *page, lv_obj_t *question);
void ui_settings_question_ask(lv_obj_t *question, lv_obj_t *list, const char *text);
lv_obj_t *ui_settings_note_create(lv_obj_t *page, int rows_above);

#endif

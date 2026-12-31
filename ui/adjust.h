#pragma once
enum { ADJ_OPEN, ADJ_STEP, ADJ_KEEP, ADJ_UNDO, ADJ_RESET };
int adjust_picture(int action,int row,int delta,int *values);
int adjust_picture_supported(void);
void ui_set_adjust_handler(int (*handler)(int,int,int,int *));

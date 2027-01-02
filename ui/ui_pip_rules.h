#ifndef FREETVBOX_UI_PIP_RULES_H
#define FREETVBOX_UI_PIP_RULES_H

#include "ui.h"

#define UI_PIP_CORNER_COUNT 4
#define UI_PIP_DEFAULT_CORNER 1

enum ui_pip_corner { UI_PIP_TOP_LEFT, UI_PIP_TOP_RIGHT, UI_PIP_BOTTOM_RIGHT, UI_PIP_BOTTOM_LEFT };

enum ui_pip_action {
  UI_PIP_ACTION_NONE,
  UI_PIP_ACTION_IGNORE,
  UI_PIP_ACTION_FOCUS,
  UI_PIP_ACTION_SWAP,
  UI_PIP_ACTION_CORNER_CLOCKWISE,
  UI_PIP_ACTION_CORNER_ANTICLOCKWISE,
  UI_PIP_ACTION_CLOSE,
  UI_PIP_ACTION_PAUSE_MESSAGE,
};

int ui_pip_corner_checked(int corner);
int ui_pip_corner_turn(int corner, int step);
enum ui_pip_action ui_pip_key_action(enum ui_key key, int details_open);
int ui_pip_marks_on_right(int corner);
int ui_pip_step_past(int next, int other, int start);

#endif

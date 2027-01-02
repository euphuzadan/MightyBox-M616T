#include "ui_pip_rules.h"

static int moves_focus_or_window(enum ui_key key);

int ui_pip_corner_checked(int corner) {
  return corner >= 0 && corner < UI_PIP_CORNER_COUNT ? corner : UI_PIP_DEFAULT_CORNER;
}

int ui_pip_corner_turn(int corner, int step) {
  const int from = ui_pip_corner_checked(corner);
  return ((from + step) % UI_PIP_CORNER_COUNT + UI_PIP_CORNER_COUNT) % UI_PIP_CORNER_COUNT;
}

enum ui_pip_action ui_pip_key_action(enum ui_key key, int details_open) {
  if (key == UI_KEY_GREEN) return UI_PIP_ACTION_SWAP;
  if (details_open) return moves_focus_or_window(key) ? UI_PIP_ACTION_IGNORE : UI_PIP_ACTION_NONE;
  if (key == UI_KEY_OK) return UI_PIP_ACTION_FOCUS;
  if (key == UI_KEY_RIGHT) return UI_PIP_ACTION_CORNER_CLOCKWISE;
  if (key == UI_KEY_LEFT) return UI_PIP_ACTION_CORNER_ANTICLOCKWISE;
  if (key == UI_KEY_EXIT) return UI_PIP_ACTION_CLOSE;
  const int pauses = key == UI_KEY_PLAY_PAUSE || key == UI_KEY_REWIND ||
    key == UI_KEY_FAST_FORWARD;
  return pauses ? UI_PIP_ACTION_PAUSE_MESSAGE : UI_PIP_ACTION_NONE;
}

int ui_pip_marks_on_right(int corner) {
  return corner == UI_PIP_BOTTOM_LEFT;
}

int ui_pip_step_past(int next, int other, int start) {
  return next == other && other != start;
}

static int moves_focus_or_window(enum ui_key key) {
  return key == UI_KEY_OK || key == UI_KEY_LEFT || key == UI_KEY_RIGHT;
}

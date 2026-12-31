#ifndef FREETVBOX_UI_KIDS_INTRO_MOTION_H
#define FREETVBOX_UI_KIDS_INTRO_MOTION_H

#include <stdint.h>

#define UI_KIDS_INTRO_ENDING_ONLY (-1)
#define UI_KIDS_INTRO_NAME "MightyBox Kids"
#define UI_KIDS_INTRO_WIDTH 1280
#define UI_KIDS_INTRO_HEIGHT 720
#define UI_KIDS_INTRO_LETTER_SIZE 150
#define UI_KIDS_INTRO_LETTER_FLOOR 446
#define UI_KIDS_INTRO_CHIPS 4
#define UI_KIDS_INTRO_LETTERS 13
#define UI_KIDS_INTRO_SHELVES 3
#define UI_KIDS_INTRO_CARDS 4
#define UI_KIDS_INTRO_HEAD_LETTERS 4
#define UI_KIDS_INTRO_CORNERS 2
#define UI_KIDS_INTRO_SHAPES 88

enum ui_kids_shape_kind {
  UI_KIDS_SHAPE_BOX,
  UI_KIDS_SHAPE_LETTER,
  UI_KIDS_SHAPE_PIECE,
  UI_KIDS_SHAPE_ICON,
};

struct ui_kids_shape {
  int id;
  enum ui_kids_shape_kind kind;
  int letter;
  float x;
  float y;
  float width;
  float height;
  float corner;
  float degrees;
  float scale;
  float shift;
  uint32_t colour;
};

struct ui_kids_frame {
  uint32_t background;
  int count;
  struct ui_kids_shape shapes[UI_KIDS_INTRO_SHAPES];
};

struct ui_kids_letter {
  float x;
  float left;
  float right;
  float up;
  float down;
  int place;
  int chip;
  int order;
};

struct ui_kids_word {
  struct ui_kids_letter letters[UI_KIDS_INTRO_LETTERS];
  float lefts[UI_KIDS_INTRO_CHIPS];
  float rights[UI_KIDS_INTRO_CHIPS];
};

struct ui_kids_ending_shelf {
  int cards;
  float card_y;
  float mark_y;
};

struct ui_kids_ending_head {
  float left;
  float right;
  float top;
  float floor;
  float bar;
  float edges[UI_KIDS_INTRO_HEAD_LETTERS + 1];
};

struct ui_kids_ending_corner {
  float x;
  float y;
  float width;
  float height;
};

struct ui_kids_ending {
  struct ui_kids_ending_shelf shelves[UI_KIDS_INTRO_SHELVES];
  struct ui_kids_ending_head head;
  struct ui_kids_ending_corner corners[UI_KIDS_INTRO_CORNERS];
  float mark_x;
  float mark_size;
  float first_card_x;
  float card_pitch;
  float card_width;
  float card_height;
  float card_corner;
  float ring_width;
  int ring_shelf;
  float ring_x;
};

int ui_kids_intro_count(void);
const char *ui_kids_intro_name(int animation);
int ui_kids_intro_named(const char *name);
int ui_kids_intro_blank_ms(int animation);
int ui_kids_intro_film_ms(int animation);
int ui_kids_intro_ending_ms(const struct ui_kids_ending *ending);

void ui_kids_intro_measure(struct ui_kids_word *word);
void ui_kids_intro_film(int animation, int at_ms, const struct ui_kids_word *word,
  struct ui_kids_frame *frame);
void ui_kids_intro_ending(const struct ui_kids_ending *ending, int at_ms,
  struct ui_kids_frame *frame);

#endif

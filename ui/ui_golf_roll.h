#ifndef FREETVBOX_UI_GOLF_ROLL_H
#define FREETVBOX_UI_GOLF_ROLL_H

#include "ui_golf_rules.h"

#define GOLF_DIMPLES 36

struct golf_roll {
  float turn[9];
};

struct golf_dimple {
  float depth;
  float shadow;
};

void golf_roll_reset(struct golf_roll *roll);
void golf_roll_turn(struct golf_roll *roll, float moved_x, float moved_y);
struct golf_dimple golf_roll_dimple(const struct golf_roll *roll, float x, float y);
int golf_roll_visible_dimples(const struct golf_roll *roll, float (*centres)[3], int limit);
float golf_roll_dimple_size(void);

#endif

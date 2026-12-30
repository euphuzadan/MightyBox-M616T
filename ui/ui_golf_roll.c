#include "ui_golf_roll.h"

#include <math.h>
#include <pthread.h>

#define TURN_LIMIT 0.25f
#define DIMPLE_REACH 0.3f
#define GOLDEN_TURN 2.39996323f
#define LIGHT_ACROSS -0.70710678f
#define LIGHT_DOWN -0.70710678f
#define TINY 1e-6f

static float dimples[GOLF_DIMPLES][3];
static float dimple_edge;
static pthread_once_t dimples_placed = PTHREAD_ONCE_INIT;

static void place_dimples(void);
static void spin(float *turn, const float *by);
static void square_up(float *turn);
static void body_point(const float *turn, const float view[3], float body[3]);
static void view_point(const float *turn, const float body[3], float view[3]);
static float dot3(const float *a, const float *b);

void golf_roll_reset(struct golf_roll *roll) {
  *roll = (struct golf_roll){{1, 0, 0, 0, 1, 0, 0, 0, 1}};
  pthread_once(&dimples_placed, place_dimples);
}

void golf_roll_turn(struct golf_roll *roll, float moved_x, float moved_y) {
  const float moved = hypotf(moved_x, moved_y);
  if (moved < TINY) return;
  const float angle = fminf(moved / GOLF_BALL_RADIUS, TURN_LIMIT);
  const float axis[3] = {-moved_y / moved, moved_x / moved, 0};
  const float c = cosf(angle);
  const float s = sinf(angle);
  const float t = 1 - c;
  const float by[9] = {
    t * axis[0] * axis[0] + c, t * axis[0] * axis[1] - s * axis[2],
    t * axis[0] * axis[2] + s * axis[1], t * axis[0] * axis[1] + s * axis[2],
    t * axis[1] * axis[1] + c, t * axis[1] * axis[2] - s * axis[0],
    t * axis[0] * axis[2] - s * axis[1], t * axis[1] * axis[2] + s * axis[0],
    t * axis[2] * axis[2] + c,
  };
  spin(roll->turn, by);
  square_up(roll->turn);
}

struct golf_dimple golf_roll_dimple(const struct golf_roll *roll, float x, float y) {
  const float squared = x * x + y * y;
  if (squared >= 1) return (struct golf_dimple){0, 0};
  const float view[3] = {x, y, sqrtf(1 - squared)};
  float body[3];
  body_point(roll->turn, view, body);
  int nearest = 0;
  float closest = -2;
  for (int i = 0; i < GOLF_DIMPLES; i++) {
    const float along = dot3(body, dimples[i]);
    if (along <= closest) continue;
    closest = along;
    nearest = i;
  }
  if (closest <= dimple_edge) return (struct golf_dimple){0, 0};
  const float depth = (closest - dimple_edge) / (1 - dimple_edge);
  const float *centre = dimples[nearest];
  const float offset[3] = {body[0] - centre[0] * closest, body[1] - centre[1] * closest,
    body[2] - centre[2] * closest};
  float seen[3];
  view_point(roll->turn, offset, seen);
  const float length = hypotf(seen[0], seen[1]);
  const float shadow = length < TINY ? 0
    : (seen[0] * LIGHT_ACROSS + seen[1] * LIGHT_DOWN) / length;
  return (struct golf_dimple){depth, shadow};
}

int golf_roll_visible_dimples(const struct golf_roll *roll, float (*centres)[3], int limit) {
  int count = 0;
  for (int i = 0; i < GOLF_DIMPLES && count < limit; i++) {
    float view[3];
    view_point(roll->turn, dimples[i], view);
    if (view[2] <= 0) continue;
    centres[count][0] = view[0];
    centres[count][1] = view[1];
    centres[count][2] = view[2];
    count++;
  }
  return count;
}

float golf_roll_dimple_size(void) {
  return DIMPLE_REACH;
}

static void place_dimples(void) {
  for (int i = 0; i < GOLF_DIMPLES; i++) {
    const float height = 1 - 2 * ((float)i + 0.5f) / GOLF_DIMPLES;
    const float across = sqrtf(1 - height * height);
    const float angle = GOLDEN_TURN * (float)i;
    dimples[i][0] = cosf(angle) * across;
    dimples[i][1] = sinf(angle) * across;
    dimples[i][2] = height;
  }
  dimple_edge = cosf(DIMPLE_REACH);
}

static void spin(float *turn, const float *by) {
  float out[9];
  for (int row = 0; row < 3; row++) {
    for (int column = 0; column < 3; column++) {
      out[row * 3 + column] = by[row * 3] * turn[column] + by[row * 3 + 1] * turn[3 + column] +
        by[row * 3 + 2] * turn[6 + column];
    }
  }
  for (int i = 0; i < 9; i++) turn[i] = out[i];
}

static void square_up(float *turn) {
  float *first = turn;
  float *second = turn + 3;
  float *third = turn + 6;
  const float first_length = sqrtf(dot3(first, first));
  for (int i = 0; i < 3; i++) first[i] /= first_length;
  const float lean = dot3(first, second);
  for (int i = 0; i < 3; i++) second[i] -= first[i] * lean;
  const float second_length = sqrtf(dot3(second, second));
  for (int i = 0; i < 3; i++) second[i] /= second_length;
  third[0] = first[1] * second[2] - first[2] * second[1];
  third[1] = first[2] * second[0] - first[0] * second[2];
  third[2] = first[0] * second[1] - first[1] * second[0];
}

static void body_point(const float *turn, const float view[3], float body[3]) {
  for (int i = 0; i < 3; i++) {
    body[i] = turn[i] * view[0] + turn[3 + i] * view[1] + turn[6 + i] * view[2];
  }
}

static void view_point(const float *turn, const float body[3], float view[3]) {
  for (int i = 0; i < 3; i++) view[i] = dot3(turn + 3 * i, body);
}

static float dot3(const float *a, const float *b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

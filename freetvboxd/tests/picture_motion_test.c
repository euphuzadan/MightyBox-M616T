#include <assert.h>
#include <stdio.h>
#include "picture_motion.h"

static void test_a_moving_picture_is_never_frozen(void) {
  struct picture_motion motion;
  picture_motion_begin(&motion, 0);
  for (int second = 1; second < 900; second++) {
    assert(!picture_motion_look(&motion, (uint32_t)second * 45000U, second * 1000));
    assert(!picture_motion_frozen(&motion, second * 1000));
  }
  assert(picture_motion_proven(&motion));
}

static void test_a_picture_that_stops_is_frozen_after_the_limit(void) {
  struct picture_motion motion;
  picture_motion_begin(&motion, 0);
  picture_motion_look(&motion, 7, 1000);
  assert(picture_motion_look(&motion, 7, 1000 + PICTURE_MOTION_FROZEN_MS - 1) ==
    PICTURE_MOTION_FROZEN_MS - 1);
  assert(!picture_motion_frozen(&motion, 1000 + PICTURE_MOTION_FROZEN_MS - 1));
  assert(picture_motion_frozen(&motion, 1000 + PICTURE_MOTION_FROZEN_MS));
  assert(!picture_motion_proven(&motion));
}

static void test_a_new_picture_gets_time_to_start(void) {
  struct picture_motion motion;
  const int64_t limit = PICTURE_MOTION_START_MS + PICTURE_MOTION_FROZEN_MS;
  picture_motion_begin(&motion, 0);
  assert(!picture_motion_look(&motion, 0, PICTURE_MOTION_START_MS));
  assert(!picture_motion_frozen(&motion, limit - 1));
  assert(picture_motion_frozen(&motion, limit));
}

int main(void) {
  test_a_moving_picture_is_never_frozen();
  test_a_picture_that_stops_is_frozen_after_the_limit();
  test_a_new_picture_gets_time_to_start();
  puts("picture_motion_test OK");
  return 0;
}

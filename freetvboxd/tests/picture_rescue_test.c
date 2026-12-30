#include <assert.h>
#include <stdio.h>
#include "picture_rescue.h"

#define SAMPLES 24
#define FIRST_STILL 2
#define FIFO 1572864U

static const uint32_t video[SAMPLES] = {
  1023752936, 1023920336, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036,
  1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036,
  1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1023995036, 1024114736,
};
static const uint32_t sound[SAMPLES] = {
  30009, 30110, 30269, 30428, 30588, 30748, 30906, 31064, 31224, 31385, 31544, 31704, 31838, 31998,
  32104, 32263, 32422, 32581, 32740, 32899, 33057, 33216, 33374, 33404,
};

int main(void) {
  struct picture_rescue rescue = {0};
  int64_t now_ms = 5900000;
  int64_t still_ms = 0;
  picture_rescue_begin(&rescue, now_ms);
  for (int second = 0; second < 10; second++, now_ms += 1000) {
    const struct picture_look look = {PICTURE_FROM_LIVE, 1023300000U + (uint32_t)second * 45000U,
      29700U + (uint32_t)second * 31U, FIFO / 4, FIFO};
    assert(!picture_rescue_look(&rescue, &look, now_ms, &still_ms));
  }
  int64_t acted_ms[PICTURE_RESCUE_GIVE_UP + 1] = {0};
  int64_t froze_ms = 0;
  for (int second = 0; second < (SAMPLES - 1) * 5; second++, now_ms += 1000) {
    const int sample = second / 5;
    const uint32_t part = (uint32_t)(second % 5);
    const struct picture_look look = {PICTURE_FROM_LIVE,
      video[sample] + (video[sample + 1] - video[sample]) / 5 * part,
      sound[sample] + (sound[sample + 1] - sound[sample]) / 5 * part, FIFO, FIFO};
    if (second == FIRST_STILL * 5) froze_ms = now_ms;
    const enum picture_rescue_action action = picture_rescue_look(&rescue, &look, now_ms,
      &still_ms);
    if (action && !acted_ms[action]) acted_ms[action] = now_ms - froze_ms;
  }
  assert(acted_ms[PICTURE_RESCUE_FLUSH] == 8000);
  assert(acted_ms[PICTURE_RESCUE_START_AGAIN] == 13000);
  assert(acted_ms[PICTURE_RESCUE_RETUNE] == 18000);
  assert(acted_ms[PICTURE_RESCUE_GIVE_UP] == 23000);
  puts("picture_rescue_test OK");
  return 0;
}

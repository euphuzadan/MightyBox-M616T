#ifndef FREETVBOX_SCREEN_COPY_H
#define FREETVBOX_SCREEN_COPY_H

#include <stdint.h>

#define SCREEN_COPY_WAITS_SWITCH "/tmp/freetvbox-screen-copy-waits"
#define SCREEN_COPY_MEASURES 3

struct screen_copy_vendor {
  void (*set_event)(void *event);
  int (*take_event)(void *event);
  int (*update_screen)(void);
  int64_t (*now_us)(void);
  void (*pause_us)(unsigned microseconds);
  int (*switched_off)(void);
};

void screen_copy_use(const struct screen_copy_vendor *vendor);
void screen_copy_open(const uint8_t *settings, int two_framebuffers);
int screen_copy_show(void);
int screen_copy_idle(void);
void screen_copy_wait(void);
void screen_copy_settle(void);
void screen_copy_hold_engine(void);
int screen_copy_wait_for_engine(void);
void screen_copy_release_engine(void);
int screen_copy_known(void);
void screen_copy_measure_again(void);
int screen_copy_overlaps(void);
uint32_t screen_copy_us(uint32_t last_call_us);

#endif

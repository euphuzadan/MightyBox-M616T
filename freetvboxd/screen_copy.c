#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "screen_copy.h"

#define GRAPHICS_CALLBACK 12
#define GRAPHICS_EVENT 16
#define SECOND_CALLBACK 24
#define WAIT_STEP_US 200
#define WAIT_LIMIT_US 60000
#define MISSED_WAITS_LIMIT 3

static pthread_mutex_t engine_lock = PTHREAD_MUTEX_INITIALIZER;
static struct screen_copy_vendor vendor;
static int known;
static void *finished_event;
static int measures_left;
static uint32_t measured_us;
static int64_t started_us;
static int in_flight;
static int missed_waits;

static int may_overlap(void);
static int idle_now(void);
static void wait_until_idle(void);
static void note_length(void);
static uint32_t word_at(const uint8_t *settings, int offset);
static void note_measure(uint32_t spent_us);

void screen_copy_use(const struct screen_copy_vendor *functions) {
  vendor = *functions;
}

void screen_copy_open(const uint8_t *settings, int two_framebuffers) {
  const uint32_t callback = settings ? word_at(settings, GRAPHICS_CALLBACK) : 0;
  const uint32_t event = settings ? word_at(settings, GRAPHICS_EVENT) : 0;
  pthread_mutex_lock(&engine_lock);
  if (known) wait_until_idle();
  known = two_framebuffers && callback && event && callback == word_at(settings, SECOND_CALLBACK);
  finished_event = known ? (void *)(uintptr_t)event : NULL;
  missed_waits = 0;
  pthread_mutex_unlock(&engine_lock);
  screen_copy_measure_again();
  printf("FREETVBOXD SCREEN COPY OPEN KNOWN=%d\n", known);
}

int screen_copy_show(void) {
  pthread_mutex_lock(&engine_lock);
  if (!known) {
    const int result = vendor.update_screen();
    pthread_mutex_unlock(&engine_lock);
    return result;
  }
  wait_until_idle();
  const int overlaps = !measures_left && may_overlap();
  if (overlaps) vendor.set_event(finished_event);
  else vendor.take_event(finished_event);
  started_us = vendor.now_us();
  const int result = vendor.update_screen();
  in_flight = overlaps;
  if (!overlaps && measures_left) note_measure((uint32_t)(vendor.now_us() - started_us));
  pthread_mutex_unlock(&engine_lock);
  return result;
}

int screen_copy_idle(void) {
  pthread_mutex_lock(&engine_lock);
  const int idle = idle_now();
  pthread_mutex_unlock(&engine_lock);
  return idle;
}

void screen_copy_wait(void) {
  pthread_mutex_lock(&engine_lock);
  wait_until_idle();
  pthread_mutex_unlock(&engine_lock);
}

void screen_copy_settle(void) {
  screen_copy_hold_engine();
  screen_copy_release_engine();
}

void screen_copy_hold_engine(void) {
  pthread_mutex_lock(&engine_lock);
  wait_until_idle();
  if (known) vendor.take_event(finished_event);
}

int screen_copy_wait_for_engine(void) {
  if (!known) return 1;
  const int64_t give_up_us = vendor.now_us() + WAIT_LIMIT_US;
  while (!vendor.take_event(finished_event)) {
    if (vendor.now_us() >= give_up_us) return 1;
    vendor.pause_us(WAIT_STEP_US);
  }
  return 0;
}

void screen_copy_release_engine(void) {
  pthread_mutex_unlock(&engine_lock);
}

int screen_copy_known(void) {
  return known;
}

void screen_copy_measure_again(void) {
  measures_left = SCREEN_COPY_MEASURES;
  measured_us = 0;
}

int screen_copy_overlaps(void) {
  return known && !measures_left && may_overlap();
}

uint32_t screen_copy_us(uint32_t last_call_us) {
  return screen_copy_overlaps() && measured_us > last_call_us ? measured_us : last_call_us;
}

static int may_overlap(void) {
  return missed_waits < MISSED_WAITS_LIMIT && !vendor.switched_off();
}

static int idle_now(void) {
  if (in_flight && vendor.take_event(finished_event)) in_flight = 0;
  return !in_flight;
}

static void wait_until_idle(void) {
  if (idle_now()) return;
  const int64_t give_up_us = started_us + WAIT_LIMIT_US;
  while (!idle_now()) {
    if (vendor.now_us() < give_up_us) {
      vendor.pause_us(WAIT_STEP_US);
      if (idle_now()) note_length();
      continue;
    }
    in_flight = 0;
    missed_waits++;
    printf("FREETVBOXD SCREEN COPY WAIT MISSED COUNT=%d\n", missed_waits);
  }
}

static void note_length(void) {
  const uint32_t spent_us = (uint32_t)(vendor.now_us() - started_us);
  if (spent_us <= measured_us || spent_us > measured_us + measured_us / 2) return;
  if (spent_us > measured_us + 1000) {
    printf("FREETVBOXD SCREEN COPY LONGER_US=%u BEFORE_US=%u\n", spent_us, measured_us);
  }
  measured_us = spent_us;
}

static uint32_t word_at(const uint8_t *settings, int offset) {
  uint32_t value;
  memcpy(&value, settings + offset, sizeof value);
  return value;
}

static void note_measure(uint32_t spent_us) {
  if (spent_us > measured_us) measured_us = spent_us;
  measures_left--;
  if (measures_left) return;
  printf("FREETVBOXD SCREEN COPY MEASURED_US=%u OVERLAPS=%d\n", measured_us, may_overlap());
}

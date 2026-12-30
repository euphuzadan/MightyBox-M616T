#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "scan_turns.h"

#define WINDOW_MS 1000
#define LONGEST_WAIT_MS 100
#define GROWTH_POLL_MS 2000

static void wait_for_orders(struct scan_turns *turns, int64_t wait_ms);
static void obey_line(struct scan_turns *turns);
static int64_t clock_ms(void);

void scan_turns_begin(struct scan_turns *turns, int orders) {
  *turns = (struct scan_turns){.orders = orders, .window_began_ms = clock_ms()};
}

int scan_turns_take(void *context, int at_the_end, size_t bytes) {
  struct scan_turns *turns = context;
  if (at_the_end) {
    if (!turns->follows || turns->finish) return 0;
    wait_for_orders(turns, GROWTH_POLL_MS);
    return 1;
  }
  wait_for_orders(turns, 0);
  for (;;) {
    const int64_t now = clock_ms();
    if (now - turns->window_began_ms >= WINDOW_MS) {
      turns->window_began_ms = now;
      turns->window_bytes = 0;
    }
    const int64_t wait = scan_turns_wait_ms(turns, now);
    if (wait <= 0) break;
    wait_for_orders(turns, wait < LONGEST_WAIT_MS ? wait : LONGEST_WAIT_MS);
  }
  turns->window_bytes += bytes;
  return 1;
}

int64_t scan_turns_wait_ms(const struct scan_turns *turns, int64_t now_ms) {
  if (turns->kb_per_second <= 0) return 0;
  const int64_t earned_ms = (int64_t)(turns->window_bytes * 1000 / 1024) / turns->kb_per_second;
  return turns->window_began_ms + earned_ms - now_ms;
}

void scan_turns_obey(struct scan_turns *turns, const char *text, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if (text[i] == '\n') obey_line(turns);
    else if (turns->line_length + 1 < sizeof turns->line) {
      turns->line[turns->line_length++] = text[i];
    }
  }
}

static void wait_for_orders(struct scan_turns *turns, int64_t wait_ms) {
  if (turns->orders < 0) {
    const struct timespec pause = {wait_ms / 1000, (long)(wait_ms % 1000) * 1000000};
    if (wait_ms > 0) nanosleep(&pause, NULL);
    return;
  }
  struct pollfd orders = {.fd = turns->orders, .events = POLLIN};
  if (poll(&orders, 1, (int)wait_ms) <= 0) return;
  char text[64];
  const ssize_t got = read(turns->orders, text, sizeof text);
  if (got > 0) scan_turns_obey(turns, text, (size_t)got);
  if (got != 0) return;
  turns->orders = -1;
  turns->finish = 1;
}

static void obey_line(struct scan_turns *turns) {
  turns->line[turns->line_length] = 0;
  turns->line_length = 0;
  int pace = 0;
  if (sscanf(turns->line, "PACE %d", &pace) == 1 && pace >= 0) turns->kb_per_second = pace;
  if (!strcmp(turns->line, "FINISH")) turns->finish = 1;
}

static int64_t clock_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "player.h"
#include "pretend_player.h"

#define PRESS_LIMIT 52
#define WALK_PRESSES 50
#define SETTLED -1
#define ANY_GAP 1000000000
#define NEVER -1
#define SETTLE_LIMIT_MS 20000
#define STOP_LIMIT_MS 2000
#define SLOW_STOPS_MS 2000
#define LOOK_MS 100
#define WATCH_MS 6000
#define MOVED_MS 1000
#define BACK_LIMIT_MS 1000
#define LOOKS 3
#define PLACE_SLACK_MS 3000
#define NEW_CLOCK_SLACK_MS 10000
#define TOLD_SLACK_MS 2500
#define LIVE_EDGE_MS 6000
#define FAST 8
#define SKIP_MS 60000
#define END_MARGIN_MS 5000
#define LONGEST_GROWTH_STEP_MS 10000
#define FORWARD_ENDS_BEFORE_MS 30000
#define SPREAD 7368787ULL
#define SEEK_TO_MS 1200000
#define FASTEST_TEMPO 150
#define CHILD_SECONDS 60
#define WORKER_LIMIT 16
#define DEFAULT_WORKERS 4
#define RULE_LIMIT 6
#define TEXT 160
#define ORDER_TEXT 2048
#define SHOWN_LIMIT 40
#ifdef PRETEND_LIBRARY
#define MOVES_THE_SOUND 1
#else
#define MOVES_THE_SOUND 0
#endif
#define SHORT_SAMPLES 12000
#define SHORT_WALKS 600
#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
#define ONE_ORDER_OF 16
#else
#define ONE_ORDER_OF 1
#endif
#define DEFAULT_SEED 20261223

enum what {
  PLAY_LIVE,
  PLAY_RECORDING,
  PLAY_GROWING,
  PLAY_FILM,
  PLAY_SONG,
  PLAY_RADIO,
  PLAY_STATION,
  PAUSE,
  STOP,
  RIGHT,
  LEFT,
  FAST_FORWARD,
  REWIND,
  TEMPO,
  SOUND_TRACK,
  SUBTITLES,
  SEEK,
  WINDOW_OPEN,
  WINDOW_SWAP,
  WINDOW_CLOSE,
  PRESS_KINDS,
};

static const char *const press_names[] = {"live", "recording", "growing", "film", "song", "radio",
  "station", "pause", "stop", "right", "left", "forward", "rewind", "tempo", "track", "subtitles",
  "seek", "window", "swap", "close"};

struct press {
  enum what what;
  int gap_ms;
};

struct order {
  unsigned traits;
  int count;
  struct press presses[PRESS_LIMIT];
};

struct result {
  int broken;
  char rule[TEXT];
};

struct wish {
  unsigned tuned;
  int plays;
  int bad;
  unsigned traits;
  enum pretend_medium medium;
  int item;
  unsigned request;
  int paused;
  int speed;
  int shifted;
  int tempo;
  int track;
  int subtitles;
  int window;
  int window_item;
  int sound_in_window;
  int sound_moves;
  int hurries_on;
  int hurries_back;
  int either;
  int rests;
  int skipped_right;
  int skipped_left;
  int64_t skipped_ms;
  int64_t skipped_from_ms;
  int64_t skipped_until_ms;
  int tracks_changed;
  int stops_late;
  int64_t lowest_ms;
  int64_t highest_ms;
  int64_t stopped_at_ms;
};

struct known_fault {
  const char *name;
  const char *order;
  const char *rules[RULE_LIMIT];
  unsigned media;
  unsigned first;
  unsigned second;
  int gap_ms;
  int busy_gap_ms;
};

#define BIT(value) (1U << (value))
#define RECORDINGS_PLAYED (BIT(PLAY_RECORDING) | BIT(PLAY_GROWING))
#define FILES_PLAYED (RECORDINGS_PLAYED | BIT(PLAY_FILM) | BIT(PLAY_SONG))
#define OPENED_FILES (BIT(PLAY_FILM) | BIT(PLAY_SONG))
#define OPENED_FILE_KEYS (BIT(PAUSE) | BIT(RIGHT) | BIT(LEFT) | BIT(SEEK) | BIT(SUBTITLES) | \
  BIT(SOUND_TRACK))
#define PLAYBACK_KEYS (BIT(PAUSE) | BIT(RIGHT) | BIT(LEFT) | BIT(FAST_FORWARD) | BIT(REWIND))

static const struct known_fault known_faults[] = {
};
#define KNOWN_FAULTS ((int)(sizeof known_faults / sizeof known_faults[0]))

static const int gaps_ms[] = {0, 20, 250, 900, 2600, SETTLED};
#define GAPS ((int)(sizeof gaps_ms / sizeof gaps_ms[0]))

static const unsigned trait_sets[] = {
  PRETEND_FOUR_OPENINGS | PRETEND_KEEPS_A_PAUSE | PRETEND_GOES_BACK,
  0,
  PRETEND_FOUR_OPENINGS,
  PRETEND_KEEPS_A_PAUSE,
  PRETEND_GOES_BACK,
  PRETEND_SLOW_STOP,
  PRETEND_SILENT_SOURCE,
  PRETEND_FAILED_OPEN,
  PRETEND_NEW_CLOCK,
  PRETEND_SHORT_GROWTH,
  PRETEND_SHORT_GROWTH | PRETEND_GROWS_IN_STEPS,
  (1 << PRETEND_TRAITS) - 1 - PRETEND_FAILED_OPEN,
};
#define TRAIT_SETS ((int)(sizeof trait_sets / sizeof trait_sets[0]))

static struct wish wish;
static int64_t looked_at_ms;
static struct result *results;
static int talking;
static struct {
  pid_t child;
  uint64_t seed;
  struct order order;
} workers[WORKER_LIMIT];
static int failures;

static int run_everything(void);
static int replay(const char *text);
static void run_pairs(uint64_t samples);
static void run_settled_pairs(void);
static void run_waiting_pairs(int every_medium);
static void add_useful(const struct order *order);
static int is_useful(enum what what, unsigned medium);
static void run_walks(uint64_t seed, int walks);
static struct order pair_order(uint64_t number);
static struct order triple_order(uint64_t number);
static struct order walk_order(uint64_t seed);
static void test_known_faults(void);
static void add_order(const struct order *order, uint64_t seed);
static void finish_orders(void);
static void start_child(int worker, const struct order *order, uint64_t seed);
static void wait_for_child(void);
static void take_result(int worker);
static struct result run_alone(const struct order *order);
static void run_order(const struct order *order, struct result *result);
static struct order shrink(const struct order *order, const char *rule);
static void drop_presses(struct order *best, int length, const char *rule);
static void drop_traits(struct order *best, const char *rule);
static void settle_gaps(struct order *best, const char *rule);
static int still_fails(const struct order *order, const char *rule);
static const struct known_fault *explained_by(const struct order *order, const char *rule);
static int completes(const struct known_fault *fault, const struct order *order);
static int has_rule(const struct known_fault *fault, const char *rule);
static int fault_starts_at(const struct known_fault *fault, const struct order *order, int index);
static void write_order(const struct order *order, char *out, size_t size);
static int read_order(const char *text, struct order *order);
static const char *make_presses(const struct order *order);
static const char *last_presses(void);
static void make(enum what what);
static void play(enum pretend_medium medium);
static void press_pause(void);
static void press_stop(void);
static void press_skip(int milliseconds);
static void add_skip(int milliseconds);
static void press_speed(int speed);
static void press_tempo(void);
static void press_track(void);
static void press_subtitles(void);
static void press_seek(void);
static void open_window(void);
static void swap_window(void);
static void follow_the_sound(void);
static void close_window(void);
static void change_channel(int item);
static void moves_to(int64_t lowest_ms, int64_t highest_ms);
static int back_to_normal_speed(void);
static int can_go_back(void);
static int is_bad(void);
static int is_file(void);
static int is_shifted(void);
static int is_shown(const struct player_view *view);
static void let_time_pass(int64_t milliseconds);
static void pass_moment(int64_t milliseconds);
static void time_the_stop(void);
static const char *settle(void);
static const char *watch_the_place(int *still);
static int goes_back(void);
static const char *wait_until_right(int64_t limit_ms);
static const char *wrong_now(void);
static const char *wrong_when_idle(const struct player_view *view,
  const struct pretend_truth *truth);
static const char *wrong_when_playing(const struct player_view *view,
  const struct pretend_truth *truth);
static const char *wrong_window(const struct player_view *view, const struct pretend_truth *truth);
static const char *wrong_place(const struct player_view *view, const struct pretend_truth *truth);
static const char *wrong_choices(const struct player_view *view, const struct pretend_truth *truth);
static const char *wrong_playback(const struct player_view *view,
  const struct pretend_truth *truth);
static const char *wrong_on_the_screen(const struct player_view *view);
static void take_open_ends(const struct player_view *view);
static int64_t clamped(int64_t place_ms);
static int64_t clamped_with_growth(int64_t place_ms);
static uint64_t next_random(uint64_t *state);
static int64_t number_from(const char *name, int64_t otherwise);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  results = mmap(NULL, sizeof *results * WORKER_LIMIT, PROT_READ | PROT_WRITE,
    MAP_SHARED | MAP_ANON, -1, 0);
  const char *order = getenv("PLAYER_ORDER");
  return order ? replay(order) : run_everything();
}

static int run_everything(void) {
  const int64_t times = number_from("PLAYER_ORDERS_TIMES", 1);
  const uint64_t seed = (uint64_t)number_from("PLAYER_ORDERS_SEED", DEFAULT_SEED);
  test_known_faults();
  run_pairs((uint64_t)times * SHORT_SAMPLES);
  run_settled_pairs();
  run_waiting_pairs(times > 1);
  run_walks(seed, (int)times * SHORT_WALKS);
  if (failures) return 1;
  printf("player orders: all passed\n");
  return 0;
}

static int replay(const char *text) {
  struct order order;
  if (read_order(text, &order)) {
    printf("player orders: PLAYER_ORDER is not an order\n");
    return 2;
  }
  talking = 1;
  const struct result result = run_alone(&order);
  printf("%s\n", result.broken ? result.rule : "nothing is wrong with this order");
  return result.broken;
}

static void run_pairs(uint64_t samples) {
  const uint64_t starts = PRETEND_MEDIA;
  const uint64_t next = PRESS_KINDS * GAPS;
  const uint64_t pairs = starts * next * TRAIT_SETS;
  const uint64_t triples = starts * next * next * TRAIT_SETS;
  for (uint64_t i = 0; i < pairs; i++) {
    const uint64_t traits = i % TRAIT_SETS;
    const uint64_t turn = i / TRAIT_SETS % (TRAIT_SETS - 1) + 1;
    if (samples < triples && traits && traits != turn) continue;
    const struct order order = pair_order(i);
    add_useful(&order);
  }
  for (uint64_t i = 0; i < samples && i < triples; i++) {
    const struct order order = triple_order(i * SPREAD % triples);
    add_useful(&order);
  }
  finish_orders();
}

static void run_settled_pairs(void) {
  for (int medium = 0; medium < PRETEND_MEDIA; medium++) {
    for (int number = 0; number < PRESS_KINDS * PRESS_KINDS; number++) {
      const struct order order = {trait_sets[0], 3, {{(enum what)medium, 0},
        {(enum what)(number / PRESS_KINDS), SETTLED},
        {(enum what)(number % PRESS_KINDS), SETTLED}}};
      add_useful(&order);
    }
  }
  finish_orders();
}

static void run_waiting_pairs(int every_medium) {
  for (int medium = 0; medium < PRETEND_MEDIA; medium++) {
    if (!every_medium && medium != PLAY_LIVE && medium != PLAY_FILM) continue;
    for (int number = 0; number < PRESS_KINDS * PRESS_KINDS; number++) {
      const struct order order = {trait_sets[0], 4, {{(enum what)medium, 0}, {LEFT, SETTLED},
        {(enum what)(number / PRESS_KINDS), 20}, {(enum what)(number % PRESS_KINDS), 0}}};
      add_useful(&order);
    }
  }
  finish_orders();
}

static void add_useful(const struct order *order) {
  unsigned medium = 0;
  for (int i = 0; i < order->count; i++) {
    const enum what what = order->presses[i].what;
    if (what < PRETEND_MEDIA) medium = BIT(what);
    if (!is_useful(what, medium)) return;
  }
  add_order(order, 0);
}

static int is_useful(enum what what, unsigned medium) {
  if (what == TEMPO) return (medium & RECORDINGS_PLAYED) != 0;
  if (what == SEEK) return (medium & OPENED_FILES) != 0;
  if (what == SUBTITLES) return medium == BIT(PLAY_FILM);
  if (what == FAST_FORWARD || what == REWIND) return !(medium & OPENED_FILES);
  if (what == SOUND_TRACK) return !(medium & (BIT(PLAY_RADIO) | BIT(PLAY_STATION)));
  if (what >= WINDOW_OPEN) return medium == BIT(PLAY_LIVE);
  return 1;
}

static void run_walks(uint64_t seed, int walks) {
  for (int i = 0; i < walks; i++) {
    const struct order order = walk_order(seed + (uint64_t)i);
    add_order(&order, seed + (uint64_t)i);
  }
  finish_orders();
}

static struct order pair_order(uint64_t number) {
  struct order order = {.traits = trait_sets[number % TRAIT_SETS], .count = 2};
  number /= TRAIT_SETS;
  order.presses[1].what = (enum what)(number % PRESS_KINDS);
  number /= PRESS_KINDS;
  order.presses[1].gap_ms = gaps_ms[number % GAPS];
  order.presses[0].what = (enum what)(number / GAPS);
  return order;
}

static struct order triple_order(uint64_t number) {
  const enum what last = (enum what)(number % PRESS_KINDS);
  number /= PRESS_KINDS;
  const int gap_ms = gaps_ms[number % GAPS];
  struct order order = pair_order(number / GAPS);
  order.presses[2] = (struct press){last, gap_ms};
  order.count = 3;
  return order;
}

static struct order walk_order(uint64_t seed) {
  uint64_t state = seed;
  struct order order = {.count = 1};
  order.traits = trait_sets[next_random(&state) % TRAIT_SETS];
  order.presses[0].what = (enum what)(next_random(&state) % PRETEND_MEDIA);
  while (order.count < WALK_PRESSES) {
    struct press *press = &order.presses[order.count];
    const int moves_on = next_random(&state) % 5 == 0;
    press->what = (enum what)(moves_on ? next_random(&state) % PRETEND_MEDIA
      : PRETEND_MEDIA + next_random(&state) % (PRESS_KINDS - PRETEND_MEDIA));
    press->gap_ms = gaps_ms[next_random(&state) % GAPS];
    order.count++;
    for (int i = 0; i < KNOWN_FAULTS; i++) {
      if (!completes(&known_faults[i], &order)) continue;
      press->gap_ms = SETTLED;
      if (completes(&known_faults[i], &order)) press->what = STOP;
    }
  }
  return order;
}

static void test_known_faults(void) {
  for (int i = 0; i < KNOWN_FAULTS; i++) {
    const struct known_fault *fault = &known_faults[i];
    struct order order;
    if (read_order(fault->order, &order)) abort();
    const struct result result = run_alone(&order);
    if (result.broken && has_rule(fault, result.rule)) continue;
    failures++;
    printf("FAIL the known fault \"%s\" is gone or has changed: take it out of the table.\n"
      "  PLAYER_ORDER='%s' now gives: %s\n", fault->name, fault->order,
      result.broken ? result.rule : "nothing wrong");
  }
}

static void add_order(const struct order *order, uint64_t seed) {
  static unsigned asked;
  if (asked++ % ONE_ORDER_OF) return;
  static int limit;
  if (!limit) limit = (int)number_from("PLAYER_ORDERS_WORKERS", DEFAULT_WORKERS);
  for (;;) {
    for (int i = 0; i < limit && i < WORKER_LIMIT - 1; i++) {
      if (workers[i].child) continue;
      start_child(i, order, seed);
      return;
    }
    wait_for_child();
  }
}

static void finish_orders(void) {
  for (int i = 0; i < WORKER_LIMIT; i++) while (workers[i].child) wait_for_child();
}

static void start_child(int worker, const struct order *order, uint64_t seed) {
  workers[worker].order = *order;
  workers[worker].seed = seed;
  results[worker] = (struct result){1, "the test program ended early or ran without an end"};
  workers[worker].child = fork();
  if (workers[worker].child < 0) {
    perror("fork");
    exit(2);
  }
  if (workers[worker].child) return;
  if (!talking && !freopen("/dev/null", "w", stdout)) _exit(2);
  signal(SIGALRM, SIG_DFL);
  alarm(CHILD_SECONDS);
  run_order(order, &results[worker]);
  fflush(stdout);
  kill(getpid(), SIGKILL);
}

static void wait_for_child(void) {
  const pid_t child = waitpid(-1, NULL, 0);
  for (int i = 0; i < WORKER_LIMIT; i++) {
    if (workers[i].child != child) continue;
    workers[i].child = 0;
    take_result(i);
    return;
  }
}

static void take_result(int worker) {
  static char seen[SHOWN_LIMIT][ORDER_TEXT];
  static int seen_count;
  if (!results[worker].broken) return;
  const struct order order = workers[worker].order;
  const uint64_t seed = workers[worker].seed;
  struct result result = results[worker];
  if (explained_by(&order, result.rule)) return;
  failures++;
  if (seen_count == SHOWN_LIMIT) return;
  const struct order shortest = shrink(&order, result.rule);
  char text[ORDER_TEXT];
  write_order(&shortest, text, sizeof text);
  for (int i = 0; i < seen_count; i++) if (!strcmp(seen[i], text)) return;
  snprintf(seen[seen_count++], ORDER_TEXT, "%s", text);
  printf("FAIL %s\n  PLAYER_ORDER='%s'\n", result.rule, text);
  if (seed) printf("  from the walk PLAYER_ORDERS_SEED=%llu\n", (unsigned long long)seed);
}

static struct result run_alone(const struct order *order) {
  const int alone = WORKER_LIMIT - 1;
  start_child(alone, order, 0);
  waitpid(workers[alone].child, NULL, 0);
  workers[alone].child = 0;
  return results[alone];
}

static void run_order(const struct order *order, struct result *result) {
  pretend_time_begin();
  pretend_player_begin(order->traits);
  wish.bad = (order->traits & (PRETEND_SILENT_SOURCE | PRETEND_FAILED_OPEN)) != 0;
  wish.traits = order->traits;
  looked_at_ms = pretend_now_ms();
  struct result found = {0};
  if (player_start()) abort();
  const char *rule = make_presses(order);
  if (rule) {
    snprintf(found.rule, sizeof found.rule, "%s", rule);
  } else if ((rule = last_presses())) {
    snprintf(found.rule, sizeof found.rule, "%s (at the presses after the order)", rule);
  }
  found.broken = rule != NULL;
  *result = found;
}

static struct order shrink(const struct order *order, const char *rule) {
  struct order best = *order;
  int count = 0;
  while (count != best.count) {
    count = best.count;
    for (int length = count / 2; length; length /= 2) drop_presses(&best, length, rule);
  }
  drop_traits(&best, rule);
  settle_gaps(&best, rule);
  best.presses[0].gap_ms = 0;
  return best;
}

static void drop_presses(struct order *best, int length, const char *rule) {
  for (int i = 0; i + length <= best->count && best->count > length;) {
    struct order next = *best;
    memmove(&next.presses[i], &next.presses[i + length],
      sizeof next.presses[0] * (size_t)(next.count - i - length));
    next.count -= length;
    if (next.presses[0].what < PRETEND_MEDIA && still_fails(&next, rule)) *best = next;
    else i++;
  }
}

static void drop_traits(struct order *best, const char *rule) {
  for (unsigned trait = 1; trait < BIT(PRETEND_TRAITS); trait <<= 1) {
    struct order next = *best;
    next.traits &= ~trait;
    if (next.traits != best->traits && still_fails(&next, rule)) *best = next;
  }
}

static void settle_gaps(struct order *best, const char *rule) {
  for (int i = 1; i < best->count; i++) {
    for (int gap = GAPS - 1; gap >= 0 && gaps_ms[gap] != best->presses[i].gap_ms; gap--) {
      struct order next = *best;
      next.presses[i].gap_ms = gaps_ms[gap];
      if (!still_fails(&next, rule)) continue;
      *best = next;
      break;
    }
  }
}

static int still_fails(const struct order *order, const char *rule) {
  if (explained_by(order, rule)) return 0;
  const struct result result = run_alone(order);
  return result.broken && !strcmp(result.rule, rule);
}

static const struct known_fault *explained_by(const struct order *order, const char *rule) {
  for (int f = 0; f < KNOWN_FAULTS; f++) {
    if (!has_rule(&known_faults[f], rule)) continue;
    if (completes(&known_faults[f], order)) return &known_faults[f];
  }
  return NULL;
}

static int completes(const struct known_fault *fault, const struct order *order) {
  for (int i = 0; i < order->count - 1; i++) if (fault_starts_at(fault, order, i)) return 1;
  return 0;
}

static int has_rule(const struct known_fault *fault, const char *rule) {
  for (int i = 0; i < RULE_LIMIT && fault->rules[i]; i++) {
    if (!strncmp(rule, fault->rules[i], strlen(fault->rules[i]))) return 1;
  }
  return 0;
}

static int fault_starts_at(const struct known_fault *fault, const struct order *order, int index) {
  if (!(fault->first & BIT(order->presses[index].what))) return 0;
  const int busy = index && order->presses[index].gap_ms != SETTLED;
  const int slow = order->traits & PRETEND_SLOW_STOP && fault->gap_ms > 0;
  const int slow_ms = slow ? SLOW_STOPS_MS / 2 : 0;
  const int limit_ms = busy ? fault->busy_gap_ms : fault->gap_ms + slow_ms;
  int64_t gone_ms = 0;
  int second = index + 1;
  for (; second < order->count; second++) {
    const int gap_ms = order->presses[second].gap_ms;
    gone_ms += gap_ms == SETTLED ? SETTLE_LIMIT_MS : gap_ms;
    if (gone_ms > limit_ms) return 0;
    if (fault->second & BIT(order->presses[second].what)) break;
  }
  if (second == order->count) return 0;
  int medium = PRESS_KINDS;
  for (int i = 0; i <= index; i++) {
    if (order->presses[i].what < PRETEND_MEDIA) medium = order->presses[i].what;
  }
  return (fault->media & BIT(medium)) != 0;
}

static void write_order(const struct order *order, char *out, size_t size) {
  size_t used = (size_t)snprintf(out, size, "traits=%u", order->traits);
  for (int i = 0; i < order->count && used < size; i++) {
    const struct press *press = &order->presses[i];
    char gap[16] = "";
    if (i) snprintf(gap, sizeof gap, " %d", press->gap_ms);
    if (i && press->gap_ms == SETTLED) snprintf(gap, sizeof gap, " settled");
    used += (size_t)snprintf(out + used, size - used, "%s %s", gap, press_names[press->what]);
  }
}

static int read_order(const char *text, struct order *order) {
  char words[ORDER_TEXT];
  snprintf(words, sizeof words, "%s", text);
  *order = (struct order){0};
  int gap_ms = 0;
  for (char *word = strtok(words, " "); word; word = strtok(NULL, " ")) {
    if (sscanf(word, "traits=%u", &order->traits) == 1) continue;
    if (!strcmp(word, "settled")) gap_ms = SETTLED;
    else if (*word >= '0' && *word <= '9') gap_ms = atoi(word);
    else {
      int what = 0;
      while (what < PRESS_KINDS && strcmp(word, press_names[what])) what++;
      if (what == PRESS_KINDS || order->count == PRESS_LIMIT) return 1;
      order->presses[order->count++] = (struct press){(enum what)what, gap_ms};
    }
  }
  return !order->count;
}

static const char *make_presses(const struct order *order) {
  for (int i = 0; i < order->count; i++) {
    const int gap_ms = i ? order->presses[i].gap_ms : 0;
    const char *wrong = gap_ms == SETTLED ? settle() : NULL;
    if (wrong) return wrong;
    if (gap_ms > 0) let_time_pass(gap_ms);
    if (talking) printf("PRESS %s at %lld\n", press_names[order->presses[i].what],
      (long long)pretend_now_ms());
    make(order->presses[i].what);
  }
  return settle();
}

static const char *last_presses(void) {
  const int pauses = wish.plays && !is_bad() && wish.speed == 1 && !wish.window &&
    (is_file() || (wish.medium == PRETEND_LIVE && can_go_back()));
  static const enum what presses[] = {PAUSE, PAUSE, STOP, PLAY_LIVE, STOP};
  const char *wrong = NULL;
  for (size_t i = pauses ? 0 : 2; !wrong && i < sizeof presses / sizeof presses[0]; i++) {
    if (talking) printf("LAST PRESS %s at %lld\n", press_names[presses[i]],
      (long long)pretend_now_ms());
    make(presses[i]);
    wrong = settle();
  }
  return wrong;
}

static void make(enum what what) {
  static const enum pretend_medium media[] = {PRETEND_LIVE, PRETEND_RECORDING, PRETEND_GROWING,
    PRETEND_FILM, PRETEND_SONG, PRETEND_RADIO, PRETEND_STATION};
  if (what < PRETEND_MEDIA) play(media[what]);
  if (what == PAUSE) press_pause();
  if (what == STOP) press_stop();
  if (what == RIGHT) press_skip(SKIP_MS);
  if (what == LEFT) press_skip(-SKIP_MS);
  if (what == FAST_FORWARD) press_speed(FAST);
  if (what == REWIND) press_speed(-FAST);
  if (what == TEMPO) press_tempo();
  if (what == SOUND_TRACK) press_track();
  if (what == SUBTITLES) press_subtitles();
  if (what == SEEK) press_seek();
  if (what == WINDOW_OPEN) open_window();
  if (what == WINDOW_SWAP) swap_window();
  if (what == WINDOW_CLOSE) close_window();
}

static void play(enum pretend_medium medium) {
  if (medium == PRETEND_LIVE && wish.window) {
    change_channel(PRETEND_ITEMS - wish.item - wish.window_item);
    return;
  }
  const int another = wish.plays && wish.medium == medium;
  const int item = another ? (wish.item + 1) % PRETEND_ITEMS : 0;
  char name[PRETEND_ID_TEXT];
  pretend_name(medium, item, name);
  wish = (struct wish){.plays = 1, .bad = wish.bad, .traits = wish.traits, .medium = medium,
    .item = item, .speed = 1, .tempo = 100, .subtitles = -1};
  const unsigned start_ms = medium == PRETEND_GROWING ? 0 : PRETEND_START_MS;
  moves_to(start_ms, start_ms);
  if (medium == PRETEND_RECORDING || medium == PRETEND_GROWING) {
    wish.request = player_play_recording(name, start_ms);
  } else if (medium == PRETEND_FILM || medium == PRETEND_SONG) {
    wish.request = player_play_media(pretend_open_file(medium, item), PRETEND_START_MS);
  } else {
    wish.request = player_play(medium == PRETEND_STATION ? PLAYER_OWN_STREAM : PLAYER_LIVE, name);
  }
  if (medium == PRETEND_LIVE) moves_to(pretend_now_ms(), pretend_now_ms());
}

static void press_pause(void) {
  const int on_live = wish.plays && wish.medium == PRETEND_LIVE;
  if (on_live && (wish.window || !can_go_back())) return;
  if (back_to_normal_speed()) return;
  player_set_paused(!wish.paused);
  if (!on_live && !is_file()) return;
  wish.paused = !wish.paused;
  wish.rests = 1;
  wish.shifted = on_live;
}

static void press_stop(void) {
  wish = (struct wish){.bad = wish.bad, .traits = wish.traits, .stopped_at_ms = pretend_now_ms()};
  wish.request = player_stop();
}

static void press_skip(int milliseconds) {
  const int on_live = wish.plays && wish.medium == PRETEND_LIVE;
  if (on_live && (wish.window || !can_go_back())) return;
  if (on_live && milliseconds > 0 && !is_shifted()) return;
  back_to_normal_speed();
  player_skip(milliseconds / 1000);
  if (!on_live && !is_file()) return;
  wish.shifted = on_live;
  wish.rests |= wish.paused;
  wish.paused = 0;
  add_skip(milliseconds);
}

static void add_skip(int milliseconds) {
  if (!wish.skipped_right && !wish.skipped_left) {
    wish.skipped_ms = 0;
    wish.skipped_from_ms = wish.lowest_ms;
    wish.skipped_until_ms = wish.highest_ms;
  }
  wish.skipped_right |= milliseconds > 0;
  wish.skipped_left |= milliseconds < 0;
  wish.either |= wish.rests && wish.skipped_right && wish.skipped_left;
  wish.skipped_ms += milliseconds;
  const int64_t joined_from_ms = clamped(wish.skipped_from_ms + wish.skipped_ms);
  const int64_t joined_until_ms = clamped_with_growth(wish.skipped_until_ms + wish.skipped_ms);
  moves_to(wish.lowest_ms + milliseconds, wish.highest_ms + milliseconds);
  if (joined_from_ms < wish.lowest_ms) wish.lowest_ms = joined_from_ms;
  if (joined_until_ms > wish.highest_ms) wish.highest_ms = joined_until_ms;
}

static void press_speed(int speed) {
  const int on_live = wish.plays && wish.medium == PRETEND_LIVE;
  if (wish.medium == PRETEND_FILM || wish.medium == PRETEND_SONG) return;
  if (on_live && (wish.window || !can_go_back())) return;
  if (on_live && speed > 0 && !is_shifted()) return;
  player_set_speed(speed);
  if (!on_live && !is_file()) return;
  wish.speed = speed;
  wish.paused = 0;
  wish.shifted = on_live;
  if (speed > 0) wish.hurries_on = 1;
  else wish.hurries_back = 1;
}

static void press_tempo(void) {
  struct player_view view;
  player_read(&view);
  if (!is_shown(&view) || !view.tempo_allowed || wish.speed != 1 || wish.paused) return;
  wish.tempo = wish.tempo == 100 ? FASTEST_TEMPO : 100;
  player_set_tempo(wish.tempo);
}

static void press_track(void) {
  struct player_view view;
  player_read(&view);
  if (!is_shown(&view) || view.choices.count < 2 || wish.window || !wish.plays) return;
  wish.track = !wish.track;
  player_set_audio_track(wish.track);
  if (wish.medium != PRETEND_FILM && wish.medium != PRETEND_SONG) return;
  wish.either |= ++wish.tracks_changed % 2 == 0;
  wish.paused = 0;
}

static void press_subtitles(void) {
  if (!wish.plays || wish.medium != PRETEND_FILM) return;
  wish.subtitles = (wish.subtitles + 1) % 3;
  wish.paused = 0;
  player_choose_subtitles(wish.subtitles);
}

static void press_seek(void) {
  if (!wish.plays || (wish.medium != PRETEND_FILM && wish.medium != PRETEND_SONG)) return;
  player_seek_media(SEEK_TO_MS);
  wish.skipped_right = 0;
  wish.skipped_left = 0;
  wish.paused = 0;
  moves_to(SEEK_TO_MS, SEEK_TO_MS);
}

static void open_window(void) {
  if (!wish.plays || wish.medium != PRETEND_LIVE || wish.window || is_bad()) return;
  wish.window = 1;
  wish.window_item = wish.item == PRETEND_ITEMS - 1 ? 0 : PRETEND_ITEMS - 1;
  wish.sound_in_window = 0;
  wish.sound_moves = MOVES_THE_SOUND;
  wish.paused = 0;
  wish.speed = 1;
  wish.shifted = 0;
  moves_to(pretend_now_ms(), pretend_now_ms());
  char name[PRETEND_ID_TEXT];
  pretend_name(PRETEND_LIVE, wish.window_item, name);
  player_pip_show(name, 1);
}

static void swap_window(void) {
  if (!wish.window) return;
  follow_the_sound();
  wish.sound_moves = 0;
  const int big = wish.item;
  wish.item = wish.window_item;
  wish.window_item = big;
  wish.sound_in_window = !wish.sound_in_window;
  wish.track = 0;
  player_pip_swap();
}

static void follow_the_sound(void) {
  struct player_view view;
  player_read(&view);
  if (!wish.sound_moves || !view.pip.open || !view.pip.window_focused) return;
  wish.sound_moves = 0;
  wish.sound_in_window = 1;
}

static void close_window(void) {
  if (!wish.window) return;
  wish.window = 0;
  player_pip_close("");
}

static void change_channel(int item) {
  if (wish.bad && item == PRETEND_BAD_ITEM) return;
  follow_the_sound();
  if (wish.sound_in_window) wish.window_item = item;
  else wish.item = item;
  if (!wish.sound_in_window) wish.track = 0;
  char name[PRETEND_ID_TEXT];
  pretend_name(PRETEND_LIVE, item, name);
  wish.tuned = player_pip_tune(name);
}

static void moves_to(int64_t lowest_ms, int64_t highest_ms) {
  wish.lowest_ms = clamped(lowest_ms);
  wish.highest_ms = clamped_with_growth(highest_ms);
}

static int64_t clamped(int64_t place_ms) {
  const int live = wish.medium == PRETEND_LIVE;
  const int64_t first_ms = live ? pretend_oldest_ms() : 0;
  const int64_t unread_ms = wish.medium == PRETEND_GROWING ? LONGEST_GROWTH_STEP_MS : 0;
  const int64_t last_ms = pretend_end_ms(wish.medium) - (live ? 0 : END_MARGIN_MS) - unread_ms;
  return place_ms < first_ms ? first_ms : place_ms > last_ms ? last_ms : place_ms;
}

static int64_t clamped_with_growth(int64_t place_ms) {
  if (wish.medium != PRETEND_GROWING) return clamped(place_ms);
  const int64_t last_ms = pretend_end_ms(PRETEND_GROWING) + LONGEST_GROWTH_STEP_MS;
  return place_ms < 0 ? 0 : place_ms > last_ms ? last_ms : place_ms;
}

static int back_to_normal_speed(void) {
  if (!wish.plays || wish.speed == 1) return 0;
  wish.speed = 1;
  player_set_speed(1);
  return 1;
}

static int is_bad(void) {
  return wish.bad && wish.plays && wish.item == PRETEND_BAD_ITEM;
}

static int is_file(void) {
  return wish.plays && wish.medium != PRETEND_LIVE && wish.medium != PRETEND_RADIO &&
    wish.medium != PRETEND_STATION;
}

static int is_shown(const struct player_view *view) {
  return view->request == wish.request;
}

static int is_shifted(void) {
  struct player_view view;
  player_read(&view);
  return is_shown(&view) && view.timeshift.shifted;
}

static int can_go_back(void) {
  struct player_view view;
  player_read(&view);
  return is_shown(&view) && view.pip.settled >= wish.tuned &&
    (view.timeshift.ready || view.timeshift.shifted);
}

static void let_time_pass(int64_t milliseconds) {
  for (int64_t left_ms = milliseconds; left_ms > 0; left_ms -= LOOK_MS) {
    pass_moment(left_ms < LOOK_MS ? left_ms : LOOK_MS);
  }
}

static void pass_moment(int64_t milliseconds) {
  pretend_sleep_ms(milliseconds);
  time_the_stop();
  const int64_t gone_ms = pretend_now_ms() - looked_at_ms;
  looked_at_ms += gone_ms;
  if (!wish.plays) return;
  const int forward = wish.hurries_on ? FAST : wish.tempo > 100 ? 2 : 1;
  moves_to(wish.lowest_ms - (wish.hurries_back ? gone_ms * FAST : 0),
    wish.highest_ms + gone_ms * forward);
}

static const char *settle(void) {
  let_time_pass(is_bad() ? SETTLE_LIMIT_MS : LOOK_MS);
  const char *wrong = wait_until_right(SETTLE_LIMIT_MS);
  int still = 1;
  for (int look = 0; !wrong && still && look < LOOKS; look++) wrong = watch_the_place(&still);
  if (!wrong && still) return "the player says playing, and nothing moves";
  if (wrong || !wish.plays || is_bad()) return wrong;
  struct player_view view;
  struct pretend_truth truth;
  player_read(&view);
  pretend_player_look(&truth);
  take_open_ends(&view);
  if (truth.sources && !wish.window) moves_to(truth.place_ms, truth.place_ms);
  wish.hurries_on = wish.speed > 1;
  wish.hurries_back = wish.speed < 0;
  wish.either = 0;
  wish.rests = wish.paused;
  wish.skipped_right = 0;
  wish.skipped_left = 0;
  wish.tracks_changed = 0;
  return NULL;
}

static const char *watch_the_place(int *still) {
  *still = 0;
  struct pretend_truth before;
  pretend_player_look(&before);
  if (goes_back()) return "the place goes back with no wish";
  const char *wrong = wait_until_right(SETTLE_LIMIT_MS);
  if (wrong || !is_file() || is_bad() || wish.speed != 1) return wrong;
  struct player_view view;
  struct pretend_truth after;
  player_read(&view);
  pretend_player_look(&after);
  const int paused = wish.either ? view.state == UI_PLAYER_PAUSED : wish.paused;
  const int64_t moved_ms = after.place_ms - before.place_ms;
  if (paused && after.sources && llabs(moved_ms) > LOOK_MS) return "the picture moves in a pause";
  *still = !paused && moved_ms < MOVED_MS;
  return NULL;
}

static int goes_back(void) {
  int64_t back_ms = 0;
  int64_t longest_ms = 0;
  for (int64_t left_ms = WATCH_MS; left_ms > 0; left_ms -= LOOK_MS) {
    struct pretend_truth truth;
    let_time_pass(LOOK_MS);
    pretend_player_look(&truth);
    const int watched = truth.open && !wish.window && wish.speed == 1 &&
      (is_file() || wish.medium == PRETEND_LIVE) && !is_bad();
    const int behind = watched && truth.place_ms < wish.lowest_ms - PLACE_SLACK_MS;
    back_ms = behind ? back_ms + LOOK_MS : 0;
    if (back_ms > longest_ms) longest_ms = back_ms;
  }
  return longest_ms > BACK_LIMIT_MS;
}

static const char *wait_until_right(int64_t limit_ms) {
  const int64_t began_ms = pretend_now_ms();
  const char *wrong = wrong_now();
  while (wrong && pretend_now_ms() - began_ms < limit_ms) {
    struct pretend_truth truth;
    pretend_player_look(&truth);
    if (truth.fault) return truth.fault;
    let_time_pass(LOOK_MS);
    wrong = wrong_now();
  }
  return !wrong && wish.stops_late ? "Stop takes too long" : wrong;
}

static void time_the_stop(void) {
  if (wish.plays || !wish.stopped_at_ms || wrong_now()) return;
  const int64_t limit_ms = STOP_LIMIT_MS + (wish.traits & PRETEND_SLOW_STOP ? SLOW_STOPS_MS : 0);
  wish.stops_late = pretend_now_ms() - wish.stopped_at_ms > limit_ms;
  wish.stopped_at_ms = 0;
}

static const char *wrong_now(void) {
  struct player_view view;
  struct pretend_truth truth;
  player_read(&view);
  pretend_player_look(&truth);
  if (truth.fault) return truth.fault;
  if (wish.request && !is_shown(&view)) return "the player does not take the last Play or Stop";
  if (!wish.plays) return wrong_when_idle(&view, &truth);
  if (!is_bad()) return wrong_when_playing(&view, &truth);
  if (wish.traits & PRETEND_SILENT_SOURCE) return NULL;
  if (wish.medium == PRETEND_RADIO || wish.medium == PRETEND_LIVE || is_file()) {
    if (view.state != UI_PLAYER_FAILED) return "a source that fails is not told as failed";
  }
  return truth.sources ? "a source that fails still runs" : NULL;
}

static const char *wrong_when_idle(const struct player_view *view,
  const struct pretend_truth *truth) {
  if (view->state != UI_PLAYER_IDLE) return "the box does not say idle after Stop";
  if (truth->sources) return "something still runs after Stop";
  if (truth->tuners_held) return "a tuner stays in use after Stop";
  if (truth->silenced) return "the sound stays off after Stop";
  if (view->timeshift.shifted || view->pip.open) return "live pause or a window stays after Stop";
  if (view->wanted_paused || view->wanted_speed != 1) return "a pause or a speed stays after Stop";
  return NULL;
}

static const char *wrong_when_playing(const struct player_view *view,
  const struct pretend_truth *truth) {
  const struct wish before = wish;
  take_open_ends(view);
  const char *wrong = wrong_playback(view, truth);
  wish = before;
  return wrong;
}

static const char *wrong_on_the_screen(const struct player_view *view) {
  if (view->wanted_paused != wish.paused) return "the screen shows the wrong pause";
  const int speed = wish.paused || wish.window ? 1 : wish.speed;
  return view->wanted_speed == speed ? NULL : "the screen shows the wrong speed";
}

static const char *wrong_playback(const struct player_view *view,
  const struct pretend_truth *truth) {
  if (view->state != (wish.paused ? UI_PLAYER_PAUSED : UI_PLAYER_PLAYING)) {
    return wish.paused ? "the box does not say paused" : "the box does not say playing";
  }
  const char *wrong_words = wrong_on_the_screen(view);
  if (wrong_words) return wrong_words;
  if (wish.window || view->pip.open || truth->tiles) return wrong_window(view, truth);
  if (!truth->sources && wish.paused) return wrong_place(view, truth);
  if (truth->sources != 1) return "the player does not run";
  if (truth->medium != wish.medium || truth->item != wish.item) return "the wrong thing plays";
  if (wish.paused && truth->moving) return "the box says paused, and the player plays";
  if (!wish.paused && !truth->moving) return "the box says playing, and the player does not play";
  if (wish.paused && truth->sounds) return "a pause has sound";
  if (!wish.paused && truth->silenced) return "the sound stays off";
  if (!wish.paused && truth->frozen) return "the picture stays frozen";
  const char *wrong = wrong_place(view, truth);
  return wrong ? wrong : wrong_choices(view, truth);
}

static void take_open_ends(const struct player_view *view) {
  if (wish.either) wish.paused = view->state == UI_PLAYER_PAUSED;
  const int near_growing_end = wish.medium == PRETEND_GROWING &&
    wish.highest_ms >= pretend_end_ms(PRETEND_GROWING) - FORWARD_ENDS_BEFORE_MS;
  if (near_growing_end && wish.speed > 1 && view->wanted_speed == 1) wish.speed = 1;
  if (wish.medium != PRETEND_LIVE || wish.window) return;
  const int64_t now_ms = pretend_now_ms();
  const int near_live = wish.highest_ms >= now_ms - (wish.hurries_on ? FAST : 1) * LIVE_EDGE_MS;
  const int near_oldest = wish.lowest_ms <= pretend_oldest_ms() + FAST * LIVE_EDGE_MS;
  if (wish.speed < 0 && near_oldest && view->timeshift.speed == 1) wish.speed = 1;
  const int stays_behind = wish.paused || wish.speed < 0 || !near_live;
  if (!wish.shifted || stays_behind || view->timeshift.shifted) return;
  wish.speed = 1;
  wish.shifted = 0;
  moves_to(now_ms, now_ms);
}

static const char *wrong_window(const struct player_view *view,
  const struct pretend_truth *truth) {
  if (!wish.window) return "the window does not close";
  if (!view->pip.open || !truth->tiles) return "the window does not open";
  char big[PRETEND_ID_TEXT];
  char window[PRETEND_ID_TEXT];
  pretend_name(PRETEND_LIVE, wish.item, big);
  pretend_name(PRETEND_LIVE, wish.window_item, window);
  if (strcmp(view->pip.big_service, big) || strcmp(view->pip.window_service, window)) {
    return "the box names the wrong channels in picture in picture";
  }
  follow_the_sound();
  const int sounding = truth->tile_sounding;
  if (sounding < 0 || truth->silenced) return "picture in picture has no sound";
  const int sound_item = wish.sound_in_window ? wish.window_item : wish.item;
  if (truth->tile_items[sounding] != sound_item) return "the wrong picture has the sound";
  if (truth->tile_items[0] + truth->tile_items[1] != wish.item + wish.window_item) {
    return "the wrong channels play in picture in picture";
  }
  return NULL;
}

static const char *wrong_place(const struct player_view *view, const struct pretend_truth *truth) {
  if (wish.medium == PRETEND_RADIO || wish.medium == PRETEND_STATION) return NULL;
  if (wish.medium == PRETEND_LIVE && wish.shifted != view->timeshift.shifted) {
    return wish.shifted ? "live TV is not at the wanted place" : "live TV is behind with no wish";
  }
  const int64_t told_ms = wish.medium == PRETEND_LIVE
    ? pretend_now_ms() - view->timeshift.behind_seconds * 1000LL : view->position_ms;
  const int64_t place_ms = truth->sources ? truth->place_ms : told_ms;
  const int new_clock = wish.medium == PRETEND_LIVE && wish.traits & PRETEND_NEW_CLOCK;
  const int slack = (new_clock ? NEW_CLOCK_SLACK_MS : PLACE_SLACK_MS) *
    (wish.speed == 1 ? 1 : FAST);
  if (place_ms < wish.lowest_ms - slack) return "the place is before the wanted one";
  if (place_ms > wish.highest_ms + slack) return "the place is after the wanted one";
  const int told_slack = TOLD_SLACK_MS * (wish.speed == 1 ? 1 : FAST);
  const int told = wish.medium == PRETEND_LIVE || view->position_request == wish.request;
  if (!told || llabs(told_ms - place_ms) > told_slack) return "the box tells the wrong place";
  return NULL;
}

static const char *wrong_choices(const struct player_view *view,
  const struct pretend_truth *truth) {
  const int recording = wish.medium == PRETEND_RECORDING || wish.medium == PRETEND_GROWING;
  if (truth->speed != wish.speed) return "the speed is not the wanted one";
  if (wish.medium == PRETEND_LIVE && view->timeshift.speed != wish.speed) {
    return "the box tells the wrong speed";
  }
  if (!recording && truth->tempo != 100) return "a playback speed reaches the next thing";
  if (recording && wish.speed == 1 && !wish.paused && truth->tempo != wish.tempo) {
    return "the playback speed is not the wanted one";
  }
  if (wish.medium == PRETEND_RADIO || wish.medium == PRETEND_STATION) return NULL;
  if (wish.speed != 1) return NULL;
  if (truth->audio != wish.track) return "the sound track is not the wanted one";
  if (view->choices.current != wish.track) return "the box tells the wrong sound track";
  if (truth->subtitle != wish.subtitles) return "the subtitles are not the wanted ones";
  return NULL;
}

static uint64_t next_random(uint64_t *state) {
  uint64_t value = *state += 0x9e3779b97f4a7c15ULL;
  value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
  value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
  return value ^ (value >> 31);
}

static int64_t number_from(const char *name, int64_t otherwise) {
  const char *text = getenv(name);
  return text && *text ? atoll(text) : otherwise;
}

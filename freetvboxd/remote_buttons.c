#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "durable_file.h"
#include "own_stream_rules.h"
#include "remote.h"
#include "remote_buttons.h"

#define LINE_SIZE 128
#define UUID_CHARACTERS "0123456789abcdefABCDEF"
#define EXTRA_LINE_FORMAT "extra_%d %8x%n"
#define NO_CODE 0
#define UNNAMED_CODE 0xffff
#define LARGEST_VENDOR_CODE 0xffff
#define UNMARKED_GAP_MS 240
#define LEARNT_GAP_MS 800

static const struct ui_button_choice first_choices[UI_BUTTON_COUNT] = {
  [UI_BUTTON_NETFLIX] = {.place = UI_BUTTON_GUIDE},
  [UI_BUTTON_APPS] = {.place = UI_BUTTON_RECORDINGS},
};
static const char *const button_keys[UI_BUTTON_EXTRA] = {
  [UI_BUTTON_NETFLIX] = "netflix", [UI_BUTTON_APPS] = "apps",
};
static const char *const place_keys[UI_BUTTON_PLACE_COUNT] = {
  [UI_BUTTON_NOTHING] = "nothing", [UI_BUTTON_LIVE_TV] = "live_tv", [UI_BUTTON_GUIDE] = "guide",
  [UI_BUTTON_RECORDINGS] = "recordings", [UI_BUTTON_RADIO] = "radio", [UI_BUTTON_GAMES] = "games",
  [UI_BUTTON_SEARCH] = "search", [UI_BUTTON_CHANNEL] = "channel",
};

static pthread_mutex_t buttons_lock = PTHREAD_MUTEX_INITIALIZER;
static const char *buttons_path;
static struct ui_button_choice choices[UI_BUTTON_COUNT];
static uint32_t extra_codes[UI_EXTRA_BUTTON_LIMIT];
static enum ui_key held_key;
static int64_t held_at_ms;
static int just_learnt;

static void read_line(char *line);
static int button_of_line(const char *name);
static int learnt_button_of_line(const char *name);
static int available(int button);
static int button_of_code(uint32_t code);
static int is_button_key(enum ui_key key);
static int from_other_remote(uint32_t code);
static int index_of(const char *const *keys, int count, const char *key);
static int save(void);

void remote_buttons_load(const char *path) {
  pthread_mutex_lock(&buttons_lock);
  buttons_path = path;
  memcpy(choices, first_choices, sizeof choices);
  memset(extra_codes, NO_CODE, sizeof extra_codes);
  held_key = UI_KEY_NONE;
  just_learnt = 0;
  FILE *file = fopen(path, "r");
  char line[LINE_SIZE];
  while (file && fgets(line, sizeof line, file)) read_line(line);
  if (file) fclose(file);
  pthread_mutex_unlock(&buttons_lock);
}

struct ui_button_choice remote_button_choice(int button) {
  struct ui_button_choice choice = {0};
  if (button < 0 || button >= UI_BUTTON_COUNT) return choice;
  pthread_mutex_lock(&buttons_lock);
  choice = choices[button];
  pthread_mutex_unlock(&buttons_lock);
  return choice;
}

int remote_button_set(int button, const struct ui_button_choice *choice) {
  if (button < 0 || button >= UI_BUTTON_COUNT || !remote_button_choice_valid(choice)) return 1;
  pthread_mutex_lock(&buttons_lock);
  int failed = !available(button);
  if (!failed) {
    choices[button] = *choice;
    failed = save();
  }
  pthread_mutex_unlock(&buttons_lock);
  return failed;
}

int remote_button_available(int button) {
  pthread_mutex_lock(&buttons_lock);
  const int found = available(button);
  pthread_mutex_unlock(&buttons_lock);
  return found;
}

int remote_buttons_full(void) {
  pthread_mutex_lock(&buttons_lock);
  const int full = button_of_code(NO_CODE) == REMOTE_BUTTON_NONE;
  pthread_mutex_unlock(&buttons_lock);
  return full;
}

int remote_buttons_use_other_remote(void) {
  int used = 0;
  pthread_mutex_lock(&buttons_lock);
  for (int i = 0; i < UI_EXTRA_BUTTON_LIMIT; i++) used |= from_other_remote(extra_codes[i]);
  pthread_mutex_unlock(&buttons_lock);
  return used;
}

int remote_button_learn(uint32_t code) {
  if (!remote_button_code_usable(code)) return REMOTE_BUTTON_NONE;
  pthread_mutex_lock(&buttons_lock);
  const int taken = button_of_code(code) != REMOTE_BUTTON_NONE;
  int button = taken ? REMOTE_BUTTON_NONE : button_of_code(NO_CODE);
  if (button != REMOTE_BUTTON_NONE) {
    extra_codes[button - UI_BUTTON_EXTRA] = code;
    choices[button] = (struct ui_button_choice){.place = UI_BUTTON_NOTHING};
    if (save()) {
      extra_codes[button - UI_BUTTON_EXTRA] = NO_CODE;
      button = REMOTE_BUTTON_NONE;
    }
  }
  pthread_mutex_unlock(&buttons_lock);
  return button;
}

int remote_button_forget(int button) {
  if (button < UI_BUTTON_EXTRA || button >= UI_BUTTON_COUNT) return 1;
  pthread_mutex_lock(&buttons_lock);
  extra_codes[button - UI_BUTTON_EXTRA] = NO_CODE;
  choices[button] = (struct ui_button_choice){.place = UI_BUTTON_NOTHING};
  const int failed = save();
  pthread_mutex_unlock(&buttons_lock);
  return failed;
}

uint32_t remote_button_code(int button) {
  if (button < UI_BUTTON_EXTRA || button >= UI_BUTTON_COUNT) return NO_CODE;
  pthread_mutex_lock(&buttons_lock);
  const uint32_t code = extra_codes[button - UI_BUTTON_EXTRA];
  pthread_mutex_unlock(&buttons_lock);
  return code;
}

int remote_button_code_usable(uint32_t code) {
  return from_other_remote(code) ||
    (code != NO_CODE && code != UNNAMED_CODE && code <= LARGEST_VENDOR_CODE);
}

enum ui_key remote_button_extra_key(uint32_t code) {
  if (!remote_button_code_usable(code)) return UI_KEY_NONE;
  pthread_mutex_lock(&buttons_lock);
  const int button = button_of_code(code);
  pthread_mutex_unlock(&buttons_lock);
  if (button == REMOTE_BUTTON_NONE) return UI_KEY_NONE;
  return (enum ui_key)(UI_KEY_EXTRA_1 + button - UI_BUTTON_EXTRA);
}

int remote_button_held(enum ui_key key, const struct remote_signal *signal) {
  if (!is_button_key(key)) {
    held_key = key;
    return 0;
  }
  const int unmarked = signal->infrared && from_other_remote(signal->code);
  const int64_t gap_ms = just_learnt ? LEARNT_GAP_MS : unmarked ? UNMARKED_GAP_MS : 0;
  const int goes_on = key == held_key && signal->at_ms - held_at_ms < gap_ms;
  if (!goes_on) just_learnt = 0;
  held_key = key;
  held_at_ms = signal->at_ms;
  return signal->repeated || goes_on;
}

void remote_button_wait_for_end(enum ui_key key, int64_t at_ms) {
  just_learnt = 1;
  held_key = key;
  held_at_ms = at_ms;
}

int remote_button_choice_valid(const struct ui_button_choice *choice) {
  if ((int)choice->place < 0 || choice->place >= UI_BUTTON_PLACE_COUNT) return 0;
  const size_t length = strnlen(choice->channel, sizeof choice->channel);
  if (choice->place != UI_BUTTON_CHANNEL) return !length;
  return length && length < sizeof choice->channel &&
    (own_stream_id_good(choice->channel) ||
      strspn(choice->channel, UUID_CHARACTERS) == length);
}

static void read_line(char *line) {
  line[strcspn(line, "\r\n")] = 0;
  char *place = strchr(line, '=');
  if (!place) return;
  *place++ = 0;
  char *channel = strchr(place, ' ');
  if (channel) *channel++ = 0;
  const int chosen = index_of(place_keys, UI_BUTTON_PLACE_COUNT, place);
  if (chosen < 0) return;
  struct ui_button_choice choice = {.place = (enum ui_button_place)chosen};
  if (channel && strlen(channel) >= sizeof choice.channel) return;
  if (channel) snprintf(choice.channel, sizeof choice.channel, "%s", channel);
  if (!remote_button_choice_valid(&choice)) return;
  const int button = button_of_line(line);
  if (button != REMOTE_BUTTON_NONE) choices[button] = choice;
}

static int button_of_line(const char *name) {
  const int button = index_of(button_keys, UI_BUTTON_EXTRA, name);
  return button < 0 ? learnt_button_of_line(name) : button;
}

static int learnt_button_of_line(const char *name) {
  int number = 0;
  int used = 0;
  unsigned code = NO_CODE;
  if (sscanf(name, EXTRA_LINE_FORMAT, &number, &code, &used) != 2 || name[used]) {
    return REMOTE_BUTTON_NONE;
  }
  if (number < 1 || number > UI_EXTRA_BUTTON_LIMIT) return REMOTE_BUTTON_NONE;
  const int repeated_line = extra_codes[number - 1] != NO_CODE;
  const int taken = button_of_code(code) != REMOTE_BUTTON_NONE;
  if (!remote_button_code_usable(code) || repeated_line || taken) return REMOTE_BUTTON_NONE;
  extra_codes[number - 1] = code;
  return UI_BUTTON_EXTRA + number - 1;
}

static int available(int button) {
  if (button < 0 || button >= UI_BUTTON_COUNT) return 0;
  return button < UI_BUTTON_EXTRA || extra_codes[button - UI_BUTTON_EXTRA] != NO_CODE;
}

static int button_of_code(uint32_t code) {
  for (int i = 0; i < UI_EXTRA_BUTTON_LIMIT; i++) {
    if (extra_codes[i] == code) return UI_BUTTON_EXTRA + i;
  }
  return REMOTE_BUTTON_NONE;
}

static int from_other_remote(uint32_t code) {
  return (code & REMOTE_KEY_TAG_MASK) == REMOTE_OTHER_TAG;
}

static int is_button_key(enum ui_key key) {
  return key == UI_KEY_NETFLIX || key == UI_KEY_APPS ||
    (key >= UI_KEY_EXTRA_1 && key < UI_KEY_EXTRA_1 + UI_EXTRA_BUTTON_LIMIT);
}

static int index_of(const char *const *keys, int count, const char *key) {
  for (int i = 0; i < count; i++) {
    if (!strcmp(keys[i], key)) return i;
  }
  return -1;
}

static int save(void) {
  if (!buttons_path) return 1;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(buttons_path, temporary, sizeof temporary);
  if (!file) return 1;
  for (int i = 0; i < UI_BUTTON_COUNT; i++) {
    if (!available(i)) continue;
    const int channel = choices[i].place == UI_BUTTON_CHANNEL;
    if (i < UI_BUTTON_EXTRA) fprintf(file, "%s", button_keys[i]);
    else fprintf(file, "extra_%d %08x", i - UI_BUTTON_EXTRA + 1, extra_codes[i - UI_BUTTON_EXTRA]);
    fprintf(file, "=%s%s%s\n", place_keys[choices[i].place], channel ? " " : "",
      choices[i].channel);
  }
  return durable_file_commit(file, temporary, buttons_path) != 0;
}

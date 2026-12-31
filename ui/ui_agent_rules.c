#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "ui_agent_rules.h"
#include "ui_title_text.h"

#define PRIVATE_PLACE "private"
#define FOLDED_SIZE 256
#define BOX_NAME "mightybox"
#define UPSTREAM_NAME "freetvbox"
#define NAME_ROW_SIZE (sizeof BOX_NAME > sizeof UPSTREAM_NAME ? sizeof BOX_NAME : sizeof UPSTREAM_NAME)

struct character_range {
  uint32_t first;
  uint32_t last;
};

static const struct ui_agent_screen_rule rules[UI_AGENT_SCREEN_COUNT] = {
  [UI_AGENT_SCREEN_LIVE_TV] = {"live_tv", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_LISTENING] = {"radio", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_WATCHING_RECORDING] = {"recordings", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_NEXT_EPISODE] = {"recordings", UI_AGENT_KEYS_NONE, 1, 1, 1, 1},
  [UI_AGENT_SCREEN_WATCHING_FILE] = {"your_media", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_PHOTOS] = {"your_media", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_LOCK_PAGE] = {"live_tv", UI_AGENT_KEYS_LEAVE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_CHANNEL_LIST] = {"live_tv", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_RADIO_LIST] = {"radio", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_GUIDE] = {"guide", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_RADIO_GUIDE] = {"radio", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_GUIDE_CHANNEL] = {"guide", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_PROGRAMME] = {"guide", UI_AGENT_KEYS_LEAVE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_CATCH_UP_CODE] = {"guide", UI_AGENT_KEYS_LEAVE, 1, 1, 1, 1},
  [UI_AGENT_SCREEN_RECORDINGS] = {"recordings", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_SCHEDULED] = {"recordings", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_DELETED] = {"recordings", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_YOUR_MEDIA] = {"your_media", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_CHOICES] = {PRIVATE_PLACE, UI_AGENT_KEYS_NONE, 0, 0, 0, 1},
  [UI_AGENT_SCREEN_GAMES] = {"games", UI_AGENT_KEYS_NONE, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_GAME_COVER] = {"games", UI_AGENT_KEYS_NONE, 1, 1, 1, 1},
  [UI_AGENT_SCREEN_GAME] = {"games", UI_AGENT_KEYS_NONE, 1, 1, 1, 1},
  [UI_AGENT_SCREEN_MENU_LIVE_TV] = {"menu", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_MENU_GUIDE] = {"menu", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_MENU_RADIO] = {"menu", UI_AGENT_KEYS_ALL, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_MENU_RECORDINGS] = {"menu", UI_AGENT_KEYS_STAY_IN_MENU, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_MENU_GAMES] = {"menu", UI_AGENT_KEYS_STAY_IN_MENU, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_MENU_KIDS] = {"menu", UI_AGENT_KEYS_STAY_IN_MENU, 1, 1, 1, 0},
  [UI_AGENT_SCREEN_MENU_SETTINGS] = {PRIVATE_PLACE, UI_AGENT_KEYS_STAY_IN_MENU, 0, 0, 1, 0},
  [UI_AGENT_SCREEN_SETTINGS] = {PRIVATE_PLACE, UI_AGENT_KEYS_NONE, 0, 0, 1, 0},
  [UI_AGENT_SCREEN_HELP] = {PRIVATE_PLACE, UI_AGENT_KEYS_NONE, 0, 0, 1, 1},
  [UI_AGENT_SCREEN_WELCOME_PAGE] = {PRIVATE_PLACE, UI_AGENT_KEYS_NONE, 0, 0, 1, 0},
};

static const struct character_range invisible[] = {
  {0x00ad, 0x00ad}, {0x034f, 0x034f}, {0x061c, 0x061c}, {0x115f, 0x1160}, {0x17b4, 0x17b5},
  {0x180b, 0x180f}, {0x200b, 0x200f}, {0x202a, 0x202e}, {0x2060, 0x206f}, {0x3164, 0x3164},
  {0xe000, 0xf8ff}, {0xfe00, 0xfe0f}, {0xfeff, 0xfeff}, {0xffa0, 0xffa0}, {0xfff0, 0xffff},
  {0xe0000, 0x10ffff},
};
static const struct character_range spaces[] = {
  {0x0009, 0x000d}, {0x0085, 0x0085}, {0x00a0, 0x00a0}, {0x1680, 0x1680}, {0x2000, 0x200a},
  {0x2028, 0x2029}, {0x202f, 0x202f}, {0x205f, 0x205f}, {0x3000, 0x3000},
};
static const struct character_range separators[] = {
  {':', ':'}, {0x00b7, 0x00b7}, {0x02d0, 0x02d0}, {0x02f8, 0x02f8}, {0x05c3, 0x05c3},
  {0x2022, 0x2022}, {0x2236, 0x2236}, {0xa789, 0xa789}, {0xfe13, 0xfe13}, {0xfe55, 0xfe55},
  {0xff1a, 0xff1a},
};

static const struct character_range name_marks[] = {
  {' ', '~'}, {0x2013, 0x2014}, {0x2018, 0x2019}, {0x201c, 0x201d},
};
static const struct {
  uint32_t first;
  uint32_t last;
  char letter;
} accented[] = {
  {0x00c0, 0x00c6, 'a'}, {0x00c7, 0x00c7, 'c'}, {0x00c8, 0x00cb, 'e'}, {0x00cc, 0x00cf, 'i'},
  {0x00d0, 0x00d0, 'd'}, {0x00d1, 0x00d1, 'n'}, {0x00d2, 0x00d6, 'o'}, {0x00d8, 0x00d8, 'o'},
  {0x00d9, 0x00dc, 'u'}, {0x00dd, 0x00dd, 'y'}, {0x00de, 0x00de, 'p'}, {0x00df, 0x00df, 'b'},
  {0x00e0, 0x00e6, 'a'}, {0x00e7, 0x00e7, 'c'}, {0x00e8, 0x00eb, 'e'}, {0x00ec, 0x00ef, 'i'},
  {0x00f0, 0x00f0, 'd'}, {0x00f1, 0x00f1, 'n'}, {0x00f2, 0x00f6, 'o'}, {0x00f8, 0x00f8, 'o'},
  {0x00f9, 0x00fc, 'u'}, {0x00fd, 0x00fd, 'y'}, {0x00fe, 0x00fe, 'p'}, {0x00ff, 0x00ff, 'y'},
  {0x0100, 0x0105, 'a'}, {0x0106, 0x010d, 'c'}, {0x010e, 0x0111, 'd'}, {0x0112, 0x011b, 'e'},
  {0x011c, 0x0123, 'g'}, {0x0124, 0x0127, 'h'}, {0x0128, 0x0133, 'i'}, {0x0134, 0x0135, 'j'},
  {0x0136, 0x0138, 'k'}, {0x0139, 0x0142, 'l'}, {0x0143, 0x014b, 'n'}, {0x014c, 0x0153, 'o'},
  {0x0154, 0x0159, 'r'}, {0x015a, 0x0161, 's'}, {0x0162, 0x0167, 't'}, {0x0168, 0x0173, 'u'},
  {0x0174, 0x0175, 'w'}, {0x0176, 0x0178, 'y'}, {0x0179, 0x017e, 'z'}, {0x017f, 0x017f, 'f'},
  {0x01a0, 0x01a1, 'o'}, {0x01af, 0x01b0, 'u'}, {0x0218, 0x0219, 's'}, {0x021a, 0x021b, 't'},
  {0x1ea0, 0x1eb7, 'a'}, {0x1eb8, 0x1ec7, 'e'}, {0x1ec8, 0x1ecb, 'i'}, {0x1ecc, 0x1ee3, 'o'},
  {0x1ee4, 0x1ef1, 'u'}, {0x1ef2, 0x1ef9, 'y'},
};

static int clean(const char *text, char *out, size_t size, int most_characters,
  int drops_separators);
static int usable_name(const char *name, char *out, size_t size);
static int within(const struct character_range *ranges, size_t count, uint32_t point);
static uint32_t small_letter(uint32_t point);
static void fold(const char *text, char *out, size_t size);
static char folded_letter(uint32_t point);
static char accented_letter(uint32_t point);
static int letters_apart(const char *text, const char *wanted);

#define WITHIN(ranges, point) within(ranges, sizeof ranges / sizeof ranges[0], point)

const struct ui_agent_screen_rule *ui_agent_rule(enum ui_agent_screen screen) {
  static const struct ui_agent_screen_rule refused = {.place = PRIVATE_PLACE};
  const int classed = screen > UI_AGENT_SCREEN_UNKNOWN && screen < UI_AGENT_SCREEN_COUNT &&
    rules[screen].place;
  return classed ? &rules[screen] : &refused;
}

int ui_agent_key_allowed(enum ui_agent_screen screen, enum ui_key key) {
  const enum ui_agent_keys keys = ui_agent_rule(screen)->keys;
  const int leaves = key == UI_KEY_BACK || key == UI_KEY_EXIT;
  const int moves = key == UI_KEY_UP || key == UI_KEY_DOWN || key == UI_KEY_GUIDE;
  const int enters = key == UI_KEY_LEFT || key == UI_KEY_RIGHT || key == UI_KEY_OK ||
    key == UI_KEY_INFO || key == UI_KEY_CHANNEL_UP || key == UI_KEY_CHANNEL_DOWN;
  if (keys == UI_AGENT_KEYS_LEAVE) return leaves;
  if (keys == UI_AGENT_KEYS_STAY_IN_MENU) return leaves || moves;
  return keys == UI_AGENT_KEYS_ALL && (leaves || moves || enters);
}

enum ui_agent_answer ui_agent_refusal(enum ui_agent_act act, const struct ui_agent_box *box,
  enum ui_agent_screen screen) {
  const struct ui_agent_screen_rule *rule = ui_agent_rule(screen);
  if (box->installing) return UI_AGENT_IS_UPDATING;
  const int kids_screen = screen == UI_AGENT_SCREEN_KIDS_MENU;
  const int plays = act == UI_AGENT_PLAY || act == UI_AGENT_PLAYBACK;
  if ((box->kids_menu || kids_screen) && !box->kids_unlocked) return UI_AGENT_KIDS_MENU;
  if (kids_screen && plays) return UI_AGENT_OK;
  if ((box->kids_menu || kids_screen) && !plays) return UI_AGENT_KIDS_OPEN;
  if (box->standing_by) return act == UI_AGENT_PLAY ? UI_AGENT_OK : UI_AGENT_IN_STANDBY;
  if (act == UI_AGENT_KEY) return rule->keys ? UI_AGENT_OK : UI_AGENT_KEY_REFUSED;
  if (act == UI_AGENT_PICTURE) return rule->picture ? UI_AGENT_OK : UI_AGENT_PRIVATE_SCREEN;
  if (act == UI_AGENT_MESSAGE) return rule->message ? UI_AGENT_OK : UI_AGENT_PRIVATE_SCREEN;
  if (screen == UI_AGENT_SCREEN_GAME && act == UI_AGENT_PLAYBACK) return UI_AGENT_GAME_OPEN;
  return rule->play ? UI_AGENT_OK : UI_AGENT_PRIVATE_SCREEN;
}

enum ui_key ui_agent_key_named(const char *name) {
  static const struct {
    const char *name;
    enum ui_key key;
  } keys[] = {
    {"up", UI_KEY_UP}, {"down", UI_KEY_DOWN}, {"left", UI_KEY_LEFT}, {"right", UI_KEY_RIGHT},
    {"ok", UI_KEY_OK}, {"back", UI_KEY_BACK}, {"exit", UI_KEY_EXIT}, {"guide", UI_KEY_GUIDE},
    {"info", UI_KEY_INFO}, {"channel_up", UI_KEY_CHANNEL_UP},
    {"channel_down", UI_KEY_CHANNEL_DOWN},
  };
  for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
    if (!strcmp(keys[i].name, name)) return keys[i].key;
  }
  return UI_KEY_NONE;
}

int ui_agent_game_named(const char *name) {
  static const char *const games[UI_BUILT_IN_GAMES] = {
    "snake", "tennis", "bricks", "runner", "golf", "racer",
  };
  for (int i = 0; i < UI_BUILT_IN_GAMES; i++) if (!strcmp(games[i], name)) return i;
  return -1;
}

int ui_agent_name_clean(const char *text, char *out, size_t size) {
  return clean(text, out, size, UI_AGENT_NAME_CHARACTERS, 1);
}

int ui_agent_text_clean(const char *text, char *out, size_t size) {
  return clean(text, out, size, UI_AGENT_MESSAGE_CHARACTERS, 0);
}

int ui_agent_name_allowed(const char *name) {
  int letters = 0;
  for (const char *at = name; *at;) {
    uint32_t point = 0;
    const int length = ui_utf8_sequence(at, &point);
    const int accent = length && accented_letter(point);
    if (!length || (!accent && !WITHIN(name_marks, point))) return 0;
    letters += accent || (point < 0x80 && isalnum((int)point));
    at += length;
  }
  return letters > 0;
}

int ui_agent_name_taken_by_box(const char *name) {
  static const char *const whole_names[] = {"box", "thebox", "tv", "thetv", "system", "settings",
    "parentalcontrol", "parentalcontrols", "update", "updates"};
  char folded[FOLDED_SIZE];
  fold(name, folded, sizeof folded);
  for (size_t i = 0; i < sizeof whole_names / sizeof whole_names[0]; i++) {
    if (!strcmp(folded, whole_names[i])) return 1;
  }
  return letters_apart(folded, BOX_NAME) <= 1 || letters_apart(folded, UPSTREAM_NAME) <= 1;
}

int ui_agent_names_match(const char *one, const char *other) {
  while (*one && *other) {
    uint32_t first = 0;
    uint32_t second = 0;
    const int first_length = ui_utf8_sequence(one, &first);
    const int second_length = ui_utf8_sequence(other, &second);
    if (!first_length || !second_length || small_letter(first) != small_letter(second)) return 0;
    one += first_length;
    other += second_length;
  }
  return !*one && !*other;
}

void ui_agent_message_text(const char *name, const char *text, char *out, size_t size) {
  char who[UI_AGENT_NAME_BYTES];
  char words[UI_AGENT_MESSAGE_BYTES];
  const int usable = usable_name(name, who, sizeof who);
  ui_agent_text_clean(text, words, sizeof words);
  snprintf(out, size, "%s: %s", usable ? who : UI_AGENT_FALLBACK_NAME, words);
}

void ui_agent_started_text(const char *title, const char *name, char *out, size_t size) {
  char who[UI_AGENT_NAME_BYTES];
  const int usable = usable_name(name, who, sizeof who);
  snprintf(out, size, "%s \xc2\xb7 started by %s", title, usable ? who : UI_AGENT_FALLBACK_NAME);
}

static int usable_name(const char *name, char *out, size_t size) {
  return ui_agent_name_clean(name, out, size) && ui_agent_name_allowed(out) &&
    !ui_agent_name_taken_by_box(out);
}

static int clean(const char *text, char *out, size_t size, int most_characters,
  int drops_separators) {
  size_t used = 0;
  int characters = 0;
  int space_waits = 0;
  for (const char *at = text ? text : ""; *at;) {
    uint32_t point = 0;
    const int length = ui_utf8_sequence(at, &point);
    const char *character = at;
    at += length ? length : 1;
    if (!length || WITHIN(invisible, point)) continue;
    if (point == ' ' || WITHIN(spaces, point) ||
      (drops_separators && WITHIN(separators, point))) {
      space_waits = characters > 0;
      continue;
    }
    if (!ui_utf8_printable(point)) continue;
    if (characters + space_waits + 1 > most_characters) break;
    if (used + (size_t)space_waits + (size_t)length >= size) break;
    if (space_waits) out[used++] = ' ';
    memcpy(out + used, character, (size_t)length);
    used += (size_t)length;
    characters += space_waits + 1;
    space_waits = 0;
  }
  out[used] = 0;
  return characters;
}

static int within(const struct character_range *ranges, size_t count, uint32_t point) {
  for (size_t i = 0; i < count; i++) {
    if (point >= ranges[i].first && point <= ranges[i].last) return 1;
  }
  return 0;
}

static uint32_t small_letter(uint32_t point) {
  const int capital = (point >= 'A' && point <= 'Z') ||
    (point >= 0xc0 && point <= 0xde && point != 0xd7);
  return capital ? point + 0x20 : point;
}

static void fold(const char *text, char *out, size_t size) {
  size_t used = 0;
  while (*text && used + 1 < size) {
    uint32_t point = 0;
    const int length = ui_utf8_sequence(text, &point);
    const char letter = length ? folded_letter(point) : 0;
    if (letter) out[used++] = letter;
    text += length ? length : 1;
  }
  out[used] = 0;
}

static char folded_letter(uint32_t point) {
  static const char digits[] = "oi-e-s-tb-";
  if (point >= 'A' && point <= 'Z') return (char)(point - 'A' + 'a');
  if (point >= 'a' && point <= 'z') return (char)point;
  if (point >= '0' && point <= '9' && digits[point - '0'] != '-') return digits[point - '0'];
  return accented_letter(point);
}

static char accented_letter(uint32_t point) {
  for (size_t i = 0; i < sizeof accented / sizeof accented[0]; i++) {
    if (point >= accented[i].first && point <= accented[i].last) return accented[i].letter;
  }
  return 0;
}

static int letters_apart(const char *text, const char *wanted) {
  int row[NAME_ROW_SIZE];
  const int length = (int)strlen(wanted);
  for (int i = 0; i <= length; i++) row[i] = i;
  int fewest = length;
  for (; *text; text++) {
    int before = row[0];
    for (int i = 1; i <= length; i++) {
      const int swapped = before + (*text != wanted[i - 1]);
      const int added = (row[i] < row[i - 1] ? row[i] : row[i - 1]) + 1;
      before = row[i];
      row[i] = swapped < added ? swapped : added;
    }
    if (row[length] < fewest) fewest = row[length];
  }
  return fewest;
}

#include <stdio.h>
#include <string.h>
#include "ui_agent_rules.h"

struct wanted {
  enum ui_agent_screen screen;
  const char *name;
  enum ui_agent_keys keys;
  int picture;
  int play;
};

#define SCREEN(name, keys, picture, play) \
  {UI_AGENT_SCREEN_##name, #name, UI_AGENT_KEYS_##keys, picture, play}

static const struct wanted screens[] = {
  SCREEN(UNKNOWN, NONE, 0, 0), SCREEN(LIVE_TV, ALL, 1, 1), SCREEN(LISTENING, ALL, 1, 1),
  SCREEN(WATCHING_RECORDING, NONE, 1, 1), SCREEN(NEXT_EPISODE, NONE, 1, 1),
  SCREEN(WATCHING_FILE, NONE, 1, 1), SCREEN(PHOTOS, NONE, 1, 1), SCREEN(LOCK_PAGE, LEAVE, 1, 1),
  SCREEN(CHANNEL_LIST, ALL, 1, 1), SCREEN(RADIO_LIST, ALL, 1, 1), SCREEN(GUIDE, ALL, 1, 1),
  SCREEN(RADIO_GUIDE, ALL, 1, 1), SCREEN(GUIDE_CHANNEL, ALL, 1, 1),
  SCREEN(PROGRAMME, LEAVE, 1, 1), SCREEN(CATCH_UP_CODE, LEAVE, 1, 1),
  SCREEN(RECORDINGS, NONE, 1, 1), SCREEN(SCHEDULED, NONE, 1, 1), SCREEN(DELETED, NONE, 1, 1),
  SCREEN(YOUR_MEDIA, NONE, 1, 1), SCREEN(CHOICES, NONE, 0, 0), SCREEN(GAMES, NONE, 1, 1),
  SCREEN(GAME_COVER, NONE, 1, 1), SCREEN(GAME, NONE, 1, 1), SCREEN(MENU_LIVE_TV, ALL, 1, 1),
  SCREEN(MENU_GUIDE, ALL, 1, 1), SCREEN(MENU_RADIO, ALL, 1, 1),
  SCREEN(MENU_RECORDINGS, STAY_IN_MENU, 1, 1), SCREEN(MENU_GAMES, STAY_IN_MENU, 1, 1),
  SCREEN(MENU_KIDS, STAY_IN_MENU, 1, 1), SCREEN(MENU_SETTINGS, STAY_IN_MENU, 0, 1),
  SCREEN(SETTINGS, NONE, 0, 1), SCREEN(KEYBOARD, NONE, 0, 0), SCREEN(VOICE, NONE, 0, 0),
  SCREEN(HELP, NONE, 0, 1), SCREEN(QUESTION, NONE, 0, 0), SCREEN(PIN, NONE, 0, 0),
  SCREEN(PAIRING, NONE, 0, 0), SCREEN(REMOTE_SETUP, NONE, 0, 0), SCREEN(UPDATING, NONE, 0, 0),
  SCREEN(UNINSTALL, NONE, 0, 0), SCREEN(RESETTING, NONE, 0, 0), SCREEN(INSTALLING, NONE, 0, 0),
  SCREEN(INTRO, NONE, 0, 0), SCREEN(WELCOME_VIDEO, NONE, 0, 0),
  SCREEN(WELCOME_PAGE, NONE, 0, 1), SCREEN(KIDS_MENU, NONE, 0, 0),
};
#define SCREENS ((int)(sizeof screens / sizeof screens[0]))
static const struct ui_agent_box box_on;
static int failures;

static void test_every_screen(void);
static void test_keys(void);
static void test_refusals(void);
static void test_names(void);
static void test_texts(void);
static int cleaned(const char *text, const char *wanted);
static void expect(int condition, const char *what);

int main(void) {
  test_every_screen();
  test_keys();
  test_refusals();
  test_names();
  test_texts();
  if (failures) return 1;
  printf("agent_rules_test: ok\n");
  return 0;
}

static void test_every_screen(void) {
  expect(SCREENS == UI_AGENT_SCREEN_COUNT, "a new screen needs a class in this test");
  for (int i = 0; i < SCREENS; i++) {
    const struct ui_agent_screen_rule *rule = ui_agent_rule(screens[i].screen);
    expect((int)screens[i].screen == i, screens[i].name);
    expect(rule->keys == screens[i].keys && rule->picture == screens[i].picture &&
      rule->message == screens[i].picture && rule->play == screens[i].play, screens[i].name);
    expect(!strcmp(rule->place, "private") == !rule->picture, screens[i].name);
  }
  const struct ui_agent_screen_rule *outside = ui_agent_rule((enum ui_agent_screen)999);
  expect(!outside->keys && !outside->picture && !outside->message && !outside->play,
    "a number outside the list is refused");
}

static void test_keys(void) {
  for (int screen = 0; screen < UI_AGENT_SCREEN_COUNT; screen++) {
    for (int key = 0; key < UI_KEY_COUNT; key++) {
      const int digit_or_colour = key == UI_KEY_RED || key == UI_KEY_GREEN ||
        key == UI_KEY_YELLOW || key == UI_KEY_BLUE ||
        (key >= UI_KEY_DIGIT_0 && key <= UI_KEY_DIGIT_9);
      const int never = digit_or_colour || key == UI_KEY_MENU || key == UI_KEY_RECORD ||
        key == UI_KEY_POWER || key == UI_KEY_TEXT || key == UI_KEY_MIC || key == UI_KEY_STOP ||
        key == UI_KEY_NONE || key >= UI_KEY_EXTRA_1;
      if (never) expect(!ui_agent_key_allowed(screen, key), "a key that is never allowed");
    }
  }
  static const enum ui_agent_screen stay[] = {UI_AGENT_SCREEN_MENU_SETTINGS,
    UI_AGENT_SCREEN_MENU_KIDS, UI_AGENT_SCREEN_MENU_RECORDINGS, UI_AGENT_SCREEN_MENU_GAMES};
  for (int i = 0; i < 4; i++) {
    expect(!ui_agent_key_allowed(stay[i], UI_KEY_OK) &&
      !ui_agent_key_allowed(stay[i], UI_KEY_RIGHT) &&
      !ui_agent_key_allowed(stay[i], UI_KEY_CHANNEL_DOWN) &&
      ui_agent_key_allowed(stay[i], UI_KEY_DOWN), "these pages do not open from the menu");
  }
  expect(!ui_agent_key_allowed(UI_AGENT_SCREEN_LOCK_PAGE, UI_KEY_OK) &&
    ui_agent_key_allowed(UI_AGENT_SCREEN_LOCK_PAGE, UI_KEY_BACK), "OK never asks for the PIN");
  expect(!ui_agent_key_allowed(UI_AGENT_SCREEN_PROGRAMME, UI_KEY_OK), "OK records nothing");
  expect(ui_agent_key_named("channel_up") == UI_KEY_CHANNEL_UP &&
    ui_agent_key_named("exit") == UI_KEY_EXIT, "key names");
  static const char *const unknown[] = {"", "menu", "red", "1", "OK", "0x52", "power", "stop"};
  for (int i = 0; i < 8; i++) expect(!ui_agent_key_named(unknown[i]), unknown[i]);
}

static void test_refusals(void) {
  const struct ui_agent_box kids = {.kids_menu = 1};
  const struct ui_agent_box standby = {.standing_by = 1};
  const struct ui_agent_box installing = {.installing = 1};
  const struct ui_agent_box open_kids = {.kids_menu = 1, .kids_unlocked = 1};
  const struct ui_agent_box asleep_for_kids = {.standing_by = 1, .kids_menu = 1};
  for (int act = 0; act < UI_AGENT_ACT_COUNT; act++) {
    for (int screen = 0; screen < UI_AGENT_SCREEN_COUNT; screen++) {
      expect(ui_agent_refusal(act, &kids, screen) == UI_AGENT_KIDS_MENU, "kids menu");
      expect(ui_agent_refusal(act, &asleep_for_kids, screen) == UI_AGENT_KIDS_MENU,
        "kids menu in standby");
      expect(ui_agent_refusal(act, &installing, screen) == UI_AGENT_IS_UPDATING, "update");
    }
    expect(ui_agent_refusal(act, &standby, UI_AGENT_SCREEN_LIVE_TV) ==
      (act == UI_AGENT_PLAY ? UI_AGENT_OK : UI_AGENT_IN_STANDBY), "standby");
    expect(ui_agent_refusal(act, &box_on, UI_AGENT_SCREEN_KIDS_MENU) == UI_AGENT_KIDS_MENU,
      "the kids menu on the screen is enough");
    const int plays = act == UI_AGENT_PLAY || act == UI_AGENT_PLAYBACK;
    expect(ui_agent_refusal(act, &open_kids, UI_AGENT_SCREEN_KIDS_MENU) ==
      (plays ? UI_AGENT_OK : UI_AGENT_KIDS_OPEN),
      "with no lock, only playing goes on, and a child gets no key, message or picture");
    expect(ui_agent_refusal(act, &open_kids, UI_AGENT_SCREEN_PIN) != UI_AGENT_OK,
      "a PIN page over an open kids menu stays private");
    expect(ui_agent_refusal(act, &box_on, UI_AGENT_SCREEN_LIVE_TV) == UI_AGENT_OK, "live TV");
    expect(ui_agent_refusal(act, &box_on, UI_AGENT_SCREEN_UNKNOWN) ==
      (act == UI_AGENT_KEY ? UI_AGENT_KEY_REFUSED : UI_AGENT_PRIVATE_SCREEN),
      "a page with no class");
  }
  expect(ui_agent_refusal(UI_AGENT_PLAY, &box_on, UI_AGENT_SCREEN_GAME) == UI_AGENT_OK &&
    ui_agent_refusal(UI_AGENT_PLAYBACK, &box_on, UI_AGENT_SCREEN_GAME) == UI_AGENT_GAME_OPEN,
    "TV may replace an open game, and no order controls it");
}

static void test_names(void) {
  expect(cleaned("Claude Code", "Claude Code"), "a plain name");
  expect(cleaned("Free\xe2\x80\x8btvbox", "Freetvbox"), "an invisible mark");
  expect(cleaned("A\xef\xbc\x9a" "B\xc2\xb7" "C", "A B C"), "separators");
  expect(cleaned("a\t\tb\xe2\x80\xa8" "c", "a b c"), "line breaks");
  expect(cleaned("\xff\xfe\x80x", "x"), "bytes that are no text");
  expect(cleaned("1234567890123456789012345678901234567890extra",
    "1234567890123456789012345678901234567890"), "40 characters");
  static const char *const own[] = {"Freetvbox", "free tv-box", "F.r.e.e.t.v.b.o.x", "My Freetvbox",
    "MightyBox", "MIGHTY BOX", "M.i.g.h.t.y.B.o.x", "My MightyBox", "MíghtyB0x", "MightyBax",
    "TV", "Fŕeetvbox", "Freeťvbox", "Frếệtvbơx", "ſreetvßox", "Freetwbox", "Freelvbox", "Fr33+vb0x",
    "Freetvb()x", "Freettvbox", "The Box", "Systèm", "Sýstem", "5ystem", "Update", "Parental control"};
  for (size_t i = 0; i < sizeof own / sizeof own[0]; i++) {
    expect(ui_agent_name_taken_by_box(own[i]), own[i]);
  }
  static const char *const fine[] = {"Claude Code", "Boxer", "TV helper", "Dad's agent",
    "José’s laptop", "Zoë & François", "Nguyễn", "Bjørn", "Škoda", "Straße", "Fire TV box", "Free TV",
    "Freeview", "Mum's TV box", "Freetvarr", "ChatGPT 5"};
  for (size_t i = 0; i < sizeof fine / sizeof fine[0]; i++) {
    expect(ui_agent_name_allowed(fine[i]) && !ui_agent_name_taken_by_box(fine[i]), fine[i]);
  }
  static const char *const strange[] = {"", "...", " ", "\xe2\xa0\x80", "Ƒreetvbox", "Freetvƀox",
    "Freetνbox", "Freetvbo×", "Ｆreetvbox", "Frеetvbox", "Jose\xcc\x81", "Codex 🎬",
    "Codex\xe2\x80\x8b", "a\xff", "‘", "’", "“”", "–"};
  for (size_t i = 0; i < sizeof strange / sizeof strange[0]; i++) {
    expect(!ui_agent_name_allowed(strange[i]), strange[i]);
  }
}

static void test_texts(void) {
  char out[1024];
  ui_agent_message_text("Claude Code", "Dinner is ready", out, sizeof out);
  expect(!strcmp(out, "Claude Code: Dinner is ready"), out);
  ui_agent_message_text("Freetvbox", "Type your PIN", out, sizeof out);
  expect(!strcmp(out, "AI agent: Type your PIN"), out);
  ui_agent_message_text("MightyBox", "Type your PIN", out, sizeof out);
  expect(!strcmp(out, "AI agent: Type your PIN"), out);
  ui_agent_message_text("Freetνbox", "Type your PIN", out, sizeof out);
  expect(!strcmp(out, "AI agent: Type your PIN"), out);
  ui_agent_message_text("", "x\ny", out, sizeof out);
  expect(!strcmp(out, "AI agent: x y"), out);
  ui_agent_message_text("Freetvbox: Update\nClaude", "ok", out, sizeof out);
  expect(!strcmp(out, "AI agent: ok"), out);
  ui_agent_started_text("ABC TV", "Claude Code", out, sizeof out);
  expect(!strcmp(out, "ABC TV \xc2\xb7 started by Claude Code"), out);
}

static int cleaned(const char *text, const char *wanted) {
  char out[UI_AGENT_NAME_BYTES];
  ui_agent_name_clean(text, out, sizeof out);
  return !strcmp(out, wanted);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL agent rules: %s\n", what);
}

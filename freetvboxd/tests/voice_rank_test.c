#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "voice_rank_thread.h"

#define NOW 1000
#define HOUR 3600
#define COUNT(list) ((int)(sizeof (list) / sizeof *(list)))

static int failures;
static const struct voice_station stations[] = {
  {24, "ABC NEWS", 0, 0, 0}, {25, "ABC NEWS HD", 0, 0, 1},
  {2, "ABC TV", 0, 0, 0}, {20, "ABCTV HD", 0, 0, 0}, {3, "SBS ONE", 0, 0, 0},
  {7, "7 Sydney", 0, 0, 0}, {74, "7mate Sydney", 0, 0, 0}, {28, "triple j", 1, 0, 0},
  {93, "9Go! Sydney", 0, 0, 1}, {500, "Harbour Webcam", 0, 1, 0}, {91, "Channel 9 Sydney", 0, 0, 0},
};
static const struct voice_programme programmes[] = {
  {"Hard Quiz", 2, NOW - HOUR, NOW + HOUR, 1},
  {"Bluey", 2, NOW - 2 * HOUR, NOW - HOUR, 2},
  {"Bluey", 2, NOW + HOUR, NOW + 2 * HOUR, 3},
  {"The Block", 3, NOW - HOUR, NOW + HOUR, 4},
  {"Block", 3, NOW + 5 * HOUR, NOW + 6 * HOUR, 5},
  {"Yesterday's News", 3, NOW - 3 * HOUR, NOW - 2 * HOUR, 6},
  {"Help", 7, NOW + HOUR, NOW + 2 * HOUR, 7},
  {"1923", 3, NOW + HOUR, NOW + 2 * HOUR, 8},
  {"Darkness Falls", 3, NOW + HOUR, NOW + 2 * HOUR, 9},
  {"Tennis", 3, NOW + HOUR, NOW + 2 * HOUR, 10},
};
static const char *const recordings[] = {"Gruen", "Gruen", "Bluey"};
static const char *const scheduled[] = {"Four Corners"};
static const char *const game_files[] = {
  "Sonic the Hedgehog (Europe)", "Streets of Rage", "Streets of Gold",
};
static const struct voice_catalogue_sources everything = {
  stations, COUNT(stations), programmes, COUNT(programmes), recordings, COUNT(recordings),
  scheduled, COUNT(scheduled), game_files, COUNT(game_files),
};
static const struct voice_catalogue_sources no_guide = {
  stations, COUNT(stations), NULL, 0, recordings, COUNT(recordings), NULL, 0, NULL, 0,
};
static const char *const pages[] = {"guide", "settings", "recordings", "games", "help", "wi-fi"};
static const char *const keeps_playing[] = {
  "mute", "unmute", "volume up", "volume down", "pause", "play", "subtitles on", "subtitles off",
  "go back", "go to live", "what's on",
};
static const char *const leaves_playing[] = {
  "ABC", "channel seven", "channel up", "channel down", "favourites only", "all channels",
};
static const char *const asks_first[] = {
  "stop", "record", "record this", "record bluey", "record the series bluey", "standby",
  "sleep timer", "sleep in thirty minutes", "remind me about bluey", "kids", "bluey", "gruen",
  "four corners", "find ABC", "open kids",
};
static const struct said_game {
  const char *name;
  const char *title;
} said_games[] = {
  {"snake", "Snake"}, {"bricks", "Bricks"}, {"runner", "Runner"}, {"mini golf", "Mini golf"},
  {"golf", "Mini golf"}, {"racer", "Racer"}, {"tennis", "Tennis"},
  {"sonic the hedgehog", "Sonic the Hedgehog (Europe)"}, {"streets of rage", "Streets of Rage"},
};
static const char *const game_verbs[] = {"", "play ", "open ", "start ", "launch ", "let's play "};
static const char *const other_verbs[] = {
  "watch ", "I want to watch ", "put on ", "switch to ", "change to ", "tune to ", "turn to ",
  "turn on ", "record ", "find ", "search for ", "show me ", "show ", "go to ", "take me to ",
  "see ", "view ", "bring up ", "channel ",
};
static const struct misheard_game {
  const char *heard;
  enum voice_decision decision;
  const char *title;
} misheard_games[] = {
  {"Play mini-gold.", VOICE_ACT, "Mini golf"}, {"By many goals.", VOICE_LIST, "Mini golf"},
  {"sonic", VOICE_ACT, "Sonic the Hedgehog (Europe)"},
  {"play sonic", VOICE_ACT, "Sonic the Hedgehog (Europe)"},
  {"start sonic", VOICE_ACT, "Sonic the Hedgehog (Europe)"},
  {"Place, nay.", VOICE_ACT, "Snake"}, {"start screen saver", VOICE_ACT, "Preview screensaver"},
  {"start record", VOICE_LIST, "Hard Quiz"},
};
static const char *const other_titles[][2] = {
  {"tennis", "Tennis: United Cup"}, {"tennis", "Summer Tennis"}, {"runner", "Emu Runner"},
  {"golf", "A Golf Club Somewhere"}, {"the tennis", "Tennis: United Cup"},
  {"the golf", "A Golf Club Somewhere"}, {"the runner", "The Runner Stumbles"},
};
static const struct full_page {
  const char *said;
  enum ui_place place;
} full_pages[] = {
  {"settings page", UI_PLACE_SETTINGS}, {"open up settings", UI_PLACE_SETTINGS},
  {"go into settings", UI_PLACE_SETTINGS}, {"guide screen", UI_PLACE_GUIDE},
  {"jump to guide", UI_PLACE_GUIDE}, {"bring up the guide", UI_PLACE_GUIDE},
  {"view recordings", UI_PLACE_RECORDINGS}, {"go to the recordings page", UI_PLACE_RECORDINGS},
};
static struct voice_names *names;

static void test_live_tv(void);
static void test_recording_that_plays(void);
static void test_games(void);
static void test_misheard_games(void);
static void test_games_that_are_not_there(void);
static void test_game_after_other_verbs(void);
static void test_game_and_ended_title(void);
static void test_game_and_same_title(void);
static void test_game_and_longer_title(void);
static void test_game_and_other_sources(void);
static void expect_game(const char *heard, const char *title);
static void test_two_own_games(void);
static void test_pages_said_in_full(void);
static void test_points_of_each_place(void);
static void test_menu_with_nothing_on(void);
static void test_picture_in_picture(void);
static void test_blocked_and_locked(void);
static void test_no_guide(void);
static void test_shows_that_ended(void);
static void test_numbers(void);
static void test_same_names(void);
static void test_record_rows(void);
static void test_mute_names(void);
static void test_sleep_minutes(void);
static void test_odd_texts(void);
static void test_order_only(void);
static void test_picture_rows(void);
static void test_every_setting_is_there(void);
static void test_no_misheard_forms(void);
static void test_every_action_has_an_undo(void);
static void test_keys(void);
static void test_orders_of_the_mailbox(void);
static void test_mailbox_without_names(void);
static void test_answer_that_nobody_took(void);
static void test_catalogue_that_fails(void);
static void test_same_lists_again(void);
static void test_thread(void);
static struct voice_situation live_tv(void);
static struct voice_answer ask(const char *heard, struct voice_situation situation);
static struct voice_names *prepared(const struct voice_catalogue_sources *sources);
static int row_of(const struct voice_answer *answer, const char *title);
static int place_of_action(struct voice_answer answer, enum voice_action action);
static void step(struct voice_rank_box *box);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  names = prepared(&everything);
  test_live_tv();
  test_recording_that_plays();
  test_games();
  test_misheard_games();
  test_games_that_are_not_there();
  test_game_after_other_verbs();
  test_game_and_ended_title();
  test_game_and_same_title();
  test_game_and_longer_title();
  test_game_and_other_sources();
  test_two_own_games();
  test_pages_said_in_full();
  test_points_of_each_place();
  test_menu_with_nothing_on();
  test_picture_in_picture();
  test_blocked_and_locked();
  test_no_guide();
  test_shows_that_ended();
  test_numbers();
  test_same_names();
  test_record_rows();
  test_mute_names();
  test_sleep_minutes();
  test_odd_texts();
  test_order_only();
  test_picture_rows();
  test_every_setting_is_there();
  test_no_misheard_forms();
  test_every_action_has_an_undo();
  test_keys();
  test_orders_of_the_mailbox();
  test_mailbox_without_names();
  test_answer_that_nobody_took();
  test_catalogue_that_fails();
  test_same_lists_again();
  test_thread();
  voice_names_free(names);
  if (failures) {
    printf("voice_rank_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("voice_rank_test: all passed\n");
  return 0;
}

static void test_live_tv(void) {
  for (int i = 0; i < COUNT(keeps_playing); i++) {
    expect(ask(keeps_playing[i], live_tv()).decision == VOICE_ACT, "live TV", keeps_playing[i]);
  }
  for (int i = 0; i < COUNT(leaves_playing); i++) {
    expect(ask(leaves_playing[i], live_tv()).decision == VOICE_ACT, "live TV", leaves_playing[i]);
  }
  for (int i = 0; i < COUNT(pages); i++) {
    const int same_as_a_show = !strcmp(pages[i], "help");
    const struct voice_answer answer = ask(pages[i], live_tv());
    expect(answer.decision == (same_as_a_show ? VOICE_LIST : VOICE_ACT), "live TV", pages[i]);
  }
  for (int i = 0; i < COUNT(asks_first); i++) {
    const struct voice_answer answer = ask(asks_first[i], live_tv());
    expect(answer.decision == VOICE_LIST, "asks first", asks_first[i]);
    expect(answer.rows[0].needs_ok, "asks first needs OK", asks_first[i]);
  }
}

static void test_recording_that_plays(void) {
  struct voice_situation playing = live_tv();
  playing.place_can_be_lost = 1;
  for (int i = 0; i < COUNT(keeps_playing); i++) {
    const struct voice_answer answer = ask(keeps_playing[i], playing);
    expect(answer.decision == VOICE_ACT && !answer.rows[0].needs_ok, "recording keeps",
      keeps_playing[i]);
  }
  for (int i = 0; i < COUNT(leaves_playing); i++) {
    const struct voice_answer answer = ask(leaves_playing[i], playing);
    expect(answer.decision == VOICE_LIST && answer.rows[0].needs_ok, "recording would stop",
      leaves_playing[i]);
  }
  for (int i = 0; i < COUNT(pages); i++) {
    const struct voice_answer answer = ask(pages[i], playing);
    expect(answer.decision == VOICE_LIST, "a page during a recording lists", pages[i]);
    expect(answer.rows[0].needs_ok, "a page during a recording needs OK", pages[i]);
  }
  for (int i = 0; i < names->entry_count; i++) {
    const struct voice_entry *entry = &names->entries[i];
    if (entry->kind != VOICE_KIND_PAGE && entry->kind != VOICE_KIND_SETTING) continue;
    const struct voice_answer answer = ask(entry->title, playing);
    const int page_acts = answer.decision == VOICE_ACT && answer.rows[0].kind != VOICE_KIND_ACTION;
    expect(!page_acts, "no page opens at once during a recording", entry->title);
  }
}

static void test_games(void) {
  struct voice_names *kept = names;
  struct voice_catalogue_sources no_tennis = everything;
  no_tennis.programme_count = COUNT(programmes) - 1;
  names = prepared(&no_tennis);
  for (int i = 0; i < COUNT(said_games); i++) {
    for (int verb = 0; verb < COUNT(game_verbs); verb++) {
      char heard[VOICE_INTENT_TEXT];
      snprintf(heard, sizeof heard, "%s%s", game_verbs[verb], said_games[i].name);
      expect_game(heard, said_games[i].title);
    }
  }
  voice_names_free(names);
  names = kept;
}

static void expect_game(const char *heard, const char *title) {
  const struct voice_situation menu = {.spot = VOICE_SPOT_MENU, .now = NOW};
  struct voice_situation two = live_tv();
  struct voice_situation playing = live_tv();
  struct voice_situation locked = live_tv();
  two.picture_in_picture = 1;
  playing.place_can_be_lost = 1;
  locked.settings_locked = 1;
  const struct voice_situation starts[] = {live_tv(), menu, locked};
  for (int i = 0; i < COUNT(starts); i++) {
    const struct voice_answer answer = ask(heard, starts[i]);
    expect(answer.decision == VOICE_ACT && !strcmp(answer.rows[0].title, title), "game starts",
      heard);
    expect(answer.rows[0].undo == VOICE_UNDO_LEAVE_GAME, "game has its undo", heard);
  }
  const struct voice_situation asks[] = {two, playing};
  for (int i = 0; i < COUNT(asks); i++) {
    const struct voice_answer answer = ask(heard, asks[i]);
    expect(answer.decision == VOICE_LIST && answer.rows[0].needs_ok &&
      !strcmp(answer.rows[0].title, title), "game asks first", heard);
  }
}

static void test_misheard_games(void) {
  for (int i = 0; i < COUNT(misheard_games); i++) {
    const struct voice_answer answer = ask(misheard_games[i].heard, live_tv());
    expect(answer.decision == misheard_games[i].decision &&
      !strcmp(answer.rows[0].title, misheard_games[i].title), "misheard game",
      misheard_games[i].heard);
  }
  expect(ask("play", live_tv()).rows[0].action == VOICE_ACTION_PLAY, "misheard game", "play");
}

static void test_games_that_are_not_there(void) {
  static const char *const absent[] = {
    "play tellis", "open tellis", "start tellis", "launch tellis", "tellis",
  };
  struct voice_names *kept = names;
  struct voice_catalogue_sources no_files = everything;
  no_files.game_file_count = 0;
  no_files.programme_count = COUNT(programmes) - 1;
  names = prepared(&no_files);
  for (int i = 0; i < COUNT(absent); i++) {
    const struct voice_answer answer = ask(absent[i], live_tv());
    expect(answer.decision != VOICE_ACT, "no other game starts", absent[i]);
  }
  voice_names_free(names);
  names = kept;
}

static void test_game_after_other_verbs(void) {
  static const char *const said[] = {
    "tennis", "the tennis", "golf", "the golf", "snake", "mini golf", "sonic the hedgehog",
  };
  static const struct voice_programme shows[] = {
    {"Australian Open", 2, NOW - 1, NOW + HOUR, 1}, {"Bluey", 2, NOW + 1, NOW + HOUR, 2},
  };
  struct voice_names *kept = names;
  struct voice_catalogue_sources sources = {.programmes = shows, .programme_count = COUNT(shows),
    .game_files = game_files, .game_file_count = COUNT(game_files)};
  for (int guide = 0; guide < 2; guide++) {
    sources.programme_count = guide ? COUNT(shows) : 0;
    names = prepared(&sources);
    for (int i = 0; i < COUNT(said); i++) {
      for (int verb = 0; verb < COUNT(other_verbs); verb++) {
        char heard[VOICE_INTENT_TEXT];
        snprintf(heard, sizeof heard, "%s%s", other_verbs[verb], said[i]);
        const struct voice_answer answer = ask(heard, live_tv());
        int games = 0;
        int asks = 1;
        for (int row = 0; row < answer.row_count; row++) {
          if (answer.rows[row].undo != VOICE_UNDO_LEAVE_GAME) continue;
          games++;
          asks &= answer.rows[row].needs_ok;
        }
        expect(answer.decision == VOICE_LIST && games && asks, "another verb lists", heard);
      }
      for (int verb = 0; verb < COUNT(game_verbs); verb++) {
        char heard[VOICE_INTENT_TEXT];
        snprintf(heard, sizeof heard, "%s%s", game_verbs[verb], said[i]);
        expect(ask(heard, live_tv()).decision == VOICE_ACT, "a game verb starts", heard);
      }
    }
    voice_names_free(names);
  }
  names = kept;
}

static void test_game_and_ended_title(void) {
  static const struct voice_programme ended = {"Tennis: United Cup", 2, NOW - HOUR, NOW - 1, 1};
  const struct voice_catalogue_sources sources = {.programmes = &ended, .programme_count = 1};
  struct voice_names *kept = names;
  names = prepared(&sources);
  expect(ask("tennis", live_tv()).decision == VOICE_ACT, "game and an ended show", "tennis");
  voice_names_free(names);
  names = kept;
}

static void test_game_and_same_title(void) {
  static const char *const lists[] = {"tennis", "open tennis", "show me tennis"};
  static const char *const starts[] = {"play tennis", "start tennis", "launch tennis"};
  for (int i = 0; i < COUNT(lists); i++) {
    const struct voice_answer answer = ask(lists[i], live_tv());
    expect(answer.decision == VOICE_LIST && !strcmp(answer.rows[0].title, "Tennis") &&
      !strcmp(answer.rows[1].title, "Tennis"), "game and a show", lists[i]);
  }
  for (int i = 0; i < COUNT(starts); i++) {
    const struct voice_answer answer = ask(starts[i], live_tv());
    expect(answer.decision == VOICE_ACT && answer.rows[0].undo == VOICE_UNDO_LEAVE_GAME,
      "game and a show", starts[i]);
  }
}

static void test_game_and_longer_title(void) {
  struct voice_names *kept = names;
  for (int i = 0; i < COUNT(other_titles); i++) {
    const struct voice_programme one = {other_titles[i][1], 2, NOW + 1, NOW + HOUR, 1};
    const struct voice_catalogue_sources sources = {.programmes = &one, .programme_count = 1};
    names = prepared(&sources);
    for (int verb = 0; verb < COUNT(game_verbs); verb++) {
      char heard[VOICE_INTENT_TEXT];
      snprintf(heard, sizeof heard, "%s%s", game_verbs[verb], other_titles[i][0]);
      const struct voice_answer answer = ask(heard, live_tv());
      expect(answer.decision == (game_verbs[verb][0] ? VOICE_ACT : VOICE_LIST) &&
        answer.rows[0].undo == VOICE_UNDO_LEAVE_GAME, other_titles[i][1], heard);
    }
    expect(ask("mini golf", live_tv()).decision == VOICE_ACT, other_titles[i][1], "mini golf");
    voice_names_free(names);
  }
  names = kept;
}

static void test_game_and_other_sources(void) {
  static const char *const racer[] = {"Racer"};
  static const struct voice_station station = {5, "Racer", 0, 0, 0};
  const struct voice_catalogue_sources sources[] = {
    {.stations = &station, .station_count = 1}, {.recordings = racer, .recording_count = 1},
    {.scheduled = racer, .scheduled_count = 1}, {.game_files = racer, .game_file_count = 1},
  };
  struct voice_names *kept = names;
  for (int i = 0; i < COUNT(sources); i++) {
    names = prepared(&sources[i]);
    const struct voice_answer answer = ask("racer", live_tv());
    expect(answer.decision == VOICE_LIST && answer.rows[0].score == answer.rows[1].score,
      "game and the same name", i ? "a title" : "a channel");
    voice_names_free(names);
  }
  names = kept;
}

static void test_two_own_games(void) {
  const struct voice_answer two = ask("play streets", live_tv());
  expect(two.decision == VOICE_LIST, "own games", "two that fit the same");
  expect(ask("play streets of rage", live_tv()).decision == VOICE_ACT, "own games", "one of them");
}

static void test_pages_said_in_full(void) {
  for (int i = 0; i < COUNT(full_pages); i++) {
    const struct voice_answer answer = ask(full_pages[i].said, live_tv());
    expect(answer.decision == VOICE_ACT && answer.rows[0].place == full_pages[i].place,
      "page said in full", full_pages[i].said);
  }
}

static void test_points_of_each_place(void) {
  struct voice_situation place = live_tv();
  expect(ask("bluey", place).rows[0].kind == VOICE_KIND_PROGRAMME, "points", "a show on live TV");
  place.spot = VOICE_SPOT_RECORDINGS;
  expect(ask("bluey", place).rows[0].kind == VOICE_KIND_RECORDING, "points",
    "a recording in Recordings");
  expect(ask("read the sound", live_tv()).rows[0].action == VOICE_ACTION_MUTE, "points",
    "an action on live TV");
  place.spot = VOICE_SPOT_SETTINGS;
  expect(ask("read the sound", place).rows[0].place == UI_PLACE_SOUND, "points",
    "a setting in Settings");
  struct voice_situation lost = live_tv();
  lost.place_can_be_lost = 1;
  expect(place_of_action(ask("bullet", live_tv()), VOICE_ACTION_PLAY) > 0, "points",
    "play is not first on live TV");
  expect(!place_of_action(ask("bullet", lost), VOICE_ACTION_PLAY), "points",
    "play moves up while a recording plays");
}

static void test_menu_with_nothing_on(void) {
  struct voice_situation menu = {.spot = VOICE_SPOT_MENU, .now = NOW};
  static const char *const refused[] = {"pause", "play", "stop"};
  for (int i = 0; i < COUNT(refused); i++) {
    const struct voice_answer answer = ask(refused[i], menu);
    expect(answer.decision == VOICE_NOT_NOW && answer.row_count == 1, "menu", refused[i]);
  }
  expect(ask("mute", menu).decision == VOICE_ACT, "menu", "mute acts");
  struct voice_situation two = live_tv();
  two.picture_in_picture = 1;
  static const char *const near_pause[] = {"pause the TV", "pause pause"};
  for (int i = 0; i < COUNT(near_pause); i++) {
    expect(ask(near_pause[i], menu).decision == VOICE_LIST, "menu", near_pause[i]);
    expect(ask(near_pause[i], two).decision == VOICE_LIST, "two pictures", near_pause[i]);
  }
  const struct voice_answer record = ask("record", menu);
  expect(record.decision == VOICE_LIST, "menu", "record lists");
  for (int i = 0; i < record.row_count; i++) {
    expect(record.rows[i].action != VOICE_ACTION_RECORD, "menu", "no row for a programme on now");
  }
  expect(row_of(&record, "Recordings") >= 0, "menu", "record shows Recordings");
  const struct voice_answer close = ask("playing", menu);
  for (int i = 0; i < close.row_count; i++) {
    const int refused_row = close.decision == VOICE_LIST &&
      (close.rows[i].action == VOICE_ACTION_PLAY || close.rows[i].action == VOICE_ACTION_PAUSE);
    expect(!refused_row, "menu", "no row that can't happen");
  }
}

static void test_picture_in_picture(void) {
  struct voice_situation two = live_tv();
  two.picture_in_picture = 1;
  expect(ask("ABC", two).decision == VOICE_ACT, "two pictures", "a channel acts");
  expect(ask("triple j", two).decision == VOICE_LIST, "two pictures", "radio lists");
  expect(ask("harbour webcam", two).decision == VOICE_LIST, "two pictures", "own stream lists");
  expect(ask("pause", two).decision == VOICE_NOT_NOW, "two pictures", "pause");
  expect(ask("triple j", live_tv()).decision == VOICE_ACT, "one picture", "radio acts");
}

static void test_blocked_and_locked(void) {
  const struct voice_answer blocked = ask("nine go", live_tv());
  expect(blocked.decision == VOICE_LIST && blocked.rows[0].needs_ok, "blocked", "lists");
  expect(!strcmp(blocked.rows[0].title, "9Go! Sydney"), "blocked", "the name shows");
  const struct voice_answer copy = ask("ABC news", live_tv());
  expect(copy.decision == VOICE_LIST && copy.rows[0].needs_ok, "blocked", "one blocked copy");
  expect(ask("channel 93", live_tv()).decision == VOICE_LIST, "blocked", "the number lists");
  struct voice_situation locked = live_tv();
  locked.settings_locked = 1;
  const struct voice_answer page = ask("wi-fi", locked);
  expect(page.decision == VOICE_LIST && page.rows[0].needs_ok, "PIN on Settings", "wi-fi");
  expect(ask("guide", locked).decision == VOICE_ACT, "PIN on Settings", "the guide opens");
}

static void test_no_guide(void) {
  struct voice_names *kept = names;
  names = prepared(&no_guide);
  struct voice_situation waiting = live_tv();
  waiting.on_now[0] = 0;
  const struct voice_answer record = ask("record", waiting);
  expect(record.decision == VOICE_NOT_NOW && record.rows[0].action == VOICE_ACTION_RECORD,
    "no guide", "record is refused");
  expect(ask("guide", waiting).decision == VOICE_ACT, "no guide", "pages");
  expect(ask("ABC", waiting).decision == VOICE_ACT, "no guide", "channels");
  expect(ask("mute", waiting).decision == VOICE_ACT, "no guide", "actions");
  const struct voice_answer recording = ask("gruen", waiting);
  expect(recording.decision == VOICE_LIST && recording.rows[0].kind == VOICE_KIND_RECORDING,
    "no guide", "recordings");
  voice_names_free(names);
  names = kept;
}

static void test_shows_that_ended(void) {
  const struct voice_answer ended = ask("yesterday's news", live_tv());
  expect(row_of(&ended, "Yesterday's News") < 0, "ended show", "no row");
  const struct voice_answer running = ask("remind me about hard quiz", live_tv());
  expect(row_of(&running, "Hard Quiz") < 0, "remind", "no row for a show that has started");
  const struct voice_answer later = ask("remind me about bluey", live_tv());
  expect(later.rows[0].does == VOICE_ROW_REMINDS, "remind", "the next showing");
  struct voice_situation last = live_tv();
  last.now = NOW + 7 * HOUR;
  const struct voice_answer over = ask("hard quiz", last);
  for (int i = 0; i < over.row_count; i++) {
    expect(over.rows[i].kind != VOICE_KIND_PROGRAMME, "old guide", "no programme");
  }
}

static void test_numbers(void) {
  const struct voice_answer missing = ask("channel 501", live_tv());
  expect(missing.decision == VOICE_NO_CHANNEL && missing.channel_number == 501, "number",
    "channel 501");
  expect(ask("Five hundred and one.", live_tv()).decision == VOICE_NO_CHANNEL, "number",
    "501 alone");
  const struct voice_answer second = ask("channel twenty", live_tv());
  expect(second.decision == VOICE_ACT && second.rows[0].channel_number == 20, "number",
    "the HD copy has its own number");
  const struct voice_answer named = ask("ABC", live_tv());
  expect(named.rows[0].channel_number == 2, "number", "the first of two copies");
  const struct voice_answer nine = ask("channel nine", live_tv());
  expect(nine.rows[0].channel_number == 91, "number", "a name that is a number");
  const struct voice_answer year = ask("nineteen twenty three", live_tv());
  expect(year.decision == VOICE_LIST && !strcmp(year.rows[0].title, "1923"), "number",
    "a title that is a number");
}

static void test_same_names(void) {
  const struct voice_answer help = ask("help", live_tv());
  expect(help.decision == VOICE_LIST && help.rows[0].score == help.rows[1].score, "same name",
    "a page and a show");
  const struct voice_answer block = ask("the block", live_tv());
  int shows = 0;
  for (int i = 0; i < block.row_count; i++) {
    shows += block.rows[i].kind == VOICE_KIND_PROGRAMME && strstr(block.rows[i].title, "Block");
  }
  expect(shows == 1, "same name", "one row for a show with and without The");
  const struct voice_answer recordings_page = ask("recordings", live_tv());
  expect(recordings_page.decision == VOICE_ACT && !recordings_page.rows[0].path[0], "same name",
    "Recordings in the menu before Recordings in Settings");
  const struct voice_answer kids = ask("kids recordings", live_tv());
  expect(!strcmp(kids.rows[0].title, "Recordings") && strstr(kids.rows[0].path, "Kids"),
    "same name", "the page above names the other one");
}

static void test_record_rows(void) {
  const struct voice_answer now = ask("record", live_tv());
  expect(now.rows[0].does == VOICE_ROW_RECORDS && !strcmp(now.rows[0].title, "Hard Quiz"),
    "record", "the programme on now");
  expect(now.rows[1].does == VOICE_ROW_RECORDS_SERIES, "record", "then its series");
  const struct voice_answer one = ask("record bluey", live_tv());
  expect(one.rows[0].does == VOICE_ROW_RECORDS && !strcmp(one.rows[0].title, "Bluey"), "record",
    "a title");
  const struct voice_answer series = ask("record the series bluey", live_tv());
  expect(series.rows[0].does == VOICE_ROW_RECORDS_SERIES, "record", "the series first");
  for (int i = 0; i < one.row_count; i++) {
    const int other = one.rows[i].kind != VOICE_KIND_PROGRAMME &&
      one.rows[i].action != VOICE_ACTION_RECORD;
    expect(!other || one.rows[i].does == VOICE_ROW_OPENS, "record", "only programmes record");
  }
}

static void test_mute_names(void) {
  const struct voice_answer mute = ask("Mute.", live_tv());
  const struct voice_answer unmute = ask("Unmute.", live_tv());
  const struct voice_answer misheard = ask("A mute.", live_tv());
  expect(mute.rows[0].action == VOICE_ACTION_MUTE && mute.rows[0].mute_name == VOICE_SAID_MUTE,
    "mute", "mute");
  expect(unmute.rows[0].action == VOICE_ACTION_MUTE &&
    unmute.rows[0].mute_name == VOICE_SAID_UNMUTE, "mute", "unmute");
  expect(misheard.decision == VOICE_ACT && misheard.rows[0].mute_name == VOICE_SAID_EITHER,
    "mute", "a mute is between the two names");
  expect(mute.rows[0].key == unmute.rows[0].key, "mute", "one entry");
  const struct voice_answer up = ask("Mute up.", live_tv());
  expect(up.decision == VOICE_LIST && up.rows[0].action == VOICE_ACTION_MUTE, "mute", "mute up");
  const struct voice_answer heard = ask("Mut.", live_tv());
  expect(heard.decision == VOICE_LIST, "mute", "Mut lists");
}

static void test_sleep_minutes(void) {
  expect(ask("sleep in 30 minutes", live_tv()).rows[0].minutes == 30, "sleep", "30");
  expect(ask("sleep in an hour", live_tv()).rows[0].minutes == 60, "sleep", "an hour");
  expect(ask("sleep timer", live_tv()).rows[0].minutes == VOICE_SLEEP_CHOOSE, "sleep", "choose");
  expect(ask("cancel the sleep timer", live_tv()).rows[0].minutes == 0, "sleep", "off");
}

static void test_odd_texts(void) {
  static const char *const nothing[] = {"", "...", "   ", "?", "\xc3\xa9\xc3\xa9"};
  for (int i = 0; i < COUNT(nothing); i++) {
    expect(ask(nothing[i], live_tv()).decision == VOICE_NO_MATCH, "odd text", nothing[i]);
  }
  const struct voice_answer weak = ask("Too bad.", live_tv());
  expect(weak.decision == VOICE_NO_MATCH && !weak.row_count, "weak text", "its best row has 64");
  char longest[5000];
  memset(longest, 'a', sizeof longest);
  longest[sizeof longest - 1] = 0;
  ask(longest, live_tv());
  for (size_t i = 3; i < sizeof longest - 1; i += 4) longest[i] = ' ';
  ask(longest, live_tv());
  ask("99999999999999999999999999", live_tv());
  ask("a the of and", live_tv());
}

static void test_order_only(void) {
  struct voice_situation used = live_tv();
  const struct voice_answer plain = ask("volume", used);
  expect(plain.rows[0].action == VOICE_ACTION_VOLUME_UP, "use", "Volume up first");
  used.use[used.use_count++] = (struct voice_use){plain.rows[1].key, 255};
  const struct voice_answer moved = ask("volume", used);
  expect(moved.rows[0].action == VOICE_ACTION_VOLUME_DOWN, "use", "the one that is used more");
  expect(moved.decision == VOICE_LIST && moved.row_count == plain.row_count, "use",
    "the same rows");
  expect(moved.rows[0].score == plain.rows[1].score, "use", "the same score");
  struct voice_situation guide = live_tv();
  guide.spot = VOICE_SPOT_GUIDE;
  expect(ask("help", live_tv()).rows[0].kind == VOICE_KIND_PAGE, "place", "the page on live TV");
  expect(ask("help", guide).rows[0].kind == VOICE_KIND_PROGRAMME, "place", "the show in the guide");
}

static void test_picture_rows(void) {
  const struct voice_answer volume = ask("volume", live_tv());
  expect(volume.rows[0].action == VOICE_ACTION_VOLUME_UP &&
    volume.rows[1].action == VOICE_ACTION_VOLUME_DOWN &&
    volume.rows[2].action == VOICE_ACTION_MUTE, "picture", "volume");
  const struct voice_answer up = ask("mute up", live_tv());
  expect(up.rows[0].action == VOICE_ACTION_MUTE && up.rows[1].action == VOICE_ACTION_VOLUME_UP,
    "picture", "mute up");
  expect(row_of(&up, "Channel up") >= 0, "picture", "mute up has Channel up");
  const struct voice_answer record = ask("record", live_tv());
  static const char *const wanted[] = {
    "Recordings", "Scheduled", "Extra recording time", "Make room for new recordings",
  };
  for (int i = 0; i < COUNT(wanted); i++) {
    expect(row_of(&record, wanted[i]) >= 0, "picture: record", wanted[i]);
  }
  const struct voice_answer dark = ask("dark", live_tv());
  expect(!strcmp(dark.rows[0].title, "Darkness Falls"), "picture", "dark");
  expect(ask("ABC", live_tv()).decision == VOICE_ACT, "picture", "ABC");
}

static void test_every_setting_is_there(void) {
  struct ui_settings_row_name row;
  int rows = 0;
  int no_place = 0;
  for (; ui_settings_row_name(rows, &row); rows++) {
    const struct voice_entry *found = NULL;
    for (int i = 0; i < names->entry_count && !found; i++) {
      const struct voice_entry *entry = &names->entries[i];
      const int same = entry->kind == VOICE_KIND_SETTING && !strcmp(entry->title, row.title) &&
        !strcmp(entry->path, row.path);
      if (same) found = entry;
    }
    expect(found != NULL, "settings row is missing", row.title);
    if (!found) continue;
    no_place += found->place == UI_PLACE_NONE;
    const struct voice_answer answer = ask(row.title, live_tv());
    int shown = 0;
    for (int i = 0; i < answer.row_count; i++) shown |= answer.rows[i].key == found->key;
    expect(shown, "settings row is not in the list for its own title", row.title);
    if (found->place == UI_PLACE_NONE) {
      expect(found->undo == VOICE_UNDO_ASKS_FIRST, "a row with no place needs OK", row.title);
    }
  }
  expect(rows >= 90, "settings", "the table has its rows");
  for (int place = UI_PLACE_NONE + 1; place < UI_PLACE_COUNT; place++) {
    const char *title;
    const char *path;
    int known = 0;
    ui_place_name((enum ui_place)place, &title, &path);
    for (int i = 0; i < names->entry_count; i++) known |= (int)names->entries[i].place == place;
    expect(known || !title[0], "place is missing", title);
  }
  printf("settings: %d rows, %d have no place yet\n", rows, no_place);
}

static void test_no_misheard_forms(void) {
  static const char *const misheard[] = {"records", "statues", "selling", "hell", "favoured",
    "title style", "so title style", "guys", "stages", "we fee", "this space", "mut", "a mute",
    "mute up", "mute app", "recall this"};
  for (int i = 0; i < COUNT(misheard); i++) {
    for (int n = 0; n < names->name_count; n++) {
      const int is_name = !strcmp(names->names[n].letters.key, misheard[i]);
      expect(!is_name, "a misheard form is a name", misheard[i]);
    }
  }
}

static void test_every_action_has_an_undo(void) {
  int actions = 0;
  for (int i = 0; i < names->entry_count; i++) {
    const struct voice_entry *entry = &names->entries[i];
    actions += entry->kind == VOICE_KIND_ACTION;
    expect(entry->undo != VOICE_UNDO_MISSING, "no undo and no reason", entry->title);
    const int title = entry->kind >= VOICE_KIND_PROGRAMME;
    const enum voice_undo wanted = entry->kind == VOICE_KIND_GAME_FILE ? VOICE_UNDO_LEAVE_GAME
      : VOICE_UNDO_ASKS_FIRST;
    expect(!title || entry->undo == wanted, "a title acts", entry->title);
  }
  expect(actions == VOICE_ACTION_COUNT - 1, "actions", "each action has one entry");
}

static void test_keys(void) {
  for (int i = 0; i < names->entry_count; i++) {
    for (int j = i + 1; j < names->entry_count; j++) {
      expect(names->entries[i].key != names->entries[j].key, "two entries with one key",
        names->entries[i].title);
    }
  }
  struct voice_names *again = prepared(&no_guide);
  for (int i = 0; i < again->entry_count; i++) {
    if (again->entries[i].kind != VOICE_KIND_ACTION) continue;
    expect(again->entries[i].key == names->entries[i].key, "key after a guide update",
      again->entries[i].title);
  }
  voice_names_free(again);
}

static void test_orders_of_the_mailbox(void) {
  const struct voice_situation live = live_tv();
  for (int interruption = 0; interruption < 4; interruption++) {
    for (int when = 0; when < 3; when++) {
      struct voice_rank_box box = {0};
      static struct voice_rank_work work;
      struct voice_answer answer = {0};
      voice_rank_box_offer(&box, &no_guide);
      step(&box);
      voice_rank_box_ask(&box, "mute", &live);
      for (int moment = 0; moment < 3; moment++) {
        if (moment == when) {
          if (interruption == 1) voice_rank_box_ask(&box, "guide", &live);
          if (interruption == 2) voice_rank_box_forget(&box);
          if (interruption == 3) voice_rank_box_offer(&box, &everything);
        }
        const int forgotten = interruption == 2 && when == 0;
        if (moment == 0) {
          expect(voice_rank_box_next(&box, &work) == !forgotten, "mailbox", "has work");
        }
        if (moment == 1) voice_rank_box_work(&box, &work);
        if (moment == 1) voice_rank_box_done(&box, &work);
      }
      step(&box);
      step(&box);
      const int taken = voice_rank_box_take(&box, &answer);
      expect(taken == (interruption != 2), "mailbox", "an answer, unless the question is gone");
      const int newest = interruption == 1
        ? answer.rows[0].place == UI_PLACE_GUIDE
        : answer.rows[0].action == VOICE_ACTION_MUTE;
      expect(!taken || newest, "mailbox", "the answer of the newest question");
      expect(!voice_rank_box_take(&box, &answer), "mailbox", "one answer for one question");
      if (interruption == 3) {
        voice_rank_box_ask(&box, "hard quiz", &live);
        step(&box);
        voice_rank_box_take(&box, &answer);
        expect(row_of(&answer, "Hard Quiz") == 0, "mailbox", "the new catalogue serves");
      }
      voice_names_free(box.offered);
      voice_names_free(box.ready);
    }
  }
}

static void test_mailbox_without_names(void) {
  const struct voice_situation live = live_tv();
  struct voice_rank_box box = {0};
  struct voice_answer answer;
  voice_rank_box_ask(&box, "mute", &live);
  step(&box);
  expect(voice_rank_box_take(&box, &answer) && answer.decision == VOICE_NO_MATCH, "mailbox",
    "no catalogue gives no match");
  voice_rank_box_ask(&box, "mute", &live);
  voice_rank_box_offer(&box, &no_guide);
  step(&box);
  expect(!voice_rank_box_take(&box, &answer), "mailbox", "the question waits for the catalogue");
  step(&box);
  expect(voice_rank_box_take(&box, &answer) && answer.decision == VOICE_ACT, "mailbox",
    "then it has its answer");
  voice_rank_box_offer(&box, &no_guide);
  voice_rank_box_offer(&box, &everything);
  step(&box);
  voice_rank_box_ask(&box, "hard quiz", &live);
  step(&box);
  voice_rank_box_take(&box, &answer);
  expect(row_of(&answer, "Hard Quiz") == 0, "mailbox", "the newest of two catalogues");
  voice_rank_box_offer(&box, &no_guide);
  voice_rank_box_ask(&box, "hard quiz", &live);
  step(&box);
  expect(voice_rank_box_take(&box, &answer) && row_of(&answer, "Hard Quiz") == 0, "mailbox",
    "the old catalogue answers before the new one is prepared");
  step(&box);
  voice_rank_box_ask(&box, "hard quiz", &live);
  step(&box);
  voice_rank_box_take(&box, &answer);
  expect(row_of(&answer, "Hard Quiz") != 0, "mailbox", "then the new one serves");
  voice_names_free(box.ready);
}

static void test_answer_that_nobody_took(void) {
  const struct voice_situation live = live_tv();
  struct voice_rank_box box = {0};
  struct voice_answer answer;
  voice_rank_box_offer(&box, &no_guide);
  step(&box);
  voice_rank_box_ask(&box, "mute", &live);
  step(&box);
  voice_rank_box_ask(&box, "guide", &live);
  expect(!voice_rank_box_take(&box, &answer), "mailbox", "the old answer goes at a new press");
  step(&box);
  expect(voice_rank_box_take(&box, &answer) && answer.rows[0].place == UI_PLACE_GUIDE, "mailbox",
    "then the new one comes");
  voice_rank_box_ask(&box, "mute", &live);
  step(&box);
  voice_rank_box_forget(&box);
  expect(!voice_rank_box_take(&box, &answer), "mailbox", "the old answer goes at another key");
  voice_names_free(box.ready);
}

static void test_catalogue_that_fails(void) {
  const struct voice_situation live = live_tv();
  struct voice_rank_box box = {0};
  struct voice_answer answer;
  voice_rank_box_offer(&box, &no_guide);
  step(&box);
  voice_rank_box_offer(&box, &everything);
  box.offered->failed = 1;
  step(&box);
  voice_rank_box_ask(&box, "mute", &live);
  step(&box);
  expect(voice_rank_box_take(&box, &answer) && answer.decision == VOICE_ACT, "mailbox",
    "the old catalogue stays when the new one fails");
  voice_rank_box_offer(&box, &everything);
  expect(box.offered != NULL, "mailbox", "the lists that failed are taken again");
  step(&box);
  voice_names_free(box.ready);
}

static void test_same_lists_again(void) {
  const struct voice_situation live = live_tv();
  struct voice_rank_box box = {0};
  struct voice_answer answer;
  struct voice_catalogue_sources changed = everything;
  struct voice_station blocked[COUNT(stations)];
  char line[1000];
  voice_rank_box_offer(&box, &everything);
  step(&box);
  voice_rank_box_offer(&box, &everything);
  expect(!box.offered, "same lists", "nothing is copied");
  changed.recording_count--;
  voice_rank_box_offer(&box, &changed);
  expect(box.offered != NULL, "same lists", "a recording that is gone");
  step(&box);
  memcpy(blocked, stations, sizeof blocked);
  for (int i = 0; i < COUNT(blocked); i++) blocked[i].blocked = 1;
  changed.stations = blocked;
  voice_rank_box_offer(&box, &changed);
  expect(box.offered != NULL, "same lists", "a channel that is blocked now");
  step(&box);
  voice_rank_box_ask(&box, "ABC", &live);
  step(&box);
  voice_rank_box_take(&box, &answer);
  expect(answer.rows[0].needs_ok, "same lists", "the blocked channel needs OK");
  expect(answer.times.prepare_us > 0 && answer.times.text_us > 0, "times", "are measured");
  voice_answer_line("ABC", &answer, line, sizeof line);
  expect(strstr(line, "WOULD=list COPY_US=") && strstr(line, " PREPARE_US=") &&
    strstr(line, " TEXT_US=") && strstr(line, "ROWS=ABC TV 100; "), "log line", line);
  voice_names_free(box.ready);
}

static void test_thread(void) {
  const struct voice_situation live = live_tv();
  const struct timespec pause = {0, 1000000};
  struct voice_answer answer;
  expect(voice_rank_ask("mute", &live) < 0, "thread", "no question without a thread");
  expect(!voice_rank_start() && !voice_rank_start(), "thread", "starts once");
  expect(!voice_rank_offer(&everything), "thread", "takes a catalogue");
  for (int round = 0; round < 20; round++) {
    expect(!voice_rank_ask(round % 2 ? "guide" : "mute", &live), "thread", "takes a question");
    int taken = 0;
    for (int i = 0; i < 20000 && !taken; i++) {
      taken = voice_rank_take(&answer);
      if (!taken) nanosleep(&pause, NULL);
    }
    expect(taken && answer.decision == VOICE_ACT, "thread", "answers each question");
    const int right = round % 2
      ? answer.rows[0].place == UI_PLACE_GUIDE
      : answer.rows[0].action == VOICE_ACTION_MUTE;
    expect(right, "thread", "the answer fits the question");
  }
}

static struct voice_situation live_tv(void) {
  return (struct voice_situation){.spot = VOICE_SPOT_LIVE_TV, .playing = 1, .now = NOW,
    .on_now = "Hard Quiz"};
}

static struct voice_answer ask(const char *heard, struct voice_situation situation) {
  struct voice_answer answer;
  voice_rank(heard, names, &situation, &answer);
  return answer;
}

static struct voice_names *prepared(const struct voice_catalogue_sources *sources) {
  struct voice_names *fresh = voice_names_collect(sources);
  if (fresh && !voice_names_prepare(fresh)) return fresh;
  printf("voice_rank_test: no catalogue\n");
  exit(1);
}

static int row_of(const struct voice_answer *answer, const char *title) {
  for (int i = 0; i < answer->row_count; i++) {
    if (!strcmp(answer->rows[i].title, title)) return i;
  }
  return -1;
}

static int place_of_action(struct voice_answer answer, enum voice_action action) {
  for (int i = 0; i < answer.row_count; i++) if (answer.rows[i].action == action) return i;
  return -1;
}

static void step(struct voice_rank_box *box) {
  static struct voice_rank_work work;
  if (!voice_rank_box_next(box, &work)) return;
  voice_rank_box_work(box, &work);
  voice_rank_box_done(box, &work);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

#include "voice_results.h"
#include "voice_use.h"

#define ACT_HOUR 3600
#define ACT_CHANNELS 7

enum { ACT_ABC, ACT_SEVEN, ACT_TEN, ACT_KIDS, ACT_BLOCKED, ACT_HIDDEN, ACT_RADIO };

static struct ui_channel act_channels[ACT_CHANNELS];
static struct ui_recording act_recordings[3];
static struct ui_guide act_guide;
static struct ui_guide_event act_events[16];
static const char act_text[] = "\0Hard Quiz\0MasterChef Australia\0Bluey\0The Blues Brothers\0"
  "Seven News\0Austin";
static struct voice_sources act_sources;
static int act_recorded;
static int act_recorded_series;
static int act_reminders;
static int act_sleep = -1;
static int act_standbys;
static int act_standing_by;

static uint32_t act_title(const char *title) {
  for (uint32_t at = 1; at < sizeof act_text; at += (uint32_t)strlen(act_text + at) + 1) {
    if (!strcmp(act_text + at, title)) return at;
  }
  return 0;
}

static void act_add_event(int channel, const char *title, int from, int to, unsigned flags) {
  const int64_t now = (int64_t)time(NULL);
  const int i = act_guide.event_count++;
  act_events[i] = (struct ui_guide_event){.start = now + from, .stop = now + to,
    .id = (uint32_t)(900 + i), .title = act_title(title), .channel = (uint16_t)channel,
    .flags = (uint16_t)flags};
  if (!act_guide.channels[channel].event_count++) act_guide.channels[channel].first_event = i;
}

static void act_fill_channel(int i, int number, const char *name, const char *now, int rating) {
  struct ui_channel *channel = &act_channels[i];
  *channel = (struct ui_channel){.number = number, .now_start = time(NULL) - ACT_HOUR,
    .now_stop = time(NULL) + ACT_HOUR, .now_rating = rating, .subtitles_offered = 1};
  snprintf(channel->name, sizeof channel->name, "%s", name);
  snprintf(channel->now, sizeof channel->now, "%s", now);
  snprintf(channel->uuid, sizeof channel->uuid, "%032d", number);
  act_guide.channels[i].number = number;
  snprintf(act_guide.channels[i].name, sizeof act_guide.channels[i].name, "%s", name);
}

static void act_show_lists(void) {
  ui_set_channels(act_channels, ACT_CHANNELS);
  ui_set_recordings(act_recordings, act_sources.recording_count);
  voice_actions_lists_changed();
}

static void act_set_subtitles(int enabled) {
  box_subtitles = enabled;
}

static void act_record(enum ui_guide_action action, uint32_t event_id) {
  act_recorded = (int)event_id;
  act_recorded_series = action == UI_GUIDE_RECORD_SERIES;
}

static void act_set_sleep(int minutes) {
  act_sleep = minutes;
}

static void act_add_reminder(const struct ui_reminder *reminder) {
  (void)reminder;
  act_reminders++;
}

static void act_enter_standby(void) {
  act_standbys++;
  act_standing_by = 1;
  ui_leave_for_standby();
}

static void act_prepare(const char *directory) {
  act_guide = (struct ui_guide){.live = 1, .channel_count = ACT_CHANNELS, .events = act_events,
    .text = (char *)act_text, .text_size = sizeof act_text};
  act_fill_channel(ACT_ABC, 2, "ABC TV", "Hard Quiz", 0);
  act_fill_channel(ACT_SEVEN, 7, "Seven", "Seven News", 0);
  act_fill_channel(ACT_TEN, 10, "10 HD", "MasterChef Australia", 0);
  act_fill_channel(ACT_KIDS, 22, "ABC Kids", "Bluey", 0);
  act_fill_channel(ACT_BLOCKED, 31, "9Life", "Austin", 0);
  act_fill_channel(ACT_HIDDEN, 77, "Racing", "", 0);
  act_fill_channel(ACT_RADIO, 200, "Double J", "", 0);
  act_channels[ACT_BLOCKED].blocked = 1;
  act_channels[ACT_HIDDEN].hidden = 1;
  act_channels[ACT_RADIO].radio = 1;
  act_add_event(ACT_ABC, "Hard Quiz", -ACT_HOUR, ACT_HOUR, 0);
  act_add_event(ACT_SEVEN, "Seven News", -ACT_HOUR, ACT_HOUR, 0);
  act_add_event(ACT_TEN, "MasterChef Australia", -ACT_HOUR, ACT_HOUR, 0);
  act_add_event(ACT_TEN, "The Blues Brothers", ACT_HOUR, 3 * ACT_HOUR, UI_GUIDE_ONE_OFF);
  act_add_event(ACT_KIDS, "Bluey", 5 * ACT_HOUR, 6 * ACT_HOUR, 0);
  act_add_event(ACT_BLOCKED, "Austin", -ACT_HOUR, ACT_HOUR, 0);
  for (int i = 0; i < 3; i++) {
    act_recordings[i] = (struct ui_recording){.start_time = time(NULL) - 24 * ACT_HOUR,
      .duration_seconds = 1500};
    snprintf(act_recordings[i].title, sizeof act_recordings[i].title, "%s",
      i < 2 ? "Bluey" : "Deep Blue Sea");
    snprintf(act_recordings[i].uuid, sizeof act_recordings[i].uuid, "act%d", i);
  }
  act_sources = (struct voice_sources){.channels = act_channels, .channel_count = ACT_CHANNELS,
    .guide = &act_guide, .recordings = act_recordings, .recording_count = 3};
  static char use_path[300];
  snprintf(use_path, sizeof use_path, "%s/voice-use.txt", directory);
  remove(use_path);
  voice_actions_start(&(struct voice_action_handlers){act_set_subtitles, act_record,
    act_set_sleep, act_add_reminder, act_enter_standby}, use_path);
  ui_set_guide(&act_guide);
  ui_set_games_menu(1);
  act_show_lists();
}

static void act_turn(void) {
  voice_actions_apply(&act_sources, act_standing_by);
  run_for(50);
}

static void act_press(enum ui_key key) {
  ui_handle_key(key);
  act_turn();
}

static void act_event(enum voice_event_kind kind, const char *words) {
  heard_event = (struct voice_event){.kind = kind};
  snprintf(heard_event.text, sizeof heard_event.text, "%s", words);
  heard_waits = 1;
  act_turn();
}

static void act_say(const char *words) {
  act_event(VOICE_EVENT_LISTENING, "");
  act_event(VOICE_EVENT_WORKING, "");
  act_event(VOICE_EVENT_TEXT, words);
  act_turn();
}

static void act_expect(int passed, const char *state, const char *words, const char *what) {
  char check[200];
  snprintf(check, sizeof check, "voice acts: %s, \"%s\": %s", state, words, what);
  expect(passed, check);
}

static int undo_shown(const char *done) {
  return ui_voice_undo_showing() && words_shown(done) && words_shown("Undo");
}

static void act_clear(void) {
  act_standing_by = 0;
  ui_voice_hide();
  if (ui_game_playing()) ui_game_quit();
  ui_pin_cancel();
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1});
  box_volume_answer = TV_VOLUME_NOT_REFUSED;
  act_turn();
}

static void act_on_live_tv(void) {
  act_clear();
  live_info_tune(2);
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1});
}

static void act_in_menu_over_tv(void) {
  act_on_live_tv();
  act_press(UI_KEY_MENU);
}

static void act_on_recording(void) {
  act_clear();
  ui_watch_recording(2, UI_RECORDING_PLAY);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(6000);
}

static void act_on_paused_tv(void) {
  act_on_live_tv();
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .shifted = 1, .paused = 1,
    .behind_seconds = 60});
}

static void act_beside_picture(void) {
  act_clear();
  open_pip_at_rest();
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1});
}

static void check_acts_asking_first(const char *state) {
  static const char *const asks[] = {"stop", "standby", "sleep in 30 minutes", "record this",
    "record bluey", "remind me about bluey", "bluey", "delete bluey", "channel 31",
    "kids", "mute up", "volume"};
  const int channel = ui_watched_channel_number();
  const int watching = ui_watching();
  const unsigned presses = box_volume_presses;
  act_recorded = act_reminders = act_standbys = 0;
  act_sleep = -1;
  for (size_t i = 0; i < sizeof asks / sizeof *asks; i++) {
    act_say(asks[i]);
    const int not_now = ui_voice_busy() && !ui_voice_undo_showing();
    act_expect(ui_voice_list_showing() || not_now, state, asks[i], "lists and does not act");
    act_press(UI_KEY_BACK);
  }
  act_expect(!act_recorded && !act_reminders && !act_standbys && act_sleep == -1 &&
    box_volume_presses == presses, state, "all that ask first", "nothing was done");
  act_expect(ui_watched_channel_number() == channel && ui_watching() == watching, state,
    "all that ask first", "the same thing plays");
}

static void check_acts_volume(const char *state) {
  for (int time = 0; time < 2; time++) {
    unsigned presses = box_volume_presses;
    act_say("mute");
    act_expect(undo_shown("TV mute") && box_volume_presses == presses + 1, state, "mute", "acts");
    act_press(UI_KEY_BACK);
    act_expect(box_volume_presses == presses + 2 && box_volume_order == VOLUME_ORDER_UNMUTE &&
      !ui_voice_busy(), state, "mute", "Back undoes");
    act_say("volume up");
    act_press(UI_KEY_BACK);
    act_expect(box_volume_order == VOLUME_ORDER_DOWN, state, "volume up", "Back goes down");
    act_say("volume down");
    act_press(UI_KEY_BACK);
    act_expect(box_volume_order == VOLUME_ORDER_UP, state, "volume down", "Back goes up");
    act_say("unmute");
    presses = box_volume_presses;
    act_expect(undo_shown("TV unmute"), state, "unmute", "says unmute");
    voice_actions_volume_pressed();
    act_turn();
    act_expect(!ui_voice_busy() && box_volume_presses == presses, state, "unmute",
      "a volume press from the web app closes the panel");
  }
}

static void check_acts_subtitles(const char *state) {
  box_subtitles = 0;
  act_say("subtitles on");
  act_expect(box_subtitles && undo_shown("Subtitles on"), state, "subtitles on", "acts");
  act_press(UI_KEY_BACK);
  act_expect(!box_subtitles, state, "subtitles on", "Back undoes");
  act_say("subtitles on");
  act_sources.prefer_audio_description = 1;
  ui_set_subtitle_settings(1, 1);
  act_press(UI_KEY_BACK);
  act_expect(!box_subtitles && ui_subtitles_prefer_description(), state, "subtitles on",
    "Back keeps an audio description that the web app turned on after it");
  act_sources.prefer_audio_description = 0;
  ui_set_subtitle_settings(0, 0);
  act_say("subtitles on");
  box_subtitles = 0;
  act_turn();
  act_expect(!ui_voice_undo_showing(), state, "subtitles on", "a change elsewhere closes it");
  act_say("subtitles off");
  act_expect(!box_subtitles && !ui_voice_undo_showing(), state, "subtitles off",
    "no undo with no change");
}

static void check_acts_favourites(void) {
  const char *const state = "live TV";
  act_on_live_tv();
  act_say("favourites only");
  act_expect(!ui_watching() && undo_shown("Favourites only"), state, "favourites only",
    "with no favourites their page opens");
  act_press(UI_KEY_BACK);
  act_expect(ui_watching(), state, "favourites only", "Back brings the picture");
  act_channels[ACT_ABC].favourite = 1;
  act_show_lists();
  for (int time = 0; time < 2; time++) {
    act_say("favourites only");
    act_expect(ui_favourites_only_for(0) && undo_shown("Favourites only"), state,
      "favourites only", "acts");
    act_press(UI_KEY_BACK);
    act_expect(!ui_favourites_only_for(0) && ui_watching(), state, "favourites only",
      "Back undoes");
  }
  act_say("favourites only");
  act_say("all channels");
  act_expect(!ui_favourites_only_for(0) && undo_shown("All channels"), state, "all channels",
    "acts");
  act_press(UI_KEY_BACK);
  act_expect(ui_favourites_only_for(0), state, "all channels", "Back undoes only that");
  ui_choose_favourites_only(0, 0);
  act_channels[ACT_ABC].favourite = 0;
  act_show_lists();
}

static void check_acts_sound_of_box(void) {
  const char *const state = "sound of the box";
  act_on_live_tv();
  for (int late = 0; late < 2; late++) {
    box_volume_answer = late ? TV_VOLUME_NOT_REFUSED : TV_VOLUME_ON_BOX;
    act_say("mute");
    box_volume_answer = TV_VOLUME_ON_BOX;
    act_turn();
    act_expect(box_volume_order == VOLUME_ORDER_MUTE && !ui_voice_busy(), state, "mute",
      "no panel, the sign of the box tells it");
  }
  const unsigned presses = box_volume_presses;
  act_say("volume");
  act_press(UI_KEY_OK);
  act_press(UI_KEY_OK);
  act_expect(box_volume_presses == presses + 2 && ui_voice_list_showing(), state, "volume",
    "the list stays");
  act_press(UI_KEY_BACK);
  static const struct {
    int muted;
    int level;
    enum volume_order order;
  } sounds[] = {{0, 70, VOLUME_ORDER_MUTE}, {1, 70, VOLUME_ORDER_UNMUTE},
    {0, 0, VOLUME_ORDER_UNMUTE}};
  for (size_t i = 0; i < sizeof sounds / sizeof *sounds; i++) {
    box_muted = sounds[i].muted;
    box_level = sounds[i].level;
    act_say("a mute");
    act_expect(box_volume_order == sounds[i].order, state, "a mute", "takes the other state");
  }
  box_muted = 0;
  box_level = 70;
  box_volume_answer = TV_VOLUME_NOT_REFUSED;
  act_say("unmute");
  act_press(UI_KEY_BACK);
  act_expect(box_volume_order == VOLUME_ORDER_MUTE, "live TV", "unmute", "Back mutes again");
}

static void check_acts_volume_answer(enum tv_volume_answer answer, enum ui_key key, int late) {
  const char *const state = answer == TV_VOLUME_REFUSED ? "the TV refuses"
    : answer == TV_VOLUME_ON_BOX ? "the box does it" : "the TV takes it";
  const char *const pressed = key == UI_KEY_NONE ? "no key" : ui_key_name(key);
  act_on_live_tv();
  box_volume_answer = TV_VOLUME_WAITING;
  const unsigned presses = box_volume_presses;
  act_say("mute");
  act_expect(undo_shown("TV mute") && box_volume_presses == presses + 1, state, pressed,
    "the panel shows before the answer");
  if (late) {
    box_volume_answer = answer;
    act_turn();
  }
  if (key != UI_KEY_NONE) act_press(key);
  box_volume_answer = answer;
  act_turn();
  const int undone = key == UI_KEY_BACK;
  act_expect(box_volume_presses == presses + 1 + (unsigned)undone &&
    (!undone || box_volume_order == VOLUME_ORDER_UNMUTE) && ui_watching(), state, pressed,
    "only Back sends the other order");
  const int stays = key == UI_KEY_NONE && answer == TV_VOLUME_NOT_REFUSED;
  act_expect(ui_voice_undo_showing() == stays, state, pressed,
    "the panel stays only with no key and a TV that takes it");
  act_expect((box_volume_kept_at == presses + 2) == undone, state, pressed,
    "only an Undo keeps the volume from the box, after its own press");
  act_expect(words_shown("No volume by voice on this TV") ==
    (answer == TV_VOLUME_REFUSED && !undone), state, pressed,
    "only a refusal with no Undo gives the message");
}

static void check_acts_volume_answers(void) {
  static const enum tv_volume_answer answers[] = {TV_VOLUME_NOT_REFUSED, TV_VOLUME_REFUSED,
    TV_VOLUME_ON_BOX};
  static const enum ui_key keys[] = {UI_KEY_NONE, UI_KEY_BACK, UI_KEY_DOWN};
  for (size_t a = 0; a < sizeof answers / sizeof *answers; a++) {
    for (size_t k = 0; k < sizeof keys / sizeof *keys; k++) {
      check_acts_volume_answer(answers[a], keys[k], 0);
    }
  }
  check_acts_volume_answer(TV_VOLUME_NOT_REFUSED, UI_KEY_BACK, 1);
  check_acts_volume_answer(TV_VOLUME_NOT_REFUSED, UI_KEY_DOWN, 1);
  act_on_live_tv();
  box_volume_answer = TV_VOLUME_ON_BOX;
  hand_rank_held = 1;
  act_say("mute");
  hand_rank_held = 0;
  voice_actions_apply(&act_sources, 0);
  act_expect(!ui_voice_busy(), "the box does it", "mute", "no panel is drawn when it is at once");
  box_volume_answer = TV_VOLUME_NOT_REFUSED;
  const unsigned presses = box_volume_presses;
  hand_rank_held = 1;
  act_say("mute");
  ui_handle_key(UI_KEY_DOWN);
  hand_rank_held = 0;
  act_turn();
  act_turn();
  act_expect(box_volume_presses == presses && !ui_voice_busy(), "spinner", "mute",
    "a key before the answer of the ranking mutes nothing");
  act_clear();
}

static void check_acts_late_answers(void) {
  const char *const state = "live TV";
  act_on_live_tv();
  act_say("mute");
  box_volume_answer = TV_VOLUME_REFUSED;
  act_turn();
  act_expect(!ui_voice_undo_showing() && words_shown("No volume by voice on this TV"), state,
    "mute", "a late refusal replaces the panel");
  box_volume_answer = TV_VOLUME_NOT_REFUSED;
  hand_rank_held = 1;
  act_say("channel 10");
  voice_actions_volume_key();
  hand_rank_held = 0;
  act_turn();
  act_turn();
  act_expect(ui_watched_channel_number() == 2, state, "channel 10",
    "a volume key throws the answer away");
  act_say("mute");
  voice_actions_volume_key();
  act_turn();
  act_expect(!ui_voice_busy(), state, "mute", "a volume key closes the panel");
  act_say("channel 10");
  run_for(6200);
  act_turn();
  act_press(UI_KEY_BACK);
  act_expect(ui_watched_channel_number() == 10 && !ui_watching(), state, "channel 10",
    "after 6 seconds Back is the usual Back");
  act_on_live_tv();
  act_say("blue");
  act_event(VOICE_EVENT_LISTENING, "");
  act_expect(!ui_voice_list_showing() && words_shown("Speak now"), state, "a new press",
    "closes the list and listens");
  act_event(VOICE_EVENT_NO_SPEECH, "");
  act_expect(words_shown("No speech"), state, "nothing said", "says so");
}

static void check_acts_live_tv(void) {
  const char *const state = "live TV";
  act_on_live_tv();
  check_acts_asking_first(state);
  check_acts_volume(state);
  check_acts_subtitles(state);
  for (int time = 0; time < 2; time++) {
    act_say("channel 10");
    act_expect(ui_watched_channel_number() == 10 && undo_shown("10 HD"), state, "channel 10",
      "changes the channel");
    act_press(UI_KEY_BACK);
    act_expect(ui_watched_channel_number() == 2 && ui_watching(), state, "channel 10",
      "Back brings the channel before");
  }
  act_say("channel up");
  act_expect(ui_watched_channel_number() == 7 && undo_shown("Seven"), state, "channel up", "acts");
  act_press(UI_KEY_BACK);
  act_expect(ui_watched_channel_number() == 2, state, "channel up", "Back undoes");
  act_say("channel 10");
  ui_watch_channel(7);
  act_turn();
  act_expect(!ui_voice_undo_showing(), state, "channel 10", "a channel from the web closes it");
  act_press(UI_KEY_BACK);
  act_expect(ui_watched_channel_number() == 7 && !ui_watching(), state, "channel 10",
    "then Back is the usual Back");
  act_on_live_tv();
  act_say("channel 2");
  act_expect(!ui_voice_busy() && ui_watched_channel_number() == 2, state, "channel 2",
    "the same channel has no undo");
  act_say("channel 77");
  act_expect(words_shown("No channel 77"), state, "channel 77", "a hidden channel is not there");
  for (int time = 0; time < 2; time++) {
    act_say("guide");
    act_expect(!ui_watching() && undo_shown("Guide"), state, "guide", "opens");
    act_press(UI_KEY_BACK);
    act_expect(ui_watching() && ui_watched_channel_number() == 2, state, "guide",
      "Back brings the picture");
  }
  act_say("guide");
  act_press(UI_KEY_DOWN);
  act_expect(!ui_watching() && !ui_voice_busy(), state, "guide", "another key closes the panel");
  act_on_live_tv();
  act_say("channel 10");
  act_say("mute");
  act_say("guide");
  act_press(UI_KEY_BACK);
  act_expect(ui_watching() && ui_watched_channel_number() == 10, state, "three in a row",
    "Back undoes only the last one");
  act_press(UI_KEY_BACK);
  act_expect(!ui_watching(), state, "three in a row", "the next Back is the usual one");
  act_on_live_tv();
  act_say("preview screensaver");
  run_for(300);
  act_expect(ui_screensaver_showing() && !ui_voice_undo_showing(), state, "preview screensaver",
    "starts with no Undo");
  act_on_live_tv();
  act_say("whats on");
  act_expect(ui_watching() && !ui_voice_busy(), state, "what's on", "no panel");
  act_say("go back");
  act_expect(!ui_watching() && !ui_voice_busy(), state, "go back", "is the Back key");
}

static int act_paused(void) {
  struct ui_now_playing now;
  ui_now_playing(&now);
  return now.paused;
}

static void check_acts_pause(const char *state) {
  for (int time = 0; time < 2; time++) {
    act_say("pause");
    act_expect(act_paused() && undo_shown("Paused"), state, "pause", "acts");
    act_press(UI_KEY_BACK);
    act_expect(!act_paused() && ui_watching(), state, "pause", "Back plays");
  }
  act_say("pause");
  ui_player_update(UI_PLAYER_PLAYING, "");
  act_turn();
  act_expect(undo_shown("Paused"), state, "pause", "a late word from the player keeps the panel");
  act_press(UI_KEY_BACK);
  act_say("play");
  act_expect(!act_paused() && !ui_voice_undo_showing(), state, "play", "no undo with no change");
  act_say("pause");
  ui_set_paused(0);
  act_turn();
  act_expect(!ui_voice_undo_showing(), state, "pause", "play from the web closes the panel");
  act_say("pause");
  act_say("play");
  act_expect(!act_paused() && undo_shown("Playing"), state, "play", "acts");
  act_press(UI_KEY_BACK);
  act_expect(act_paused(), state, "play", "Back pauses");
  ui_set_paused(0);
  act_turn();
}

static void check_acts_game_starts(const char *heard, const char *title, const char *state) {
  const int watched = ui_watching();
  const int channel = ui_watched_channel_number();
  act_say(heard);
  act_expect(ui_game_playing() && undo_shown(title), state, heard, "starts");
  act_press(UI_KEY_BACK);
  act_expect(!ui_game_playing(), state, heard, "Back leaves the game");
  act_expect(ui_watching() == watched && ui_watched_channel_number() == channel, state, heard,
    "and what was there is back");
}

static void check_acts_own_game(void) {
  const char *const state = "own game";
  ui_set_game_files(everywhere_files, 2);
  act_sources.game_files = everywhere_files;
  act_sources.game_file_count = 2;
  voice_actions_lists_changed();
  act_say("guide");
  act_on_live_tv();
  check_acts_game_starts("thwaite", "Thwaite", state);
  check_acts_game_starts("play thwaite", "Thwaite", state);
  act_say("thwaite");
  act_expect(ui_game_file_showing() && !ui_watching(), state, "thwaite", "the TV is gone");
  ui_player_update(UI_PLAYER_PLAYING, "");
  act_turn();
  act_expect(ui_game_playing(), state, "thwaite", "a late word from the player keeps the game");
  act_clear();
  ui_open_search();
  ui_search_show_results("tennis", tennis_results, 3);
  ui_search_submit();
  act_expect(ui_search_on_results(), state, "search", "is open");
  act_say("thwaite");
  act_expect(ui_game_playing() && !ui_search_showing(), state, "thwaite", "Search closes");
  act_clear();
  act_sources.game_files = NULL;
  act_sources.game_file_count = 0;
  voice_actions_lists_changed();
  ui_set_game_files(NULL, 0);
}

static void check_acts_games(void) {
  for (int menu = 0; menu < 2; menu++) {
    const char *const state = menu ? "menu with no TV" : "live TV";
    if (menu) act_clear();
    else act_on_live_tv();
    check_acts_game_starts("play snake", "Snake", state);
    check_acts_game_starts("snake", "Snake", state);
    check_acts_game_starts("mini golf", "Mini golf", state);
    ui_set_games_menu(0);
    check_acts_game_starts("snake", "Snake", state);
    ui_set_games_menu(1);
    act_say("play snake");
    act_press(UI_KEY_OK);
    act_expect(ui_game_playing() && !ui_voice_busy(), state, "play snake",
      "a game key goes to the game");
    const unsigned presses = box_volume_presses;
    act_say("mute");
    act_say("guide");
    act_expect(ui_game_playing() && !ui_voice_busy() && !ui_voice_list_showing() &&
      box_volume_presses == presses, "game", "mute, guide", "nothing happens");
  }
  act_clear();
}

static void check_acts_menu(void) {
  const char *const state = "menu with no TV";
  act_clear();
  check_acts_volume(state);
  static const char *const nothing[] = {"pause", "play", "stop"};
  for (int i = 0; i < 3; i++) {
    act_say(nothing[i]);
    act_expect(words_shown("Nothing is playing"), state, nothing[i], "says so");
  }
  act_say("guide");
  act_expect(!ui_voice_busy(), state, "guide", "opens with no panel");
  act_say("recordings");
  struct ui_voice_scene scene;
  ui_voice_scene(&scene);
  act_expect(!ui_voice_busy() && scene.spot == UI_VOICE_SPOT_RECORDINGS, state, "recordings",
    "opens");
  act_say("channel 10");
  act_expect(ui_watching() && !ui_voice_undo_showing(), state, "channel 10",
    "starts with no undo");
  act_in_menu_over_tv();
  act_say("channel 10");
  act_expect(ui_watching() && undo_shown("10 HD"), "menu over TV", "channel 10", "acts");
  act_press(UI_KEY_BACK);
  act_expect(ui_watched_channel_number() == 2, "menu over TV", "channel 10", "Back undoes");
  act_in_menu_over_tv();
  act_say("guide");
  act_expect(!ui_watching() && !ui_voice_undo_showing(), "menu over TV", "guide", "no panel");
}

static void check_acts_place_to_lose(void (*start)(void), const char *state) {
  static const char *const lists[] = {"guide", "settings", "channel 10", "channel up", "ten",
    "play snake", "snake", "mini golf", "recordings", "favourites only", "wifi"};
  start();
  struct ui_now_playing before;
  struct ui_now_playing after;
  ui_now_playing(&before);
  for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
    act_say(lists[i]);
    act_expect(ui_voice_list_showing(), state, lists[i], "lists first");
    act_press(UI_KEY_BACK);
    ui_now_playing(&after);
    act_expect(ui_watching() && before.kind == after.kind && before.number == after.number,
      state, lists[i], "it still plays");
  }
  check_acts_asking_first(state);
  check_acts_volume(state);
  check_acts_subtitles(state);
  start();
  act_say("guide");
  act_press(UI_KEY_OK);
  act_expect(!ui_watching() && !ui_voice_undo_showing(), state, "guide",
    "OK on the row opens it, with no undo");
  start();
  act_say("channel 10");
  act_press(UI_KEY_OK);
  act_expect(ui_watched_channel_number() == 10, state, "channel 10", "OK changes the channel");
}

static void check_acts_beside_picture(void) {
  const char *const state = "picture in picture";
  act_beside_picture();
  const int channel = ui_watched_channel_number();
  const int other = channel == 7 ? 10 : 7;
  char words[32];
  snprintf(words, sizeof words, "channel %d", other);
  for (int time = 0; time < 2; time++) {
    act_say(words);
    act_expect(ui_pip_open() && ui_watched_channel_number() == other &&
      ui_voice_undo_showing(), state, words, "changes the chosen window");
    act_press(UI_KEY_BACK);
    act_expect(ui_pip_open() && ui_watched_channel_number() == channel, state, words,
      "Back undoes in the same window");
  }
  act_say("pause");
  act_expect(words_shown("Close picture in picture to pause") && !act_paused(), state, "pause",
    "says why not");
  act_say("double j");
  act_expect(ui_voice_list_showing() && ui_pip_open(), state, "double j", "lists");
  act_press(UI_KEY_BACK);
  static const char *const games[] = {"play snake", "snake", "mini golf"};
  for (size_t i = 0; i < sizeof games / sizeof *games; i++) {
    act_say(games[i]);
    act_expect(ui_voice_list_showing() && ui_pip_open(), state, games[i], "lists");
    act_press(UI_KEY_BACK);
  }
  act_say("guide");
  act_expect(!ui_watching() && undo_shown("Guide"), state, "guide", "opens");
  act_press(UI_KEY_BACK);
  act_expect(ui_watching() && ui_pip_open() && ui_watched_channel_number() == channel, state,
    "guide", "Back brings both pictures");
  act_clear();
}

static void check_acts_rows(void) {
  const char *const state = "live TV, list";
  act_on_live_tv();
  act_say("record this");
  act_expect(words_shown("Record Hard Quiz") && words_shown("Record series"), state, "record this",
    "two rows");
  act_press(UI_KEY_OK);
  act_expect(act_recorded == 900 && !act_recorded_series && words_shown("Recording set"), state,
    "record this", "OK records");
  act_say("record bluey");
  act_press(UI_KEY_DOWN);
  act_press(UI_KEY_OK);
  act_expect(act_recorded == 904 && act_recorded_series, state, "record bluey",
    "the second row records the series");
  act_say("record the blues brothers");
  act_expect(words_shown("Record The Blues Brothers") && !words_shown("The Blues Brothers"), state,
    "record the blues brothers", "a film has no series");
  act_press(UI_KEY_BACK);
  act_say("remind me about bluey");
  act_press(UI_KEY_OK);
  act_expect(act_reminders == 1, state, "remind me about bluey", "OK sets the reminder");
  act_say("sleep in 30 minutes");
  act_press(UI_KEY_OK);
  act_expect(act_sleep == 30, state, "sleep in 30 minutes", "OK sets the timer");
  act_expect(words_shown("Record Hard Quiz") == 0, state, "volume", "no old list");
  act_say("mute");
  act_press(UI_KEY_BACK);
  box_volume_answer = TV_VOLUME_WAITING;
  const unsigned presses = box_volume_presses;
  act_say("volume");
  act_press(UI_KEY_OK);
  ui_handle_key(UI_KEY_OK);
  act_press(UI_KEY_OK);
  act_expect(box_volume_presses == presses + 3 && ui_voice_list_showing(), state, "volume",
    "three OK are three steps and the list stays");
  box_volume_answer = TV_VOLUME_REFUSED;
  act_turn();
  act_expect(!ui_voice_list_showing() && words_shown("No volume by voice on this TV"), state,
    "volume", "the TV refuses");
  box_volume_answer = TV_VOLUME_NOT_REFUSED;
  act_say("mute up");
  act_expect(words_shown("Mute") && !ui_voice_list_row(), state, "mute up",
    "Mute is the first row");
  act_press(UI_KEY_OK);
  act_expect(words_shown("TV mute") && !ui_voice_undo_showing(), state, "mute up",
    "a row by OK has no undo");
  act_say("deep blue sea");
  act_sources.recording_count = 2;
  act_show_lists();
  act_press(UI_KEY_OK);
  act_expect(ui_watched_channel_number() == 2 && words_shown("That's no longer available"), state,
    "deep blue sea", "a deleted recording starts nothing");
  act_sources.recording_count = 3;
  act_show_lists();
  act_say("xylophone quartz");
  act_expect(ui_voice_busy() && !ui_voice_list_showing() && ui_watching(), state,
    "xylophone quartz", "no match keeps the picture");
  act_on_live_tv();
  act_say("stop");
  act_press(UI_KEY_OK);
  act_expect(!ui_watching() && ui_watched_channel_number() < 0, state, "stop", "OK stops");
  act_say("standby");
  act_press(UI_KEY_OK);
  act_expect(act_standbys == 1, state, "standby", "OK goes to standby");
  act_say("mute");
  act_expect(!ui_voice_busy(), "standby", "mute", "nothing happens");
  act_clear();
}

static void check_acts_spinner(void) {
  const char *const state = "spinner";
  act_on_live_tv();
  const unsigned presses = box_volume_presses;
  hand_rank_held = 1;
  act_say("channel 10");
  act_expect(ui_voice_working() && ui_watched_channel_number() == 2, state, "channel 10",
    "stays while the lists are prepared");
  act_press(UI_KEY_INFO);
  hand_rank_held = 0;
  act_turn();
  act_turn();
  act_expect(ui_watched_channel_number() == 2 && !ui_voice_busy(), state, "channel 10",
    "another key throws the answer away");
  hand_rank_held = 1;
  act_say("channel 10");
  act_event(VOICE_EVENT_LISTENING, "");
  hand_rank_held = 0;
  act_event(VOICE_EVENT_WORKING, "");
  act_turn();
  act_expect(ui_watched_channel_number() == 2 && ui_voice_working(), state, "a new press",
    "the old answer does not come under the new spinner");
  act_event(VOICE_EVENT_TEXT, "mute");
  act_turn();
  act_expect(box_volume_presses == presses + 1 && ui_watched_channel_number() == 2, state,
    "a new press", "only the new text acts");
  hand_rank_held = 1;
  act_say("channel 10");
  act_enter_standby();
  hand_rank_held = 0;
  act_turn();
  act_standing_by = 0;
  act_turn();
  act_expect(ui_watched_channel_number() < 0, state, "channel 10", "standby throws it away");
  act_on_live_tv();
  hand_rank_held = 1;
  act_say("channel 10");
  open_notice_over_list();
  hand_rank_held = 0;
  act_turn();
  act_turn();
  act_expect(ui_watched_channel_number() == 2, state, "channel 10", "a notice throws it away");
  close_notice_over_list();
  act_event(VOICE_EVENT_TEXT, "channel 10");
  act_expect(ui_watched_channel_number() == 2, state, "channel 10",
    "a text with no spinner does nothing");
  hand_rank_missing = 1;
  act_say("channel 10");
  act_expect(words_shown("Voice search is not ready") && ui_watched_channel_number() == 2 &&
    !ui_voice_list_showing(), "no thread", "channel 10", "says so and does nothing");
  hand_rank_missing = 0;
  act_clear();
}

static void check_acts_locked(lv_display_t *display, const char *directory) {
  const char *const state = "PIN";
  lock_box(1);
  ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG, .blocked_count = 1});
  act_on_live_tv();
  act_channels[ACT_TEN].now_rating = UI_RATING_M;
  act_show_lists();
  struct voice_use before[VOICE_USE_LIMIT];
  struct voice_use after[VOICE_USE_LIMIT];
  const int counted = voice_use_copy(before, VOICE_USE_LIMIT);
  static const char *const locked[] = {"channel 10", "channel 31", "wifi"};
  for (int i = 0; i < 3; i++) {
    act_on_live_tv();
    act_say(locked[i]);
    act_expect(ui_voice_list_showing() && ui_watched_channel_number() == 2, state, locked[i],
      "lists first");
    act_press(UI_KEY_OK);
    act_expect(ui_pin_showing() || ui_lock_screen_showing(), state, locked[i],
      "OK asks for the PIN");
    act_expect(!ui_voice_undo_showing(), state, locked[i], "no undo");
  }
  act_clear();
  ui_watch_channel(7);
  act_say("channel up");
  act_expect(ui_voice_list_showing() && ui_watched_channel_number() == 7, state, "channel up",
    "lists when the next channel is over the limit");
  act_press(UI_KEY_BACK);
  act_expect(voice_use_copy(after, VOICE_USE_LIMIT) == counted &&
    !memcmp(before, after, sizeof *before * (size_t)counted), state, "all", "nothing is counted");
  act_on_live_tv();
  ui_open_place(UI_PLACE_WIFI);
  act_expect(ui_pin_showing(), state, "wifi", "the PIN page shows");
  act_event(VOICE_EVENT_LISTENING, "");
  capture(display, directory, "va-5-off-for-this-question");
  act_expect(words_shown("Voice search is off for this question"), state, "the mic", "says so");
  act_event(VOICE_EVENT_TEXT, "channel 10");
  act_expect(ui_pin_showing() && ui_watched_channel_number() == 2, state, "channel 10",
    "nothing happens");
  ui_pin_cancel();
  lock_box(0);
  ui_set_parental(&(struct ui_parental){0});
  act_channels[ACT_TEN].now_rating = 0;
  act_show_lists();
  act_clear();
}

static void check_acts_search_page(void) {
  const char *const state = "search page";
  act_clear();
  ui_open_search();
  act_event(VOICE_EVENT_LISTENING, "");
  act_event(VOICE_EVENT_WORKING, "");
  act_event(VOICE_EVENT_TEXT, "Bluey.");
  act_expect(!strcmp(ui_keyboard_text(), "Bluey") && !ui_voice_list_showing(), state, "bluey",
    "the words go into the field");
  act_turn();
  ui_search_submit();
  act_expect(ui_search_on_results(), state, "bluey", "has results");
  act_say("mute up");
  act_expect(ui_voice_list_showing() && !strcmp(ui_keyboard_text(), "Bluey"), state, "mute up",
    "on the results the list opens, and the field keeps its words");
  act_press(UI_KEY_BACK);
  act_expect(ui_search_on_results() && !ui_voice_list_showing(), state, "mute up",
    "Back returns to the results");
  act_say("mute");
  act_expect(undo_shown("TV mute") && ui_search_on_results(), state, "mute", "acts");
  act_say("channel 10");
  act_expect(ui_watched_channel_number() == 10 && !ui_search_showing(), state, "channel 10",
    "closes the page");
  act_clear();
}

static void check_acts_over_questions(void) {
  const char *const state = "open question";
  act_on_live_tv();
  ui_open_sleep_timer();
  act_say("go back");
  act_expect(!ui_sleep_sheet_open() && ui_watching(), state, "go back", "only closes it");
  ui_open_sleep_timer();
  act_say("channel 10");
  act_expect(!ui_sleep_sheet_open() && ui_watched_channel_number() == 10 && act_sleep == 30, state,
    "channel 10", "closes with no answer, then acts");
  ui_open_sleep_timer();
  act_say("mute up");
  act_expect(!ui_sleep_sheet_open() && ui_voice_list_showing(), state, "mute up",
    "closes, then the list opens");
  act_clear();
}

static void check_acts_counts(void) {
  struct voice_use use[VOICE_USE_LIMIT];
  const int counted = voice_use_copy(use, VOICE_USE_LIMIT);
  act_on_live_tv();
  act_say("channel 7");
  act_press(UI_KEY_BACK);
  act_say("mute");
  act_say("mute up");
  act_press(UI_KEY_BACK);
  expect(voice_use_copy(use, VOICE_USE_LIMIT) == counted,
    "voice acts: what the box did at once and a closed list count nothing");
  act_say("seven");
  if (ui_voice_list_showing()) act_press(UI_KEY_BACK);
  act_say("all channels please now");
  expect(ui_voice_list_showing(), "voice acts: the words for the count open a list");
  act_press(UI_KEY_OK);
  const int after = voice_use_copy(use, VOICE_USE_LIMIT);
  expect(after == counted + 1 || (after && use[after - 1].points > 1),
    "voice acts: a chosen row counts");
  act_clear();
}

static void act_start_recording_from_web(void) {
  ui_watch_recording_from_web(2);
}

static void act_tune_from_web(void) {
  ui_watch_channel(7);
}

static void act_pause_from_web(void) {
  ui_set_paused(1);
}

static void check_acts_changes_elsewhere(void) {
  static const struct {
    const char *name;
    void (*change)(void);
  } changes[] = {{"a recording", act_start_recording_from_web}, {"a channel", act_tune_from_web},
    {"a pause", act_pause_from_web}};
  for (int moment = 0; moment < 2; moment++) {
    for (size_t i = 0; i < sizeof changes / sizeof *changes; i++) {
      act_on_live_tv();
      hand_rank_held = 1;
      act_event(VOICE_EVENT_LISTENING, "");
      if (!moment) changes[i].change();
      act_event(VOICE_EVENT_WORKING, "");
      act_event(VOICE_EVENT_TEXT, "channel 10");
      if (moment) changes[i].change();
      hand_rank_held = 0;
      act_turn();
      act_turn();
      act_expect(ui_watched_channel_number() != 10 && !ui_voice_busy() && ui_watching(),
        "a change from the web", changes[i].name, "throws the answer away");
      ui_set_paused(0);
    }
  }
  act_clear();
}

static void act_open_help(void) {
  ui_handle_key(UI_KEY_BLUE);
}

static void act_open_nothing(void) {
}

static void check_acts_keys_cancel(void) {
  static const struct {
    const char *name;
    void (*open)(void);
  } over[] = {{"live TV", act_open_nothing}, {"the sleep timer", ui_open_sleep_timer},
    {"help", act_open_help}};
  static const enum ui_key keys[] = {UI_KEY_BACK, UI_KEY_EXIT, UI_KEY_RED, UI_KEY_DOWN,
    UI_KEY_INFO, UI_KEY_OK, UI_KEY_DIGIT_7};
  for (size_t o = 0; o < sizeof over / sizeof *over; o++) {
    for (size_t k = 0; k < sizeof keys / sizeof *keys; k++) {
      for (int moment = 0; moment < 2; moment++) {
        act_on_live_tv();
        over[o].open();
        const int sheet = ui_sleep_sheet_open();
        hand_rank_held = 1;
        act_event(VOICE_EVENT_LISTENING, "");
        if (!moment) ui_handle_key(keys[k]);
        act_event(VOICE_EVENT_WORKING, "");
        act_event(VOICE_EVENT_TEXT, "channel 10");
        if (moment) ui_handle_key(keys[k]);
        expect(!ui_voice_busy(), "voice acts: a key takes the panel away");
        const int ends_there = keys[k] == UI_KEY_BACK || keys[k] == UI_KEY_EXIT;
        if (ends_there) act_expect(ui_watching() && ui_sleep_sheet_open() == sheet, over[o].name,
          ui_key_name(keys[k]), "does nothing else");
        hand_rank_held = 0;
        act_turn();
        act_turn();
        act_expect(ui_watched_channel_number() != 10 && !ui_voice_list_showing(), over[o].name,
          ui_key_name(keys[k]), "throws the answer away");
      }
    }
  }
  act_on_live_tv();
  act_event(VOICE_EVENT_LISTENING, "");
  voice_actions_volume_key();
  act_event(VOICE_EVENT_WORKING, "");
  act_event(VOICE_EVENT_TEXT, "channel 10");
  act_expect(ui_watched_channel_number() == 2 && !ui_voice_busy(), "live TV", "a volume key",
    "cancels the press");
  act_say("channel 10");
  act_expect(ui_watched_channel_number() == 10, "live TV", "the next press", "works again");
  act_clear();
}

static int act_next_show;

static void act_end_show(int event, int over) {
  const int64_t now = (int64_t)time(NULL);
  act_events[event].stop = over ? now - 1 : now + ACT_HOUR;
  act_events[event].start = now - ACT_HOUR;
  act_events[act_next_show].start = over ? now - 1 : now + ACT_HOUR;
  act_events[act_next_show].stop = now + 2 * ACT_HOUR;
  ui_set_guide(&act_guide);
  act_show_lists();
}

static void check_acts_ended_shows(void) {
  static const struct {
    const char *words;
    int down;
    int event;
  } rows[] = {{"record this", 0, 0}, {"record this", 1, 0}, {"record hard quiz", 0, 0},
    {"record hard quiz", 1, 0}, {"hard quiz", 0, 0}};
  act_add_event(ACT_ABC, "Hard Quiz", 20 * ACT_HOUR, 21 * ACT_HOUR, 0);
  const int later = act_guide.event_count - 1;
  act_add_event(ACT_ABC, "Austin", ACT_HOUR, 2 * ACT_HOUR, 0);
  act_next_show = later + 1;
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++) {
    for (int over = 0; over < 2; over++) {
      act_end_show(0, 0);
      act_on_live_tv();
      live_info_tune(7);
      if (!strcmp(rows[i].words, "record this")) live_info_tune(2);
      act_recorded = 0;
      const int channel = ui_watched_channel_number();
      act_say(rows[i].words);
      press(UI_KEY_DOWN, rows[i].down);
      act_end_show(0, over);
      act_press(UI_KEY_OK);
      if (!over) act_expect(act_recorded == 900 || ui_watched_channel_number() == 2, "list",
        rows[i].words, "OK does what the row shows");
      else act_expect(!act_recorded && ui_watched_channel_number() == channel && ui_watching() &&
        words_shown("That's no longer available"), "list", rows[i].words,
        "nothing when the show is over");
    }
  }
  act_end_show(0, 0);
  act_on_live_tv();
  act_reminders = 0;
  act_say("remind me about bluey");
  const int64_t start = act_events[4].start;
  act_events[4].start = (int64_t)time(NULL) - 1;
  act_show_lists();
  act_press(UI_KEY_OK);
  act_expect(!act_reminders && words_shown("That's no longer available"), "list",
    "remind me about bluey", "nothing when the show has started");
  act_events[4].start = start;
  act_say("record bluey");
  act_events[4].id = 5555;
  act_show_lists();
  act_press(UI_KEY_OK);
  act_expect(!act_recorded && words_shown("That's no longer available"), "list", "record bluey",
    "nothing when the showing is gone from the guide");
  act_events[4].id = 904;
  act_events[later].stop = act_events[act_next_show].stop = 1;
  act_show_lists();
  act_clear();
}

static void act_wake(void) {
  act_turn();
  act_standing_by = 0;
  ui_show_home();
  ui_return_after_standby();
  act_turn();
}

static void act_expect_return(int channel, const char *state, const char *words) {
  act_expect(ui_watching() && ui_watched_channel_number() == channel, state, words,
    "the channel comes back after standby");
  act_expect(!ui_voice_busy() && !ui_voice_undo_showing() && !ui_voice_list_showing(), state,
    words, "no panel of voice comes back after standby");
}

static void check_acts_across_standby(void) {
  const char *const state = "return after standby";
  act_on_live_tv();
  act_say("channel 10");
  act_expect(undo_shown("10 HD"), state, "channel 10", "the panel shows before standby");
  act_enter_standby();
  act_wake();
  act_expect_return(10, state, "channel 10");
  act_press(UI_KEY_BACK);
  act_expect(ui_watched_channel_number() == 10, state, "channel 10",
    "Back after the wake undoes nothing");
  act_on_live_tv();
  act_say("blue");
  act_expect(ui_voice_list_showing(), state, "blue", "the list shows before standby");
  act_enter_standby();
  act_wake();
  act_expect_return(2, state, "blue");
  act_say("standby");
  act_press(UI_KEY_OK);
  act_wake();
  act_expect_return(2, state, "standby");
  act_event(VOICE_EVENT_LISTENING, "");
  act_enter_standby();
  act_wake();
  act_event(VOICE_EVENT_TEXT, "channel 10");
  act_expect_return(2, state, "words from before standby");
  act_say("guide");
  act_expect(!ui_watching() && undo_shown("Guide"), state, "guide", "acts over the channel");
  act_press(UI_KEY_BACK);
  act_expect(ui_watching() && ui_watched_channel_number() == 2, state, "guide",
    "Back brings the channel again");
  act_say("guide");
  act_enter_standby();
  act_wake();
  act_expect(!ui_watching() && ui_watched_channel_number() < 0 && !ui_voice_undo_showing(), state,
    "guide", "a page opened by voice leaves no channel to return to");
  act_clear();
}

static void check_acts_hidden_showing(int earlier, const char *when) {
  const int event = act_guide.event_count;
  act_add_event(ACT_HIDDEN, "MasterChef Australia", 0, ACT_HOUR, 0);
  act_events[event].start = act_events[2].start - earlier;
  ui_set_guide(&act_guide);
  act_show_lists();
  act_on_live_tv();
  act_say("masterchef australia");
  act_expect(words_shown("MasterChef Australia"), when, "masterchef australia", "has a row");
  act_press(UI_KEY_OK);
  act_expect(ui_watched_channel_number() == 10, when, "masterchef australia",
    "OK shows the channel that is not hidden");
  act_on_live_tv();
  act_recorded = 0;
  act_say("record masterchef australia");
  act_press(UI_KEY_OK);
  act_expect(act_recorded == (int)act_events[2].id, when, "record masterchef australia",
    "OK records from the channel that is not hidden");
  struct ui_voice_result found[UI_VOICE_RESULT_LIMIT] = {0};
  struct voice_catalogue catalogue;
  expect(!voice_results_catalogue(&act_sources, &catalogue), "voice acts: the lists are copied");
  const int named = voice_results_search("racing", 0, &catalogue, &act_sources, found);
  for (int i = 0; i < named; i++) {
    act_expect(found[i].live_channel != 77, when, "racing", "typed search leaves the channel out");
  }
  const int count = voice_results_search("masterchef australia", 0, &catalogue, &act_sources,
    found);
  voice_results_free(&catalogue);
  act_expect(count > 0 && found[0].event_id == act_events[2].id, when, "typed search",
    "finds the showing on the channel that is not hidden");
  act_events[event].stop = 1;
}

static void check_acts_hidden_channels(void) {
  const int first = act_guide.event_count;
  check_acts_hidden_showing(ACT_HOUR, "it started earlier on a hidden channel");
  check_acts_hidden_showing(0, "it started together on a hidden channel");
  const struct ui_guide_event on_ten = act_events[2];
  act_events[2] = act_events[first + 1];
  act_events[2].stop = on_ten.stop;
  act_events[first + 1] = on_ten;
  act_show_lists();
  act_on_live_tv();
  act_say("masterchef australia");
  act_press(UI_KEY_OK);
  act_expect(ui_watched_channel_number() == 10, "a hidden channel is first in the guide",
    "masterchef australia", "OK shows the channel that is not hidden");
  act_events[first + 1].stop = 1;
  act_show_lists();
  act_on_live_tv();
  act_say("masterchef australia");
  act_expect(!words_shown("MasterChef Australia"), "only on a hidden channel",
    "masterchef australia", "has no row");
  act_events[2] = on_ten;
  act_events[first].stop = act_events[first + 1].stop = 1;
  act_show_lists();
  act_clear();
}

static void capture_voice_acts(lv_display_t *display, const char *directory) {
  act_on_live_tv();
  act_say("channel 10");
  capture(display, directory, "va-1-channel");
  act_on_live_tv();
  act_say("record this");
  capture(display, directory, "va-2-record");
  act_press(UI_KEY_BACK);
  act_say("blue");
  capture(display, directory, "va-3-blue");
  act_on_recording();
  act_say("guide");
  capture(display, directory, "va-4-guide-over-recording");
  act_clear();
}

static int check_voice_acts(lv_display_t *display, const char *directory) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  act_prepare(directory);
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  check_acts_live_tv();
  check_acts_favourites();
  check_acts_volume_answers();
  check_acts_late_answers();
  check_acts_sound_of_box();
  act_on_live_tv();
  check_acts_pause("live TV");
  act_on_recording();
  check_acts_pause("recording");
  check_acts_games();
  check_acts_own_game();
  check_acts_menu();
  check_acts_place_to_lose(act_on_recording, "recording");
  check_acts_place_to_lose(act_on_paused_tv, "paused TV");
  check_acts_beside_picture();
  check_acts_rows();
  check_acts_spinner();
  check_acts_locked(display, directory);
  check_acts_search_page();
  check_acts_over_questions();
  check_acts_counts();
  check_acts_changes_elsewhere();
  check_acts_keys_cancel();
  check_acts_ended_shows();
  check_acts_across_standby();
  check_acts_hidden_channels();
  capture_voice_acts(display, directory);
  return failures != 0;
}

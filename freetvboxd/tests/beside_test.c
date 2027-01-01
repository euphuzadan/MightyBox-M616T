#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "chosen_sound.h"
#include "maker_library.h"
#include "pip_rules.h"
#include "pip_way.h"
#include "player.h"
#include "pretend_library.h"
#include "pretend_player.h"

void *NEXUS_VideoDecoder_Open(unsigned index, const void *settings);
void *NEXUS_VideoWindow_Open(void *display, unsigned index);
int NEXUS_VideoWindow_AddInput(void *window, void *input);
int NEXUS_VideoWindow_RemoveInput(void *window, void *input);
void NEXUS_VideoDecoder_GetSettings(void *decoder, void *settings);
int NEXUS_VideoDecoder_SetSettings(void *decoder, const void *settings);
int NEXUS_VideoDecoder_Start(void *decoder, const void *settings);
int NEXUS_AudioDecoder_Start(void *decoder, const void *settings);
void *NEXUS_PidChannel_Open(unsigned band, unsigned pid, const void *settings);

#define SECOND 1000
#define CHILD_SECONDS 120
#define BOTH_COME_MS (5 * SECOND)
#define RANDOM_ORDERS 60
#define RANDOM_KEYS 40
#define STAGE_STEP_MS 70
#define STAGES_MS 3500
#define SHOWN_LIMIT 4
#define STOOD_LIMIT_MS 60
#define RESTS_MS (BESIDE_RESTS_MS + SECOND)
#define SETTLE_MS (9 * SECOND)

enum end {
  END_BY_EXIT,
  END_BY_EXIT_AND_PAUSE,
  END_BY_STOP,
  END_BY_RECORDING,
  END_BY_CHANNEL,
  END_BY_HEVC,
  ENDS,
};

enum way_out {
  OUT_BY_STOP,
  OUT_BY_CLOSE_AND_WAIT,
  OUT_BY_RECORDING,
  OUT_BY_RADIO,
  OUT_BY_FILM,
  OUT_BY_STREAM,
  OUT_BY_CHANNEL,
  OUT_BY_FROZEN_SMALL,
  OUT_BY_FROZEN_BIG,
  OUT_BY_HEVC,
  WAYS_OUT,
};

struct sight {
  struct player_view view;
  struct pretend_truth truth;
  struct library_sight library;
};

static const char calls_with_no_green[] =
  "play_start 100\n"
  "start main 100\n"
  "wire 2\n"
  "sound 101\n"
  "play_stop\n"
  "sound off\n"
  "close channel of the maker\n"
  "close sound channel of the maker\n"
  "play_start 200\n"
  "start main 200\n"
  "wire 2\n"
  "sound 201\n"
  "set_settings main 3840\n"
  "play_stop\n"
  "sound off\n"
  "close channel of the maker\n"
  "close sound channel of the maker\n"
  "set_settings main 3840\n";
static const char swap_there[] =
  "remove_input main from large\n"
  "add_input second to large\n"
  "remove_input second from corner\n"
  "add_input main to corner\n"
  "place corner 1254,90 576x324\n";
static const char swap_home[] =
  "remove_input main from corner\n"
  "add_input second to corner\n"
  "remove_input second from large\n"
  "add_input main to large\n"
  "place corner 1254,90 576x324\n";
static int failures;
static const char *running_test;
static unsigned random_state;
static int *orders_in_the_new_way;

static void run(void (*test)(void), const char *name);
static int runs_apart(const char *name, int number);
static void test_the_rules(void);
static void test_nobody_presses_green(void);
static void test_the_first_green(void);
static void test_a_start_that_shakes_decoder_1(void);
static void shake_at(int from_ms, int to_ms);
static void test_later_greens(void);
static void test_swaps(void);
static void test_the_order_of_a_swap(void);
static void test_the_cover_of_a_swap(void);
static void test_exit_after_swaps(void);
static void test_a_refused_way_home(void);
static void test_new_channels(void);
static void test_a_new_channel_on_the_main_decoder(void);
static void end_after_a_new_channel(int end, int swapped);
static void test_a_refused_new_channel(void);
static void test_the_chosen_sound_track(void);
static void test_audio_description_with_two_tiles(void);
static void test_the_analogue_output(void);
static void test_each_way_out(void);
static void leave_by(int way, int is_taken, int swapped);
static void test_each_refusal(void);
static void test_a_refused_exchange(void);
static void test_boxes_without_proof(void);
static void test_a_new_format(void);
static void test_hevc(void);
static void test_what_needs_4k(void);
static void test_a_recording_at_hd(void);
static void test_two_sound_codecs(void);
static void test_two_sound_decoders(void);
static void test_a_new_tv(void);
static void test_a_sound_that_never_comes(void);
static void test_a_small_picture_that_stops(void);
static void test_a_small_picture_that_never_comes(void);
static void small_picture_never_comes(void);
static void test_a_big_picture_that_stops(void);
static void test_live_pause(void);
static void test_stop_at_each_stage(void);
static void test_exit_at_each_stage(void);
static void test_each_stage_of_the_first_green(void);
static void stop_or_exit_at(int after_ms, int stops);
static void test_keys_around_the_reveal(void);
static void test_mixed_orders(void);
static void run_one_order(unsigned seed);
static void press(int key);
static void check_quiet_box(const struct sight *sight, const char *when);
static int corner_is_right(const struct sight *sight, int large, int corner);
static void go_live(void);
static struct sight green(void);
static void show_small(int item);
static void show(int item);
static struct sight look(void);
static void begin(void);
static struct sight pass(int64_t milliseconds);
static void both(const struct sight *sight, int large, int corner, int sounding, const char *when);
static void alone(const struct sight *sight, int item, const char *when);
static int next_random(int limit);
static void expect(int condition, const char *what);

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  run(test_the_rules, "the rules of the pretend library");
  run(test_nobody_presses_green, "nobody presses Green");
  run(test_the_first_green, "the first Green");
  run(test_a_start_that_shakes_decoder_1, "a start that shakes decoder 1");
  run(test_later_greens, "later Greens");
  run(test_swaps, "swaps");
  run(test_the_order_of_a_swap, "the order of a swap");
  run(test_the_cover_of_a_swap, "the cover of a swap");
  run(test_exit_after_swaps, "Exit after swaps");
  run(test_a_refused_way_home, "a refused way home");
  run(test_new_channels, "new channels");
  run(test_a_new_channel_on_the_main_decoder, "a new channel on the main decoder");
  run(test_a_refused_new_channel, "a refused new channel");
  run(test_the_chosen_sound_track, "the chosen sound track");
  run(test_audio_description_with_two_tiles, "audio description with two tiles");
  run(test_the_analogue_output, "the analogue output");
  run(test_each_way_out, "each way out");
  run(test_each_refusal, "each refusal");
  run(test_a_refused_exchange, "a refused exchange");
  run(test_boxes_without_proof, "boxes without proof");
  run(test_a_new_format, "a new format");
  run(test_hevc, "HEVC");
  run(test_what_needs_4k, "what needs 4K");
  run(test_a_recording_at_hd, "a recording at HD");
  run(test_two_sound_codecs, "two sound codecs");
  run(test_two_sound_decoders, "two sound decoders");
  run(test_a_new_tv, "a new TV");
  run(test_a_sound_that_never_comes, "a sound that never comes");
  run(test_a_small_picture_that_stops, "a small picture that stops");
  run(test_a_small_picture_that_never_comes, "a small picture that never comes");
  run(test_a_big_picture_that_stops, "a big picture that stops");
  run(test_live_pause, "live pause");
  run(test_stop_at_each_stage, "Stop at each stage");
  run(test_exit_at_each_stage, "Exit at each stage");
  run(test_each_stage_of_the_first_green, "each stage of the first Green");
  run(test_keys_around_the_reveal, "keys around the reveal");
  run(test_mixed_orders, "mixed orders");
  if (!failures) puts("beside_test OK");
  return failures != 0;
}

static void run(void (*test)(void), const char *name) {
  const char *only = getenv("BESIDE_ONLY");
  if (only && strcmp(only, name)) return;
  running_test = name;
  if (!runs_apart(name, 0)) return;
  if (!getenv("BESIDE_LOG")) freopen("/dev/null", "w", stdout);
  test();
  _exit(failures != 0);
}

static int runs_apart(const char *name, int number) {
  fflush(stdout);
  const pid_t child = fork();
  if (!child) {
    alarm(CHILD_SECONDS);
    failures = 0;
    return 1;
  }
  int status = 0;
  const int went_well = child > 0 && waitpid(child, &status, 0) == child && !status;
  if (went_well) return 0;
  failures++;
  fprintf(stderr, "FAILED: %s %d%s\n", name, number, child < 0 ? ", it did not run" : "");
  return 0;
}

static void begin(void) {
  pretend_time_begin();
  pretend_player_begin(0);
  if (player_start()) abort();
}

static void test_the_rules(void) {
  begin();
  uint8_t settings[216];
  void *second = NEXUS_VideoDecoder_Open(1, NULL);
  void *window = NEXUS_VideoWindow_Open(maker_handle(MAKER_DISPLAY), 1);
  void *large = maker_handle(MAKER_WINDOW);
  expect(NEXUS_VideoWindow_AddInput(window, second) == 8, "a 4K decoder refuses a second one");
  void *input = NULL;
  for (uintptr_t handle = 0x41100; handle < 0x42000 && !input; handle += 0x100) {
    if (!NEXUS_VideoWindow_RemoveInput(large, (void *)handle)) input = (void *)handle;
  }
  NEXUS_VideoWindow_AddInput(large, input);
  NEXUS_VideoDecoder_GetSettings(input, settings);
  const uint32_t size[2] = {1920, 1088};
  memcpy(settings + 200, size, sizeof size);
  settings[187] = 0;
  NEXUS_VideoDecoder_SetSettings(input, settings);
  expect(NEXUS_VideoWindow_AddInput(window, second) == 4, "its 4K memory is not free");
  library_rules(LIBRARY_EVERY_RULE & ~LIBRARY_MEMORY_RULE);
  expect(!NEXUS_VideoWindow_AddInput(window, second), "only the memory was against it");
  library_rules(LIBRARY_EVERY_RULE);
  void *channel = NEXUS_PidChannel_Open(1, 201, NULL);
  const uint32_t start[4] = {(uint32_t)(uintptr_t)channel, 1, (uint32_t)(uintptr_t)channel, 0};
  NEXUS_VideoDecoder_Start(second, start);
  struct library_sight sight;
  NEXUS_VideoWindow_RemoveInput(window, second);
  library_look(&sight);
  expect(sight.second_switched_off == 1, "a decoder with no window goes off");
  void *sound = maker_handle(MAKER_AUDIO_DECODER);
  expect(!NEXUS_AudioDecoder_Start(sound, start), "the sound starts");
  expect(NEXUS_AudioDecoder_Start(sound, start) == 2, "a second start is refused");
}

static void test_nobody_presses_green(void) {
  begin();
  go_live();
  show(1);
  pass(4 * SECOND);
  player_set_paused(1);
  pass(4 * SECOND);
  player_set_paused(0);
  pass(4 * SECOND);
  player_stop();
  const struct sight sight = pass(3 * SECOND);
  expect(sight.library.main_openings == 1 && sight.library.main_width == 3840,
    "the main decoder opens once, with the size of the maker");
  expect(!sight.library.second_openings && !sight.library.refusals, "decoder 1 stays closed");
  expect(!strstr(library_trace(), "set_settings main 1920"), "the size stays");
  check_quiet_box(&sight, "with no Green");
  expect(!strcmp(library_trace(), calls_with_no_green), "the calls of 1.0.15, and no other");
}

static void test_the_first_green(void) {
  begin();
  go_live();
  show_small(2);
  pretend_sleep_ms(900);
  const struct sight early = look();
  expect(early.view.pip.open && !early.view.pip.window_picture, "the panel waits");
  expect(early.library.sound_pid == 101, "the sound of the big channel plays first");
  const struct sight sight = pass(BOTH_COME_MS);
  both(&sight, 0, 2, 2, "after the first Green");
  expect(sight.view.pip.window_focused && sight.view.pip.window_picture, "the focus moves too");
  expect(sight.library.makers_starts == 2 && sight.library.main_openings == 2 &&
    sight.library.main_width == 1920, "live TV opened again at HD, once");
}

static void test_a_start_that_shakes_decoder_1(void) {
  for (int from_ms = 1500; from_ms <= 2400; from_ms += 50) {
    for (int lasts_ms = 200; lasts_ms <= 1100; lasts_ms += 300) {
      if (!runs_apart("shaken from", from_ms * 10 + lasts_ms / 100)) continue;
      shake_at(from_ms, from_ms + lasts_ms);
      _exit(failures != 0);
    }
  }
  if (!runs_apart("a late main decoder", 0)) return;
  begin();
  library_main_comes_after(2200);
  library_shake_second(2800, 3400);
  go_live();
  const struct sight sight = green();
  both(&sight, 0, 2, 2, "after a late main decoder");
  _exit(failures != 0);
}

static void shake_at(int from_ms, int to_ms) {
  begin();
  library_shake_second(from_ms, to_ms);
  go_live();
  struct sight sight = green();
  both(&sight, 0, 2, 2, "after a start that shook decoder 1");
  expect(sight.view.pip.window_picture && sight.library.tiles == 0, "the small picture shows");
  player_pip_close("");
  pass(SECOND);
  show_small(2);
  sight = pass(3 * SECOND);
  expect(sight.view.pip.window_picture, "a later Green does not wait longer");
  player_pip_swap();
  pass(SECOND);
  player_pip_close("");
  pass(300);
  show_small(0);
  sight = pass(BOTH_COME_MS + 2 * SECOND);
  both(&sight, 2, 0, 0, "Green just after live TV started again");
}

static void test_later_greens(void) {
  begin();
  go_live();
  green();
  for (int i = 0; i < 30; i++) {
    player_pip_close("");
    const struct sight closed = pass(SECOND);
    alone(&closed, 0, "after Exit");
    const struct sight opened = green();
    both(&opened, 0, 2, 2, "after a later Green");
    expect(opened.library.makers_starts == 2 && opened.library.main_openings == 2,
      "the big picture never stops again");
  }
  player_play(PLAYER_LIVE, "tv-1");
  pass(4 * SECOND);
  const struct sight sight = green();
  both(&sight, 1, 2, 2, "on another channel");
  expect(sight.library.main_openings == 2 && sight.library.makers_starts == 3,
    "a new channel keeps the HD size");
}

static void test_swaps(void) {
  begin();
  go_live();
  green();
  for (int i = 1; i <= 10; i++) {
    player_pip_swap();
    const struct sight sight = pass(SECOND);
    both(&sight, i % 2 ? 2 : 0, i % 2 ? 0 : 2, 2, "after a swap");
    player_pip_corner(i % 4);
    const struct sight moved = pass(SECOND);
    both(&moved, i % 2 ? 2 : 0, i % 2 ? 0 : 2, 2, "after a corner move");
  }
  player_pip_focus(0);
  const struct sight other = pass(2 * SECOND);
  both(&other, 0, 2, 0, "after OK");
  expect(!other.library.second_switched_off && other.library.makers_starts == 2,
    "no decoder stopped");
}

static void test_the_order_of_a_swap(void) {
  begin();
  go_live();
  green();
  library_forget_trace();
  player_pip_swap();
  pass(SECOND);
  expect(!strcmp(library_trace(), swap_there), "the calls of the way there");
  library_forget_trace();
  player_pip_swap();
  const struct sight sight = pass(SECOND);
  expect(!strcmp(library_trace(), swap_home), "the calls of the way home");
  both(&sight, 0, 2, 2, "after both ways");
}

static void test_the_cover_of_a_swap(void) {
  begin();
  go_live();
  green();
  for (int i = 1; i <= 4; i++) {
    player_pip_swap();
    int covered_ms = 0;
    struct sight sight = look();
    for (int ms = 0; ms < 600; ms += 20) {
      sight = pass(20);
      covered_ms += sight.view.pip.window_picture ? 0 : 20;
    }
    expect(covered_ms > 0 && covered_ms <= 100, "each way has the cover, for a short time");
    expect(!sight.library.bare_corner, "the corner is never empty before the cover is drawn");
    expect(sight.view.pip.window_picture, "and it goes away");
    both(&sight, i % 2 ? 2 : 0, i % 2 ? 0 : 2, 2, "after a covered swap");
  }
  player_pip_swap();
  player_pip_swap();
  player_pip_swap();
  pretend_sleep_ms(2 * SECOND);
  const struct sight late = look();
  both(&late, 2, 0, 2, "three quick swaps when nobody draws the cover");
  expect(late.view.pip.window_picture, "no cover stays");
}

static void test_exit_after_swaps(void) {
  for (int swaps = 0; swaps < 4; swaps++) {
    if (!runs_apart("swaps", swaps)) continue;
    begin();
    go_live();
    green();
    for (int i = 0; i < swaps; i++) player_pip_swap();
    pass(2 * SECOND);
    player_pip_close("");
    const struct sight sight = pass(4 * SECOND);
    alone(&sight, swaps % 2 ? 2 : 0, "the large picture stays after Exit");
    expect(sight.library.main_openings == 2, "the decoder stays open at HD");
    expect(sight.library.makers_starts == 2 + swaps % 2, "one gap after an odd number of swaps");
    const struct sight again = pass(20 * SECOND);
    alone(&again, swaps % 2 ? 2 : 0, "and it goes on");
    _exit(failures != 0);
  }
}

static void test_a_refused_way_home(void) {
  for (int stops = 0; stops < 2; stops++) {
    if (!runs_apart("stops", stops)) continue;
    begin();
    go_live();
    green();
    player_pip_swap();
    pass(2 * SECOND);
    library_refuse(LIBRARY_ADD_INPUT, 1);
    if (stops) player_stop();
    else player_pip_close("");
    struct sight sight = pass(4 * SECOND);
    if (stops) go_live();
    sight = pass(2 * SECOND);
    alone(&sight, stops ? 0 : 2, "the large window gets its picture back");
    show_small(stops ? 2 : 0);
    sight = pass(BOTH_COME_MS);
    expect(sight.library.tiles == 2, "the next Green uses today's way");
    _exit(failures != 0);
  }
}

static void test_new_channels(void) {
  begin();
  go_live();
  green();
  player_pip_tune("tv-1");
  struct sight sight = pass(4 * SECOND);
  both(&sight, 0, 1, 1, "a new small channel with its sound");
  player_pip_focus(0);
  pass(SECOND);
  player_pip_show("tv-2", 1);
  sight = pass(4 * SECOND);
  both(&sight, 0, 2, 0, "a new small channel by Green");
  player_pip_tune("tv-1");
  sight = pass(4 * SECOND);
  both(&sight, 1, 2, 1, "a new big channel");
  player_pip_swap();
  player_pip_show("tv-0", 1);
  sight = pass(4 * SECOND);
  both(&sight, 2, 0, 0, "a new small channel on the main decoder");
  player_pip_focus(0);
  pass(SECOND);
  library_forget_trace();
  player_pip_show("tv-1", 1);
  sight = pass(4 * SECOND);
  both(&sight, 2, 1, 2, "the main decoder changes while decoder 1 has the sound");
  expect(!strstr(library_trace(), "sound off") && !strstr(library_trace(), "wire"),
    "that sound plays through the first change");
  expect(!strstr(library_trace(), "sound 201"), "the sound of the new channel is never heard");
  player_pip_tune("tv-0");
  sight = pass(4 * SECOND);
  both(&sight, 0, 1, 0, "decoder 1 changes in the large window");
  expect(sight.library.main_openings == 2, "no decoder opened again");
}

static void test_a_new_channel_on_the_main_decoder(void) {
  for (int end = 0; end < ENDS; end++) {
    for (int swapped = 0; swapped < 2; swapped++) {
      if (!runs_apart("end and swapped", end * 10 + swapped)) continue;
      end_after_a_new_channel(end, swapped);
      _exit(failures != 0);
    }
  }
}

static void end_after_a_new_channel(int end, int swapped) {
  begin();
  pretend_codecs(1, "MPEG2VIDEO", "EAC3");
  go_live();
  green();
  if (swapped) player_pip_swap();
  player_pip_focus(swapped);
  pass(SECOND);
  player_pip_tune("tv-1");
  struct sight sight = pass(4 * SECOND);
  both(&sight, swapped ? 2 : 1, swapped ? 1 : 2, 1, "the main decoder has the new channel");
  player_pip_focus(!swapped);
  pass(SECOND);
  library_forget_trace();
  player_pip_focus(!swapped);
  if (swapped) player_pip_show("tv-0", 1);
  sight = pass(4 * SECOND);
  const int main_item = swapped ? 0 : 1;
  both(&sight, swapped ? 2 : main_item, swapped ? main_item : 2, 2, "the other one has the sound");
  expect(!strstr(library_trace(), "sound off"), "a later change does not touch that sound");
  const int starts = sight.library.makers_starts;
  const int big = swapped ? 2 : 1;
  if (end == END_BY_STOP) player_stop();
  if (end == END_BY_RECORDING) player_play_recording("/recording-0", 0);
  if (end == END_BY_CHANNEL) player_play(PLAYER_LIVE, "tv-0");
  if (end == END_BY_EXIT || end == END_BY_EXIT_AND_PAUSE) player_pip_close("");
  if (end == END_BY_HEVC) {
    pretend_codecs(0, "HEVC", "EAC3");
    player_pip_focus(swapped);
    player_pip_close("");
  }
  sight = pass(5 * SECOND);
  if (end == END_BY_STOP) {
    check_quiet_box(&sight, "after Stop");
    go_live();
    sight = look();
  }
  if (end == END_BY_RECORDING) {
    expect(sight.view.state == UI_PLAYER_PLAYING && !sight.library.second, "the recording plays");
    go_live();
    sight = look();
  }
  const int first = end == END_BY_STOP || end == END_BY_RECORDING || end == END_BY_CHANNEL;
  alone(&sight, first ? 0 : big, "live TV has the right channel");
  expect(sight.library.makers_starts == starts + 1, "with one start");
  if (end == END_BY_HEVC) {
    player_play(PLAYER_LIVE, "tv-0");
    sight = pass(5 * SECOND);
    alone(&sight, 0, "an HEVC channel afterwards");
    return;
  }
  if (end == END_BY_EXIT_AND_PAUSE) {
    player_set_paused(1);
    sight = pass(4 * SECOND);
    expect(sight.view.state == UI_PLAYER_PAUSED, "live TV pauses");
    player_set_paused(0);
    sight = pass(4 * SECOND);
    expect(sight.view.state == UI_PLAYER_PLAYING && !sight.library.fault, "and plays again");
    return;
  }
  show_small(first || big == 1 ? 2 : 1);
  sight = pass(BOTH_COME_MS);
  both(&sight, first ? 0 : big, first || big == 1 ? 2 : 1, first || big == 1 ? 2 : 1,
    "the next Green");
  expect(sight.library.makers_starts == starts + 1, "with no gap");
}

static void test_a_refused_new_channel(void) {
  begin();
  go_live();
  green();
  player_pip_focus(0);
  pass(SECOND);
  library_refuse(LIBRARY_START_MAIN, 1);
  player_pip_tune("tv-1");
  struct sight sight = pass(6 * SECOND);
  expect(sight.library.tiles == 2 && sight.view.pip.open, "two tiles take over");
  expect(!strcmp(sight.view.pip.big_service, "tv-1") && sight.library.sound_pid == 201,
    "with the new channel and its sound");
  player_pip_close("");
  sight = pass(5 * SECOND);
  alone(&sight, 1, "after Exit");
}

static void test_the_chosen_sound_track(void) {
  begin();
  go_live();
  green();
  player_pip_focus(0);
  pass(SECOND);
  player_pip_tune("tv-1");
  pass(4 * SECOND);
  player_set_audio_track(1);
  struct sight sight = pass(2 * SECOND);
  expect(sight.library.sound_pid == 202 && sight.library.sound_wired, "the other track plays");
  player_pip_focus(1);
  sight = pass(2 * SECOND);
  expect(sight.library.sound_pid == 301, "the small picture has its own track");
  player_pip_focus(0);
  sight = pass(2 * SECOND);
  expect(sight.library.sound_pid == 202, "and the choice is kept");
  pretend_prefer_description(1);
  player_pip_tune("tv-0");
  sight = pass(4 * SECOND);
  expect(sight.library.sound_pid == 102, "audio description plays on a new channel");
  expect(!sight.library.fault && !sight.truth.silenced, "no call goes wrong");
}

static void test_audio_description_with_two_tiles(void) {
  begin();
  library_shows(LIBRARY_720P50);
  pretend_prefer_description(1);
  go_live();
  struct sight sight = look();
  expect(sight.truth.audio == 1, "live TV plays the audio description");
  sight = green();
  expect(sight.library.tiles == 2 && sight.library.sound_pid == 102, "the large tile plays it too");
  player_pip_focus(1);
  sight = pass(2 * SECOND);
  expect(sight.library.sound_pid == 302 && sight.library.sound_wired, "and the small tile");
  player_pip_tune("tv-1");
  sight = pass(4 * SECOND);
  expect(sight.library.sound_pid == 202, "and a new channel");
  player_pip_close("");
  sight = pass(4 * SECOND);
  expect(sight.truth.audio == 1 && !sight.library.tiles, "and live TV after Exit");
  expect(!sight.library.fault && !sight.library.muted && !sight.truth.silenced, "with no fault");
}

static void test_the_analogue_output(void) {
  begin();
  go_live();
  green();
  player_pip_focus(0);
  pass(SECOND);
  player_pip_swap();
  pass(SECOND);
  player_pip_focus(0);
  struct sight sight = pass(SECOND);
  both(&sight, 2, 0, 2, "decoder 1 has the sound");
  library_forget_trace();
  player_pip_show("tv-1", 1);
  sight = pass(4 * SECOND);
  expect(strstr(library_trace(), "play_stop") != NULL, "the maker stops");
  expect(!sight.library.muted, "the sound that plays through is not muted");
  both(&sight, 2, 1, 2, "after the first change");
}

static void test_each_way_out(void) {
  for (int at = 0; at < WAYS_OUT * 4; at++) {
    if (!runs_apart("way out, times 4, swapped 2, taken 1", at)) continue;
    leave_by(at / 4, at % 2, at / 2 % 2);
    _exit(failures != 0);
  }
}

static void leave_by(int way, int is_taken, int swapped) {
  begin();
  if (way == OUT_BY_HEVC) pretend_codecs(1, "HEVC", "EAC3");
  go_live();
  green();
  if (is_taken) {
    player_pip_tune("tv-1");
    if (way == OUT_BY_HEVC) player_pip_close("");
    pass(3 * SECOND);
    player_pip_focus(0);
    player_pip_tune("tv-2");
    pass(4 * SECOND);
  }
  if (way == OUT_BY_HEVC && is_taken) green();
  if (swapped) player_pip_swap();
  player_pip_focus(!swapped);
  struct sight sight = pass(2 * SECOND);
  expect(way == OUT_BY_HEVC || chosen_sound_is_ours(), "decoder 1 has the sound");
  char name[32] = "";
  if (way == OUT_BY_STOP) player_stop();
  if (way == OUT_BY_CLOSE_AND_WAIT) player_pip_close_and_wait(3 * SECOND);
  if (way == OUT_BY_RECORDING) player_play_recording("/recording-0", 0);
  if (way == OUT_BY_RADIO) player_play(PLAYER_LIVE, "radio-0");
  if (way == OUT_BY_FILM) snprintf(name, sizeof name, "%u", pretend_open_file(PRETEND_FILM, 0));
  if (way == OUT_BY_FILM) player_play(PLAYER_MEDIA, name);
  if (way == OUT_BY_STREAM) player_play(PLAYER_OWN_STREAM, "station-0");
  if (way == OUT_BY_CHANNEL) player_play(PLAYER_LIVE, "tv-1");
  if (way == OUT_BY_FROZEN_SMALL) library_stop_picture(!swapped);
  if (way == OUT_BY_FROZEN_BIG) library_stop_picture(swapped);
  if (way == OUT_BY_HEVC) player_pip_tune("tv-1");
  sight = pass(20 * SECOND);
  expect(!sight.library.fault && !sight.truth.fault, "no call goes wrong");
  if (sight.library.fault) fprintf(stderr, "%s\n", sight.library.fault);
  expect(!sight.library.second, "decoder 1 is closed");
  expect(!sight.truth.silenced, "the sound is not held back");
  player_stop();
  sight = pass(5 * SECOND);
  check_quiet_box(&sight, "after Stop");
  go_live();
  sight = green();
  both(&sight, 0, 2, 2, "the next Green");
}

static void test_each_refusal(void) {
  static const enum library_call calls[] = {LIBRARY_ADD_INPUT, LIBRARY_ADD_INPUT,
    LIBRARY_OPEN_SECOND, LIBRARY_OPEN_WINDOW, LIBRARY_START_SECOND, LIBRARY_HD_OPEN,
    LIBRARY_START_SOUND, LIBRARY_START_SOUND};
  static const int after[] = {1, 2, 1, 1, 1, 1, 2, 3};
  for (size_t i = 0; i < sizeof calls / sizeof calls[0]; i++) {
    if (!runs_apart("refusal", (int)i)) continue;
    begin();
    go_live();
    library_refuse(calls[i], after[i]);
    show_small(2);
    struct sight sight = pass(9 * SECOND);
    const int is_silent = calls[i] == LIBRARY_START_SOUND && after[i] == 1;
    expect(sight.view.pip.open && sight.truth.tiles, "both pictures show after the refusal");
    expect(is_silent || sight.truth.tile_sounding >= 0, "one of them has the sound");
    const int openings = sight.library.second_openings;
    player_pip_close("");
    sight = pass(4 * SECOND);
    alone(&sight, 0, "after Exit");
    sight = green();
    const int is_doubt = i == 0;
    if (is_doubt) both(&sight, 0, 2, 2, "a picture that did not come once is no refusal");
    else expect(sight.library.tiles == 2 && sight.library.second_openings == openings,
      "the box does not try again");
    player_pip_close("");
    sight = pass(4 * SECOND);
    alone(&sight, 0, "after the second Exit");
    expect(sight.library.main_width == (is_doubt ? 1920 : 3840), "the size of the decoder");
    pass(RESTS_MS);
    sight = green();
    both(&sight, 0, 2, 2, "the box tries again after its rest");
    _exit(failures != 0);
  }
}

static void test_a_refused_exchange(void) {
  for (int step = 1; step <= 2; step++) {
    if (!runs_apart("step", step)) continue;
    begin();
    go_live();
    green();
    library_refuse(LIBRARY_ADD_INPUT, step);
    player_pip_swap();
    struct sight sight = pass(6 * SECOND);
    expect(sight.library.tiles == 2 && sight.view.pip.open, "two tiles show the swap");
    expect(!strcmp(sight.view.pip.big_service, "tv-2"), "the channels change places");
    expect(sight.library.sound_pid == 301 && sight.library.sound_wired, "the sound stays");
    player_pip_swap();
    sight = pass(SECOND);
    expect(!strcmp(sight.view.pip.big_service, "tv-0"), "a later swap works");
    player_pip_close("");
    sight = pass(5 * SECOND);
    alone(&sight, 0, "after Exit");
    _exit(failures != 0);
  }
}

static void test_boxes_without_proof(void) {
  for (int why = 0; why < 3; why++) {
    if (!runs_apart("reason", why)) continue;
    begin();
    if (why == 0) pretend_unknown_sums();
    if (why == 1) library_shows(LIBRARY_720P50);
    if (why == 2) pip_way_load("/nowhere/at/all", "test", 0);
    go_live();
    struct sight sight = green();
    expect(sight.library.tiles == 2 && !sight.library.second_openings, "today's way");
    expect(sight.library.main_openings == 1 && sight.library.sound_pid == 101 &&
      !sight.view.pip.window_focused, "with the calls and the focus of today");
    expect(!strstr(library_trace(), "set_settings"), "and no settings change");
    player_pip_close("");
    sight = pass(4 * SECOND);
    alone(&sight, 0, "after Exit");
    _exit(failures != 0);
  }
}

static void test_a_new_format(void) {
  begin();
  go_live();
  player_note_new_format();
  struct sight sight = green();
  expect(sight.library.tiles == 2 && !sight.library.second_openings,
    "a Green that changed the format uses two tiles");
  player_pip_close("");
  sight = pass(4 * SECOND);
  alone(&sight, 0, "after Exit");
  sight = green();
  both(&sight, 0, 2, 2, "the second Green is beside live TV");
  expect(sight.library.makers_starts == 3 && sight.library.main_width == 1920,
    "with one gap of its own");
}

static void test_hevc(void) {
  begin();
  pretend_codecs(1, "HEVC", "EAC3");
  go_live();
  green();
  player_pip_tune("tv-1");
  struct sight sight = pass(6 * SECOND);
  expect(sight.library.tiles == 2 && sight.library.sound_pid == 201, "HEVC uses two tiles");
  player_pip_close("");
  pass(4 * SECOND);
  sight = green();
  both(&sight, 0, 2, 2, "the next Green is beside live TV again");
  player_pip_close("");
  pass(4 * SECOND);
  player_play(PLAYER_LIVE, "tv-1");
  sight = pass(4 * SECOND);
  alone(&sight, 1, "an HEVC channel alone");
  expect(sight.library.main_width == 3840, "it plays with the size of the maker");
}

static void test_what_needs_4k(void) {
  begin();
  go_live();
  green();
  const unsigned file = pretend_open_file(PRETEND_FILM, 0);
  char name[32];
  snprintf(name, sizeof name, "%u", file);
  player_play(PLAYER_MEDIA, name);
  struct sight sight = pass(4 * SECOND);
  expect(sight.library.main_width == 3840 && !sight.library.second, "a film gets the 4K size");
  expect(sight.library.main_openings == 3, "with one opening");
  player_play(PLAYER_LIVE, "tv-0");
  pass(4 * SECOND);
  sight = green();
  both(&sight, 0, 2, 2, "after the film");
}

static void test_a_recording_at_hd(void) {
  begin();
  go_live();
  green();
  player_play_recording("/recording-0", 0);
  pass(4 * SECOND);
  player_play(PLAYER_LIVE, "tv-0");
  pass(4 * SECOND);
  const struct sight sight = green();
  both(&sight, 0, 2, 2, "after a recording");
  expect(sight.library.main_openings <= 4, "the box opens the decoder at most once more");
}

static void test_two_sound_codecs(void) {
  begin();
  pretend_codecs(0, "H264", "AC3");
  pretend_codecs(1, "H264", "EAC3");
  pretend_codecs(2, "MPEG2VIDEO", "MPEG2AUDIO");
  go_live();
  struct sight sight = green();
  both(&sight, 0, 2, 2, "Dolby to MPEG");
  for (int i = 0; i < 6; i++) {
    player_pip_focus(i % 2);
    sight = pass(2 * SECOND);
    both(&sight, 0, 2, i % 2 ? 2 : 0, "between Dolby and MPEG");
  }
  player_pip_swap();
  player_pip_show("tv-1", 1);
  sight = pass(4 * SECOND);
  both(&sight, 2, 1, 2, "a new channel on the main decoder with another codec");
  player_pip_focus(1);
  sight = pass(2 * SECOND);
  both(&sight, 2, 1, 1, "and its sound");
  player_pip_close("");
  sight = pass(4 * SECOND);
  alone(&sight, 2, "after Exit");
}

static void test_two_sound_decoders(void) {
  begin();
  library_two_sound_decoders();
  pretend_codecs(1, "H264", "EAC3");
  go_live();
  struct sight sight = green();
  both(&sight, 0, 2, 2, "both sound decoders play the small channel");
  player_pip_focus(0);
  sight = pass(2 * SECOND);
  both(&sight, 0, 2, 0, "both go back to the big one");
  player_pip_focus(1);
  pass(2 * SECOND);
  player_pip_tune("tv-1");
  sight = pass(4 * SECOND);
  both(&sight, 0, 1, 1, "another codec");
  player_pip_swap();
  player_pip_show("tv-2", 1);
  sight = pass(4 * SECOND);
  both(&sight, 1, 2, 1, "a new channel on the main decoder");
  player_pip_close("");
  sight = pass(4 * SECOND);
  alone(&sight, 1, "after Exit");
  player_stop();
  sight = pass(4 * SECOND);
  check_quiet_box(&sight, "after Stop");
}

static void test_a_new_tv(void) {
  begin();
  pretend_codecs(0, "H264", "AC3");
  go_live();
  green();
  library_new_tv();
  struct sight sight = pass(3 * SECOND);
  expect(sight.library.sound_pid == 301, "the small channel keeps the sound");
  player_pip_focus(0);
  sight = pass(2 * SECOND);
  both(&sight, 0, 2, 0, "after a new TV");
  library_new_tv();
  sight = pass(2 * SECOND);
  both(&sight, 0, 2, 0, "and with the sound of the big channel");
}

static void test_a_sound_that_never_comes(void) {
  begin();
  go_live();
  library_silence(1);
  green();
  struct sight sight = pass(8 * SECOND);
  expect(sight.library.tiles == 2 && sight.view.pip.open, "the box changes to two tiles");
  library_silence(0);
  sight = pass(2 * SECOND);
  expect(sight.library.sound_pid == 301 && !sight.truth.silenced, "with the chosen sound");
  player_pip_close("");
  sight = pass(4 * SECOND);
  alone(&sight, 0, "after Exit");
  sight = green();
  both(&sight, 0, 2, 2, "one lost sound does not end the new way");
}

static void test_a_small_picture_that_stops(void) {
  begin();
  go_live();
  green();
  library_stop_picture(1);
  const struct sight sight = pass(20 * SECOND);
  alone(&sight, 0, "after the small picture stopped");
  expect(sight.library.makers_starts == 2, "the big picture went on");
  expect(sight.view.pip.message[0], "the person gets a message");
}

static void test_a_small_picture_that_never_comes(void) {
  begin();
  go_live();
  small_picture_never_comes();
  struct sight sight = green();
  both(&sight, 0, 2, 2, "a channel off air does not end the new way");
  player_pip_close("");
  pass(4 * SECOND);
  small_picture_never_comes();
  small_picture_never_comes();
  sight = green();
  expect(sight.library.tiles == 2, "twice in a row does, for a time");
  player_pip_close("");
  pass(RESTS_MS);
  sight = green();
  both(&sight, 0, 2, 2, "and the new way comes back");
}

static void small_picture_never_comes(void) {
  library_hide_second(1);
  show_small(2);
  const struct sight sight = pass(20 * SECOND);
  alone(&sight, 0, "after a small picture that never came");
  library_hide_second(0);
}

static void test_a_big_picture_that_stops(void) {
  begin();
  go_live();
  green();
  library_stop_picture(0);
  const struct sight sight = pass(20 * SECOND);
  alone(&sight, 0, "after the big picture stopped");
  expect(sight.library.makers_starts == 3, "live TV started again");
}

static void test_live_pause(void) {
  begin();
  go_live();
  green();
  player_pip_close("");
  pass(3 * SECOND);
  player_set_paused(1);
  struct sight sight = pass(4 * SECOND);
  expect(sight.view.state == UI_PLAYER_PAUSED, "live TV pauses");
  sight = green();
  both(&sight, 0, 2, 2, "Green goes to live");
  expect(sight.library.main_openings == 2, "with no new opening");
  player_set_paused(1);
  sight = pass(SECOND);
  expect(sight.view.state == UI_PLAYER_PLAYING, "a pause is refused while both are open");
}

static void test_stop_at_each_stage(void) {
  begin();
  for (int after_ms = 0; after_ms < STAGES_MS; after_ms += STAGE_STEP_MS) {
    go_live();
    show_small(2);
    pretend_sleep_ms(after_ms);
    player_stop();
    const struct sight sight = pass(4 * SECOND);
    check_quiet_box(&sight, "after Stop");
  }
}

static void test_exit_at_each_stage(void) {
  begin();
  for (int after_ms = 0; after_ms < STAGES_MS; after_ms += STAGE_STEP_MS) {
    go_live();
    show_small(2);
    pretend_sleep_ms(after_ms);
    if (after_ms / STAGE_STEP_MS % 2) player_pip_swap();
    player_pip_close("Picture in picture closed for a recording");
    const struct sight sight = pass(5 * SECOND);
    alone(&sight, after_ms / STAGE_STEP_MS % 2 ? 2 : 0, "after a close at a stage");
  }
}

static void test_each_stage_of_the_first_green(void) {
  for (int after_ms = 0; after_ms < STAGES_MS; after_ms += STAGE_STEP_MS) {
    for (int stops = 0; stops < 2; stops++) {
      if (!runs_apart("stage in ms, stops 1", after_ms + stops)) continue;
      stop_or_exit_at(after_ms, stops);
      _exit(failures != 0);
    }
  }
}

static void stop_or_exit_at(int after_ms, int stops) {
  begin();
  go_live();
  show_small(2);
  pretend_sleep_ms(after_ms);
  if (stops) player_stop();
  else player_pip_close("");
  struct sight sight = pass(4 * SECOND);
  if (stops) check_quiet_box(&sight, "after Stop");
  else alone(&sight, 0, "after Exit");
  if (stops) go_live();
  sight = green();
  both(&sight, 0, 2, 2, "the next Green is well");
}

static void test_keys_around_the_reveal(void) {
  begin();
  for (int after_ms = 1200; after_ms < 3600; after_ms += 40) {
    go_live();
    show_small(2);
    pretend_sleep_ms(after_ms);
    struct player_view view;
    player_read(&view);
    const int in_window = view.pip.window_focused;
    player_pip_tune("tv-1");
    const struct sight sight = pass(8 * SECOND);
    const int large = in_window ? 0 : 1;
    const int corner = in_window ? 1 : 2;
    expect(!strcmp(sight.view.pip.big_service, large ? "tv-1" : "tv-0") &&
      !strcmp(sight.view.pip.window_service, corner == 1 ? "tv-1" : "tv-2"),
      "a new channel goes to the picture that the person saw with the focus");
    player_stop();
    pass(2 * SECOND);
  }
}

static void test_mixed_orders(void) {
  orders_in_the_new_way = mmap(NULL, sizeof *orders_in_the_new_way, PROT_READ | PROT_WRITE,
    MAP_SHARED | MAP_ANON, -1, 0);
  if (orders_in_the_new_way == MAP_FAILED) abort();
  for (unsigned seed = 1; seed <= RANDOM_ORDERS; seed++) {
    if (!runs_apart("seed", (int)seed)) continue;
    run_one_order(seed);
    _exit(failures != 0);
  }
  expect(*orders_in_the_new_way > RANDOM_ORDERS / 2, "most orders open decoder 1");
}

static void run_one_order(unsigned seed) {
  random_state = seed;
  begin();
  if (seed % 3 == 0) pretend_codecs(0, "H264", "AC3");
  if (seed % 5 == 0) pretend_codecs(1, "HEVC", "EAC3");
  if (seed % 7 == 0) library_refuse((enum library_call)next_random(LIBRARY_HD_OPEN),
    10 + next_random(20));
  go_live();
  for (int i = 0; i < RANDOM_KEYS; i++) {
    press(next_random(14));
    pretend_sleep_ms(next_random(4) ? next_random(300) : next_random(5000));
    struct library_sight sight;
    library_look(&sight);
    expect(!sight.fault, sight.fault ? sight.fault : "");
  }
  const struct sight sight = pass(SETTLE_MS);
  expect(!sight.truth.fault && !sight.truth.silenced, "the box is well after all keys");
  if (sight.view.pip.open) {
    const int big = atoi(sight.view.pip.big_service + 3);
    const int small = atoi(sight.view.pip.window_service + 3);
    if (sight.library.second) {
      both(&sight, big, small, sight.view.pip.window_focused ? small : big, "after all keys");
    }
    expect(sight.truth.tile_sounding >= 0, "one picture has the sound");
  }
  player_stop();
  const struct sight stopped = pass(6 * SECOND);
  check_quiet_box(&stopped, "after all keys and Stop");
  *orders_in_the_new_way += stopped.library.second_openings > 0;
}

static void press(int key) {
  static const char *const channels[] = {"tv-0", "tv-1", "tv-2"};
  const char *channel = channels[next_random(3)];
  if (key < 3) player_pip_show(channel, 1);
  if (key == 3 || key == 4) player_pip_swap();
  if (key == 5) player_pip_corner(next_random(4));
  if (key == 6 || key == 7) player_pip_focus(next_random(2));
  if (key == 8) player_pip_tune(channel);
  if (key == 9) player_pip_close("");
  if (key == 10) player_set_paused(next_random(2));
  if (key == 11) library_new_tv();
  if (key == 12) player_play(PLAYER_LIVE, channel);
  if (key == 13 && !next_random(3)) player_stop();
}

static void check_quiet_box(const struct sight *sight, const char *when) {
  const int quiet = !sight->truth.sources && !sight->truth.tuners_held && !sight->truth.fault &&
    !sight->truth.silenced && sight->library.decoders == 1 && sight->library.windows == 1 &&
    !sight->library.channels && !sight->library.clocks && !sight->library.sound_pid &&
    !pretend_way_runs();
  if (!quiet) fprintf(stderr, "%s: sources=%d tuners=%d fault=%s decoders=%d windows=%d "
    "channels=%d clocks=%d sound=%d\n", when, sight->truth.sources, sight->truth.tuners_held,
    sight->truth.fault ? sight->truth.fault : "-", sight->library.decoders,
    sight->library.windows, sight->library.channels, sight->library.clocks,
    sight->library.sound_pid);
  expect(quiet, "nothing stays open");
}

static int corner_is_right(const struct sight *sight, int large, int corner) {
  const struct library_sight *library = &sight->library;
  const struct pip_rect rect = pip_window_rect(sight->view.pip.corner, 1920, 1080);
  const int is_placed = library->corner_on_top && library->corner_rect[0] == rect.x &&
    library->corner_rect[1] == rect.y && library->corner_rect[2] == rect.width &&
    library->corner_rect[3] == rect.height;
  const int is_fed = library->bands[0] == pretend_band_of(large) &&
    library->bands[1] == pretend_band_of(corner) && library->bands[0] != library->bands[1] &&
    library->codecs[0] == pretend_video_codec(large) &&
    library->codecs[1] == pretend_video_codec(corner);
  if (!is_placed || !is_fed) {
    fprintf(stderr, "corner %d,%d %dx%d top=%d bands=%d/%d codecs=%u/%u\n",
      library->corner_rect[0], library->corner_rect[1], library->corner_rect[2],
      library->corner_rect[3], library->corner_on_top, library->bands[0], library->bands[1],
      library->codecs[0], library->codecs[1]);
  }
  return is_placed && is_fed;
}

static void go_live(void) {
  player_play(PLAYER_LIVE, "tv-0");
  pass(4 * SECOND);
}

static struct sight green(void) {
  show_small(2);
  return pass(BOTH_COME_MS);
}

static void show_small(int item) {
  char name[PRETEND_ID_TEXT];
  pretend_name(PRETEND_LIVE, item, name);
  player_pip_show(name, 1);
}

static void show(int item) {
  char name[PRETEND_ID_TEXT];
  pretend_name(PRETEND_LIVE, item, name);
  player_play(PLAYER_LIVE, name);
}

static struct sight pass(int64_t milliseconds) {
  int stood_ms = 0;
  for (int64_t spent_ms = 0; spent_ms < milliseconds; spent_ms += 20) {
    pretend_sleep_ms(20);
    struct player_view view;
    player_read(&view);
    library_cover_is_drawn(!view.pip.window_picture);
    if (!view.pip.window_picture) player_pip_window_covered();
    else if (view.pip.beside) stood_ms += library_small_picture_stands() ? 20 : 0;
  }
  expect(stood_ms <= STOOD_LIMIT_MS, "the small picture is not shown while it stands");
  return look();
}

static struct sight look(void) {
  struct sight sight;
  player_read(&sight.view);
  pretend_player_look(&sight.truth);
  library_look(&sight.library);
  return sight;
}

static void both(const struct sight *sight, int large, int corner, int sounding,
  const char *when) {
  const struct library_sight *library = &sight->library;
  const int right = library->second && library->second_goes_on && library->main_goes_on &&
    library->large_pid == (large + 1) * 100 && library->corner_pid == (corner + 1) * 100 &&
    library->sound_pid == (sounding + 1) * 100 + 1 && library->sound_wired &&
    !library->fault && !library->muted && !library->see_through &&
    !sight->truth.silenced && sight->truth.tuners_held == 2 &&
    sight->view.pip.open && pretend_way_runs() == 1 && corner_is_right(sight, large, corner);
  if (!right) fprintf(stderr, "%s: second=%d goes=%d/%d large=%d corner=%d sound=%d wired=%d "
    "fault=%s silenced=%d tuners=%d open=%d\n", when, library->second, library->main_goes_on,
    library->second_goes_on, library->large_pid, library->corner_pid, library->sound_pid,
    library->sound_wired, library->fault ? library->fault : "-", sight->truth.silenced,
    sight->truth.tuners_held, sight->view.pip.open);
  expect(right, when);
}

static void alone(const struct sight *sight, int item, const char *when) {
  const struct library_sight *library = &sight->library;
  const int right = library->decoders == 1 && library->windows == 1 && !library->channels &&
    !library->clocks && library->large_pid == (item + 1) * 100 && library->sound_wired &&
    library->sound_pid == (item + 1) * 100 + 1 && !library->fault && !library->muted &&
    !library->see_through &&
    !sight->truth.silenced && sight->truth.moving && library->sync_is_whole &&
    sight->truth.tuners_held == 1 && !sight->view.pip.open &&
    !pretend_way_runs();
  if (!right) fprintf(stderr, "%s: decoders=%d windows=%d channels=%d clocks=%d large=%d "
    "sound=%d wired=%d fault=%s silenced=%d moving=%d tuners=%d open=%d\n", when,
    library->decoders, library->windows, library->channels, library->clocks, library->large_pid,
    library->sound_pid, library->sound_wired, library->fault ? library->fault : "-",
    sight->truth.silenced, sight->truth.moving, sight->truth.tuners_held, sight->view.pip.open);
  expect(right, when);
}

static int next_random(int limit) {
  random_state = random_state * 1103515245u + 12345u;
  return (int)(random_state >> 16) % limit;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  if (failures++ < SHOWN_LIMIT) fprintf(stderr, "  %s, not true: %s\n", running_test, what);
}

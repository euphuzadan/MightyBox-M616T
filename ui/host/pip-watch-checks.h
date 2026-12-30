#include "player_on_screen.h"

#define PIP_WATCH_BIG 2
#define PIP_WATCH_OTHER 7
#define PIP_WATCH_THIRD 9

enum pip_watch_end { PIP_WATCH_EXIT, PIP_WATCH_BY_PLAYER, PIP_WATCH_ENDS };

static struct player_view pip_watch_view;
static int pip_watch_pauses;

static void count_pip_watch_pause(int paused) {
  pip_watch_pauses++;
  (void)paused;
}

static void ignore_pip_show(int index, int corner) {
  (void)index;
  (void)corner;
}

static void offer_subtitles_everywhere(void) {
  static struct ui_channel channels[] = {
    {2, "ABC TV", "Now: ABC News at Seven", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {7, "7 Sydney", "Now: Home and Away", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {9, "9HD Sydney", "Now: A Current Affair", "", "", UI_DEFINITION_HD, AIRING(12, 30)},
  };
  const int count = (int)(sizeof channels / sizeof channels[0]);
  for (int i = 0; i < count; i++) channels[i].subtitles_offered = 1;
  ui_set_channels(channels, count);
}

static void tell_pip_watch_view(void) {
  player_on_screen_tell_choices(&pip_watch_view);
  player_on_screen_tell_live_pause(&pip_watch_view);
}

static void expect_live_pause_works(const char *when) {
  char check[200];
  tell_pip_watch_view();
  run_for(100);
  pip_watch_pauses = 0;
  skipped_seconds = 0;
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  snprintf(check, sizeof check, "phone under picture in picture: Pause works %s", when);
  expect(pip_watch_pauses == 1, check);
  ui_handle_key(UI_KEY_LEFT);
  snprintf(check, sizeof check, "phone under picture in picture: Skip back works %s", when);
  expect(skipped_seconds < 0, check);
  snprintf(check, sizeof check, "phone under picture in picture: no subtitles are offered %s", when);
  expect(!ui_subtitles_offered(), check);
}

static void open_pip_beside_live(void) {
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_GREEN);
  expect(ui_pip_open(), "phone under picture in picture: green opens the window");
  tell_pip_watch_view();
}

static void close_pip_beside_live(enum pip_watch_end end) {
  if (end == PIP_WATCH_EXIT) ui_handle_key(UI_KEY_EXIT);
  else ui_pip_sync(&(struct ui_pip_truth){0});
  expect(!ui_pip_open() && ui_watching(), "phone under picture in picture: the window closes");
}

static void watch_from_phone(int number) {
  expect(ui_watch_channel(number), "phone under picture in picture: the phone plays a channel");
  ui_player_update(UI_PLAYER_PLAYING, "");
  tell_pip_watch_view();
}

static void check_phone_under_pip(void) {
  const struct ui_pip_handlers pip = {ignore_pip_show, ignore_pip, ignore_pip_number,
    ignore_pip_number, ignore_pip};
  ui_set_pip_handlers(&pip);
  ui_set_player_handlers(ignore_play, ignore_stop, count_pip_watch_pause);
  ui_set_skip_handler(note_skip);
  offer_subtitles_everywhere();
  pip_watch_view = (struct player_view){.timeshift = {.ready = 1, .speed = 1,
    .buffered_seconds = 60}, .choices = {.count = 1, .stream_known = 1}, .wanted_speed = 1};
  if (!ui_stop_live()) ui_stop_watching();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  ui_watch_channel(PIP_WATCH_BIG);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect_live_pause_works("before the window opens");
  for (int turn = 0; turn < 2; turn++) {
    for (enum pip_watch_end end = 0; end < PIP_WATCH_ENDS; end++) {
      for (int watches = 0; watches < 3; watches++) {
        open_pip_beside_live();
        for (int i = 0; i < watches; i++) watch_from_phone(PIP_WATCH_BIG);
        close_pip_beside_live(end);
        expect_live_pause_works(watches ? "after the phone plays the big channel again"
          : "after a window with no phone");
      }
    }
    open_pip_beside_live();
    ui_handle_key(UI_KEY_OK);
    watch_from_phone(PIP_WATCH_OTHER);
    close_pip_beside_live(PIP_WATCH_EXIT);
    expect_live_pause_works("after the phone changes the channel in the window");
    watch_from_phone(PIP_WATCH_BIG);
    expect_live_pause_works("after the phone plays a channel with no window");
  }
  ui_stop_live();
  ui_set_pip_handlers(&(struct ui_pip_handlers){0});
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_player_set_timeshift(&(struct ui_timeshift){0});
  load_samples();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
}

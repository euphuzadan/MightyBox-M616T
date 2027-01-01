static int stopped_recording_index = -1;
static int clash_answers;

static void show_record_banner(void) {
  run_for(RECORD_PRESS_SETTLE_MS);
  ui_handle_key(UI_KEY_INFO);
}

static void press_record_key(void) {
  run_for(RECORD_PRESS_SETTLE_MS);
  ui_handle_key(UI_KEY_RECORD);
  run_for(300);
}

static struct ui_guide_event *watched_programme(void) {
  for (int i = 0; i < live_record_guide.event_count; i++) {
    if (live_record_events[i].id == 9007) return &live_record_events[i];
  }
  return NULL;
}

static void check_refused_recording(lv_display_t *display, const char *directory) {
  live_record_marks(0, 0);
  show_record_banner();
  expect(words_shown("Record"), "record: Record is offered");
  press_record_key();
  capture(display, directory, "rec-1-pressed");
  expect(hint_shown(lv_screen_active(), "Stop", "End recording"), "record: Stop after Record");
  live_record_marks(0, 0);
  run_for(300);
  capture(display, directory, "rec-2-refused");
  expect(!hint_shown(lv_screen_active(), "Stop", NULL), "record: no Stop after a refusal");
  expect(!ui_shows_channel_recording(10), "record: no red dot after a refusal");
  expect(words_shown("Record") && !words_shown("Record series"),
    "record: Record is offered again after a refusal");
}

static void check_accepted_recording(lv_display_t *display, const char *directory, int is_one_off) {
  run_for(6000);
  watched_programme()->flags = is_one_off ? UI_GUIDE_ONE_OFF : UI_GUIDE_HAS_SERIES;
  ui_set_guide(&live_record_guide);
  live_record_marks(0, 0);
  show_record_banner();
  press_record_key();
  live_record_marks(UI_GUIDE_RECORDING, 0);
  run_for(6000);
  show_record_banner();
  capture(display, directory, is_one_off ? "rec-3-film" : "rec-4-series");
  expect(ui_shows_channel_recording(10), "record: the red dot stays");
  expect(hint_shown(lv_screen_active(), "Stop", "End recording"), "record: Stop is offered");
  expect(words_shown("Record series") == !is_one_off, "record: a film has no Record series");
  live_record_marks(0, 0);
}

static void check_last_minute_recording(lv_display_t *display, const char *directory) {
  run_for(6000);
  live_record_marks(0, 0);
  show_clock(watched_programme()->stop - 30, 0);
  press_record_key();
  capture(display, directory, "rec-5-last-minute");
  expect(words_shown("Records from 8:08pm \xc2\xb7 The Project"),
    "record: the last minute says that the next programme records, and when");
  expect(!ui_shows_channel_recording(10), "record: no red dot before the next programme starts");
  run_for(6000);
  show_clock(SAMPLE_NOW, 0);
}

static void check_recording_before_live_guide(lv_display_t *display, const char *directory) {
  run_for(6000);
  live_record_guide.live = 0;
  ui_set_guide(&live_record_guide);
  live_record_marks(0, 0);
  const int before = guide_actions;
  press_record_key();
  capture(display, directory, "rec-6-before-live-guide");
  expect(guide_actions == before, "record: a press before the live guide waits");
  expect(ui_shows_channel_recording(10), "record: the red dot shows while the press waits");
  live_record_marks(0, 0);
  expect(ui_shows_channel_recording(10), "record: fresh marks keep the red dot of a waiting press");
  struct ui_guide_event *event = watched_programme();
  event->id = 9107;
  event->start += 29;
  live_record_guide.live = 1;
  ui_set_guide(&live_record_guide);
  expect(guide_actions == before + 1 && last_guide_action == UI_GUIDE_RECORD_LIVE &&
    last_guide_action_event == 9107, "record: the live guide sends the press with the new number");
  ui_set_guide(&live_record_guide);
  expect(guide_actions == before + 1, "record: the press is sent once");
  event->id = 9007;
  event->start -= 29;
  ui_set_guide(&live_record_guide);
  live_record_marks(0, 0);
  run_for(6000);
}

static void set_booked_marks(int now_state, int next_state, int next_series) {
  const struct ui_guide_mark booked[] = {
    {9007, (uint8_t)now_state, 0}, {9008, (uint8_t)next_state, (uint8_t)next_series},
  };
  const int skipped = now_state ? 0 : 1;
  ui_set_guide_marks(booked + skipped, 2 - skipped - (next_state ? 0 : 1));
}

static void return_to_live(void) {
  if (ui_watching()) return;
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  ui_player_update(UI_PLAYER_PLAYING, "");
}

static void start_booked_early(int next_series, int seconds_left) {
  return_to_live();
  run_for(6000);
  live_record_marks(0, 0);
  show_clock(watched_programme()->stop - seconds_left, 0);
  set_booked_marks(0, UI_GUIDE_RECORDING, next_series);
}

static void press_stop_key(void) {
  run_for(RECORD_PRESS_SETTLE_MS);
  ui_handle_key(UI_KEY_STOP);
  run_for(300);
}

static int label_box_cut(const char *text) {
  lv_obj_t *label = shown_label_with_text(lv_screen_active(), text);
  if (!label) return 1;
  for (lv_obj_t *at = label; lv_obj_get_parent(at); at = lv_obj_get_parent(at)) {
    lv_area_t inner;
    lv_area_t outer;
    lv_obj_get_coords(at, &inner);
    lv_obj_get_coords(lv_obj_get_parent(at), &outer);
    if (inner.y2 > outer.y2) return 1;
  }
  return 0;
}

static void check_booked_hint(lv_display_t *display, const char *directory) {
  start_booked_early(0, 120);
  show_record_banner();
  capture(display, directory, "rec-7-booked-banner");
  expect(hint_shown(lv_screen_active(), "Stop", "End recording"),
    "record: Stop is offered while the next programme already records");
  expect(words_shown("Recording \xc2\xb7 The Project"),
    "record: the banner names the next programme that already records");
  expect(!words_shown("Record"), "record: no Record hint next to End recording of the next programme");
  show_record_banner();
  run_for(1000);
  capture(display, directory, "rec-7b-booked-details");
  expect(words_shown("Gogglebox Australia"),
    "record: the details still name the programme on now");
}

static void check_booked_question(lv_display_t *display, const char *directory) {
  start_booked_early(0, 120);
  const int before = guide_actions;
  press_stop_key();
  capture(display, directory, "rec-8-booked-question");
  expect(ui_watching() && words_shown("End recording?") && words_shown("The Project"),
    "record: Stop asks first about a one-off that started early");
  expect(!label_box_cut("Back"), "record: the Back key in the question is not cut");
  press_stop_key();
  expect(ui_watching() && words_shown("End recording?") && guide_actions == before,
    "record: Stop inside the question does nothing");
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  expect(ui_watching() && !words_shown("End recording?") && guide_actions == before,
    "record: Keep recording closes the question and stops nothing");
  expect(hint_shown(lv_screen_active(), "Stop", "End recording"),
    "record: Stop is offered again after Keep recording");
  press_stop_key();
  expect(words_shown("End recording?"), "record: a second Stop asks again");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  expect(ui_watching() && !words_shown("End recording?") && guide_actions == before,
    "record: Back in the question keeps the recording");
  press_stop_key();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  expect(guide_actions == before + 1 && last_guide_action == UI_GUIDE_CANCEL &&
    last_guide_action_event == 9008, "record: End recording stops the next programme");
  expect(ui_watching() && !hint_shown(lv_screen_active(), "Stop", NULL) &&
    !ui_shows_channel_recording(10), "record: no Stop and no red dot after it stopped");
}

static void check_booked_series(lv_display_t *display, const char *directory) {
  start_booked_early(1, 120);
  const int before = guide_actions;
  show_record_banner();
  expect(words_shown("Recording \xc2\xb7 The Project"),
    "record: the banner names a series episode that already records");
  press_stop_key();
  capture(display, directory, "rec-9-booked-series");
  expect(words_shown("End this episode") && words_shown("End and cancel the series"),
    "record: a series episode that started early has both answers");
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  expect(guide_actions == before + 1 && last_guide_action == UI_GUIDE_STOP_AND_CANCEL_SERIES &&
    last_guide_action_event == 9008, "record: the series of the next programme is cancelled");
}

static void check_record_before_booked(void) {
  start_booked_early(0, 120);
  const int before = guide_actions;
  press_record_key();
  expect(guide_actions == before + 1 && last_guide_action == UI_GUIDE_RECORD_LIVE &&
    last_guide_action_event == 9007, "record: Record means the programme on now");
  set_booked_marks(0, UI_GUIDE_RECORDING, 0);
  run_for(300);
  expect(ui_shows_channel_recording(10) &&
    hint_shown(lv_screen_active(), "Stop", "End recording"),
    "record: a refused Record keeps the red dot of the next programme");
}

static void check_record_in_last_minute(void) {
  start_booked_early(0, 30);
  const int before = guide_actions;
  press_record_key();
  expect(guide_actions == before && words_shown("Recording \xc2\xb7 The Project") &&
    hint_shown(lv_screen_active(), "Stop", "End recording"),
    "record: a press in the last minute does not book the next programme again");
}

static void check_both_recording(lv_display_t *display, const char *directory) {
  start_booked_early(0, 120);
  set_booked_marks(UI_GUIDE_RECORDING, UI_GUIDE_RECORDING, 0);
  const int before = guide_actions;
  show_record_banner();
  expect(words_shown("Recording \xc2\xb7 Gogglebox Australia"),
    "record: the programme on now is named first when both record");
  press_stop_key();
  capture(display, directory, "rec-10-booked-both");
  expect(guide_actions == before + 1 && last_guide_action_event == 9007,
    "record: Stop stops the programme on now when both record");
  expect(ui_shows_channel_recording(10) && words_shown("Recording \xc2\xb7 The Project"),
    "record: the next programme stays named after the one on now stops");
  press_stop_key();
  expect(words_shown("End recording?") && guide_actions == before + 1,
    "record: the next Stop asks about the next programme");
  ui_handle_key(UI_KEY_OK);
  run_for(300);
}

static void check_booked_long_title(lv_display_t *display, const char *directory) {
  start_booked_early(0, 120);
  struct ui_guide_event *event = watched_programme();
  const uint32_t title = event->title;
  event->title = live_record_text_at(
    "The Great Australian Bake Off: Celebrity Christmas Special with a Very Long Name");
  ui_set_guide(&live_record_guide);
  set_booked_marks(0, UI_GUIDE_RECORDING, 0);
  show_record_banner();
  show_record_banner();
  run_for(1000);
  capture(display, directory, "rec-11-booked-long-title");
  event->title = title;
  ui_set_guide(&live_record_guide);
}

static void check_booked_not_started(void) {
  start_booked_early(0, 120);
  set_booked_marks(0, UI_GUIDE_SCHEDULED, 0);
  const int before = guide_actions;
  show_record_banner();
  run_for(1200);
  expect(!hint_shown(lv_screen_active(), "Stop", NULL) && words_shown("Record"),
    "record: no Stop before the booked programme records");
  press_stop_key();
  expect(!ui_watching() && !words_shown("End recording?") && guide_actions == before,
    "record: Stop leaves live TV before the booked programme records");
  return_to_live();
}

static void note_stopped_recording(enum ui_recording_action action, int index) {
  if (action == UI_RECORDING_STOP) stopped_recording_index = index;
}

static void show_earlier_recording(int running) {
  static struct ui_recording recordings[2];
  recordings[0] = (struct ui_recording){.title = "Harbour Patrol", .uuid = "other-channel",
    .channel_uuid = "chan-9", .recording_now = 1};
  recordings[1] = (struct ui_recording){.title = "Test Cricket", .uuid = "earlier",
    .channel_uuid = "chan-10", .recording_now = running};
  ui_set_recordings(recordings, 2);
  ui_set_channels((struct ui_channel[]){
    {.number = 9, .name = "9HD Sydney", .uuid = "chan-9", .recording_now = 1},
    {.number = 10, .name = "10 HD", .now = "Now: Gogglebox Australia", .uuid = "chan-10",
      .recording_now = running},
  }, 2);
}

static void check_earlier_recording(lv_display_t *display, const char *directory) {
  run_for(6000);
  live_record_marks(0, 0);
  show_clock(SAMPLE_NOW, 0);
  ui_set_recording_handler(note_stopped_recording);
  show_earlier_recording(1);
  const int before = guide_actions;
  show_record_banner();
  capture(display, directory, "rec-12-earlier-banner");
  expect(words_shown("Recording \xc2\xb7 Test Cricket") &&
    hint_shown(lv_screen_active(), "Stop", "End recording"),
    "record: the banner names a recording of the programme before this one");
  press_stop_key();
  capture(display, directory, "rec-13-earlier-question");
  expect(ui_watching() && words_shown("End recording?") && words_shown("Test Cricket"),
    "record: Stop asks about a recording of the programme before this one");
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  expect(ui_watching() && stopped_recording_index < 0, "record: Keep recording keeps it");
  press_stop_key();
  ui_watch_channel(10);
  run_for(300);
  expect(ui_watching() && !words_shown("End recording?"),
    "record: a channel from the web app or a voice closes the question");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  expect(!ui_watching(), "record: and the next Back opens the list");
  return_to_live();
  press_stop_key();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  expect(stopped_recording_index == 1 && guide_actions == before && ui_watching(),
    "record: End recording ends that recording and no other");
  expect(!hint_shown(lv_screen_active(), "Stop", NULL) && !ui_shows_channel_recording(10),
    "record: no Stop and no red dot after it ended");
  show_earlier_recording(0);
  press_stop_key();
  expect(!ui_watching() && !words_shown("End recording?"),
    "record: the next Stop leaves live TV, also while another channel records");
  return_to_live();
  ui_set_recording_handler(apply_recording_action);
  ui_set_recordings(sample_recordings, sample_recording_count);
}

static void open_stop_question(void) {
  ui_show_home();
  ui_watch_channel(10);
  ui_player_update(UI_PLAYER_PLAYING, "");
  show_earlier_recording(1);
  press_stop_key();
  expect(ui_watching() && words_shown("End recording?"), "sheets: the question is open");
}

static void expect_question_gone(const char *what) {
  char check[UI_LONG_TEXT];
  snprintf(check, sizeof check, "sheets: %s closes the question", what);
  expect(!words_shown("End recording?"), check);
}

static void check_question_over_another_channel(void) {
  open_stop_question();
  ui_zap_channel(-1);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect_question_gone("a channel up or down by voice");
  const int before = guide_actions;
  stopped_recording_index = -1;
  ui_handle_key(UI_KEY_STOP);
  expect(ui_watching() && !words_shown("End recording?") && guide_actions == before &&
    stopped_recording_index < 0, "sheets: a Stop meant for the question does nothing");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  expect(!ui_watching(), "sheets: the next Back opens the list");
}

static void check_question_over_a_recording(void) {
  open_stop_question();
  ui_watch_recording_from_web(1);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect_question_gone("a recording from the web app");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  expect(!ui_watching(), "sheets: the next Back stops the recording");
}

static void check_question_over_a_page(void) {
  static const enum ui_place places[] = {UI_PLACE_GUIDE, UI_PLACE_RECORDINGS, UI_PLACE_LIVE_TV};
  for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
    open_stop_question();
    ui_open_place(places[i]);
    expect_question_gone("a page from a voice or the web app");
    const int in_menu = ui_live_behind_menu();
    ui_handle_key(UI_KEY_STOP);
    expect(in_menu ? ui_live_behind_menu() : ui_watching(),
      "sheets: a Stop meant for the question does not end live TV behind a page");
    if (!in_menu) continue;
    press_stop_key();
    expect(!ui_live_behind_menu(), "sheets: a later Stop on the page ends live TV");
  }
}

static void check_sleep_timer_over_another_channel(void) {
  open_stop_question();
  ui_handle_key(UI_KEY_BACK);
  ui_open_sleep_timer();
  ui_watch_channel(9);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect(!ui_sleep_sheet_open(), "sheets: another channel closes the sleep timer");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  expect(!ui_watching(), "sheets: the next Back opens the list after the sleep timer");
}

static void note_clash_answer(enum ui_live_clash_answer answer, const char *other_uuid) {
  (void)other_uuid;
  clash_answers += answer == UI_LIVE_CLASH_DONT_RECORD;
}

static void check_no_tuner_over_another_channel(void) {
  open_stop_question();
  ui_handle_key(UI_KEY_BACK);
  ui_set_live_record_handlers(NULL, note_clash_answer);
  ui_show_live_record_clash(&(struct ui_live_record_clash){.channel_number = 10,
    .title = "Gogglebox Australia", .channel = "10 HD", .tuners = 4});
  pass_key_guard();
  ui_watch_channel(9);
  ui_player_update(UI_PLAYER_PLAYING, "");
  expect(words_shown("No tuner free") && !clash_answers,
    "sheets: No tuner free waits for its answer over another channel");
  ui_handle_key(UI_KEY_BACK);
  run_for(300);
  expect(ui_watching() && !words_shown("No tuner free") && clash_answers == 1,
    "sheets: and Back answers Don't record");
  ui_set_live_record_handlers(NULL, NULL);
}

static void check_question_about_an_ended_recording(void) {
  open_stop_question();
  show_earlier_recording(0);
  run_for(300);
  expect(ui_watching() && words_shown("End recording?"),
    "sheets: the question stays when its recording ends");
  stopped_recording_index = -1;
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  run_for(300);
  expect(ui_watching() && stopped_recording_index < 0 && !words_shown("Recording stopped"),
    "sheets: End recording says nothing about a recording that had ended");
}

static void check_sheets_left_behind(void) {
  run_for(6000);
  live_record_marks(0, 0);
  show_clock(SAMPLE_NOW, 0);
  ui_set_recording_handler(note_stopped_recording);
  check_question_over_another_channel();
  check_question_over_a_recording();
  check_question_over_a_page();
  check_sleep_timer_over_another_channel();
  check_no_tuner_over_another_channel();
  check_question_about_an_ended_recording();
  show_earlier_recording(0);
  ui_show_home();
  ui_watch_channel(10);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_set_recording_handler(apply_recording_action);
  ui_set_recordings(sample_recordings, sample_recording_count);
}

static void check_name_after_a_change(lv_display_t *display, const char *directory) {
  return_to_live();
  run_for(6000);
  live_record_marks(0, 0);
  show_record_banner();
  expect(words_shown("Now: Gogglebox Australia"), "banner: it names the programme on now");
  run_for(6000);
  show_clock(watched_programme()->stop + 20, 0);
  show_record_banner();
  capture(display, directory, "rec-14-after-a-change");
  expect(words_shown("Now: The Project") && !words_shown("Now: Gogglebox Australia"),
    "banner: it names the next programme after a change with no change of channel");
  run_for(6000);
  show_clock(SAMPLE_NOW, 0);
}

static void check_booked_recording(lv_display_t *display, const char *directory) {
  check_booked_hint(display, directory);
  check_booked_question(display, directory);
  check_booked_series(display, directory);
  check_record_before_booked();
  check_record_in_last_minute();
  check_both_recording(display, directory);
  check_booked_long_title(display, directory);
  check_booked_not_started();
  run_for(6000);
  live_record_marks(0, 0);
  show_clock(SAMPLE_NOW, 0);
}

static void check_recording_marks(lv_display_t *display, const char *directory) {
  static const struct ui_channel channels[] = {
    {9, "9HD Sydney", "Now: A Current Affair", "Next: The Block", "",
      UI_DEFINITION_HD, AIRING(12, 30)},
    {10, "10 HD", "Now: Gogglebox Australia", "Next: The Project", "",
      UI_DEFINITION_HD, AIRING(24, 60)},
  };
  const struct ui_audio_choices sound = {1, 0, 0, {"English"}, 1};
  build_live_record_guide();
  show_clock(SAMPLE_NOW, 0);
  ui_set_channel_filter(UI_CHANNEL_FILTER_ALL);
  ui_set_channels(channels, 2);
  ui_set_guide(&live_record_guide);
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_player_set_audio_choices(&sound);
  check_refused_recording(display, directory);
  check_accepted_recording(display, directory, 1);
  check_accepted_recording(display, directory, 0);
  check_last_minute_recording(display, directory);
  check_recording_before_live_guide(display, directory);
  check_booked_recording(display, directory);
  check_earlier_recording(display, directory);
  check_name_after_a_change(display, directory);
  check_sheets_left_behind();
  press(UI_KEY_STOP, 1);
}

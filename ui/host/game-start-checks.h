#define START_FRAME_MS 20
#define START_BLACK_FRAMES 2
#define START_CHIPS_AFTER_MS 250
#define START_FRAMES_LIMIT 400
#define START_FALL_MOST_PERCENT 32
#define START_FILE "/tmp/sda1/freetvbox/games/files/thwaite.nes"

static uint32_t start_refresh;
static int start_refresh_steps;
static int start_file_plays;
static int start_file_right;
static int start_file_plays_on_black;
static int start_file_quits;
static int start_file_drawn;
static int start_chips_noted;
static int start_covers_noted;
static int start_film;
static int start_film_frames;
static const char *start_directory;
static lv_display_t *start_display;

static int next_start_refresh(uint32_t *count) {
  *count = start_refresh;
  return 1;
}

static void note_start_stage(const char *game, const char *stage) {
  (void)game;
  start_chips_noted += !strcmp(stage, "CHIPS");
  start_covers_noted += !strcmp(stage, "COVER");
}

static int screen_is_plain(void) {
  const uint32_t *pixels = composed_frame();
  for (int i = 1; i < WIDTH * HEIGHT; i++) {
    if ((pixels[i] ^ pixels[0]) & 0xffffff) return 0;
  }
  return (pixels[0] & 0xffffff) == COLOUR_BG;
}

static void film_start_frame(void) {
  if (!start_film) return;
  char path[512];
  snprintf(path, sizeof path, "%s/start-%d-%04d.bmp", start_directory, start_film,
    start_film_frames++);
  write_bmp(path);
}

static void next_start_frame(void) {
  game_art_apply();
  start_refresh += (uint32_t)start_refresh_steps;
  motion_frame_pixels = 0;
  fake_ms += START_FRAME_MS * start_refresh_steps;
  lv_timer_handler();
  lv_refr_now(start_display);
  film_start_frame();
}

static void next_start_frames(int count) {
  for (int i = 0; i < count; i++) next_start_frame();
}

static void hold_decoder(int held) {
  __atomic_store_n(&art_decoder_held, held, __ATOMIC_RELEASE);
}

static void let_worker_finish(void) {
  const struct timespec pause = {0, 1000000};
  while (game_art_busy()) nanosleep(&pause, NULL);
}

static void wait_for_ready_cover(void) {
  const struct timespec pause = {0, 1000000};
  hold_decoder(0);
  while (!game_art_bytes_held()) {
    nanosleep(&pause, NULL);
    game_art_apply();
  }
}

static void open_games_list(void) {
  ui_set_games_menu(1);
  ui_open_place(UI_PLACE_GAMES);
  next_start_frames(10);
  start_chips_noted = 0;
  start_covers_noted = 0;
}

static void leave_start_game(void) {
  hold_decoder(0);
  if (ui_game_playing()) press(UI_KEY_EXIT, 1);
  next_start_frames(2);
  wait_for_art();
}

static void check_slow_start(int film) {
  open_games_list();
  hold_decoder(1);
  start_film = film;
  next_start_frames(film ? 10 : 0);
  press(UI_KEY_OK, 1);
  next_start_frames(START_BLACK_FRAMES);
  expect(ui_games_intro_open() && screen_is_plain(),
    "game start: two frames after OK the screen is black");
  press(UI_KEY_OK, 1);
  int black_frames = START_BLACK_FRAMES;
  while (black_frames < START_FRAMES_LIMIT && !start_chips_noted) {
    next_start_frame();
    black_frames++;
  }
  expect(black_frames * START_FRAME_MS <= START_CHIPS_AFTER_MS + 100,
    "game start: the chips start about 250 ms after the black");
  next_start_frames(25);
  expect(ui_game_load_chips_shown() == BRAND_CHIP_COUNT && !ui_game_intro_showing(),
    "game start: all chips show while the cover decodes");
  press(UI_KEY_OK, 1);
  wait_for_ready_cover();
  int frames = 0;
  while (!ui_game_intro_showing() && frames < START_FRAMES_LIMIT) {
    next_start_frame();
    frames++;
  }
  expect(frames * START_FRAME_MS <= 700, "game start: the chips leave soon after the cover is ready");
  expect(ui_game_intro_entering() && ui_game_intro_title_top() < 0,
    "game start: the entrance starts when the chips are gone");
  expect(start_covers_noted == 1, "game start: a second OK during the wait starts nothing");
  next_start_frames(film ? 110 : 60);
  start_film = 0;
  leave_start_game();
}

static void check_quick_start(void) {
  open_games_list();
  hold_decoder(1);
  press(UI_KEY_OK, 1);
  next_start_frames(4);
  wait_for_ready_cover();
  next_start_frame();
  expect(ui_game_intro_showing() && !start_chips_noted,
    "game start: a cover ready within 250 ms shows with no chips");
  leave_start_game();
}

static void check_back_in_wait(void) {
  open_games_list();
  hold_decoder(1);
  press(UI_KEY_OK, 1);
  next_start_frames(30);
  press(UI_KEY_BACK, 1);
  next_start_frames(3);
  expect(!ui_game_playing() && !ui_game_load_showing() && !screen_is_plain(),
    "game start: Back during the chips shows the games list");
  hold_decoder(0);
  wait_for_art();
  next_start_frames(20);
  expect(!ui_game_playing() && !game_art_bytes_held() && !start_covers_noted,
    "game start: a cover that arrives after Back shows nothing");
}

static void check_preloaded_start(int film) {
  ui_set_game_cover_preloader(game_art_preload);
  open_games_list();
  press(UI_KEY_DOWN, 1);
  __atomic_store_n(&art_decodes, 0, __ATOMIC_RELEASE);
  next_start_frames(10);
  expect(!__atomic_load_n(&art_decodes, __ATOMIC_ACQUIRE),
    "game start: a row passed quickly decodes nothing");
  next_start_frames(15);
  let_worker_finish();
  expect(__atomic_load_n(&art_decodes, __ATOMIC_ACQUIRE) == 2,
    "game start: a row that rests decodes its cover and nothing else");
  start_film = film;
  next_start_frames(film ? 10 : 0);
  press(UI_KEY_OK, 1);
  next_start_frame();
  expect(ui_game_intro_showing() && !ui_game_load_showing() && !start_chips_noted,
    "game start: OK on a rested row shows the cover in the next frame");
  next_start_frames(film ? 110 : 0);
  start_film = 0;
  leave_start_game();
  next_start_frames(30);
  let_worker_finish();
  press(UI_KEY_BACK, 1);
  next_start_frames(2);
  __atomic_store_n(&art_decodes, 0, __ATOMIC_RELEASE);
  ui_games_play_built_in(1);
  wait_for_ready_cover();
  expect(__atomic_load_n(&art_decodes, __ATOMIC_ACQUIRE) >= 2,
    "game start: leaving the list lets the decoded cover go");
  leave_start_game();
  ui_set_game_cover_preloader(NULL);
}

static void check_voice_start_over_preload(void) {
  ui_set_game_cover_preloader(game_art_preload);
  open_games_list();
  press(UI_KEY_DOWN, 1);
  next_start_frames(15);
  ui_games_play_built_in(4);
  wait_for_ready_cover();
  next_start_frames(60);
  expect(ui_game_intro_art_opa() == LV_OPA_COVER && game_art_bytes_held(),
    "game start: the rest timer of the list takes nothing from a game that started by voice");
  leave_start_game();
  ui_set_game_cover_preloader(NULL);
}

static const struct ui_game_file start_files[2] = {
  {.name = "Alter Ego", .path = "/tmp/sda1/freetvbox/games/files/alter.nes", .system = UI_GAME_NES},
  {.name = "Thwaite", .path = START_FILE, .system = UI_GAME_NES},
};

static void check_new_files_under_cover(int with_tip) {
  ui_set_game_cover_preloader(game_art_preload);
  open_games_list();
  press(UI_KEY_OK, 1);
  wait_for_ready_cover();
  next_start_frames(70);
  if (with_tip) press(UI_KEY_BLUE, 1);
  expect(ui_game_tip_showing() == with_tip, "game start: Blue opens the tip over the cover");
  const size_t held = game_art_bytes_held();
  for (int turn = 0; turn < 2; turn++) {
    ui_set_game_files(start_files, 1 + turn);
    next_start_frames(30);
  }
  const struct ui_game_art_request other = {3, SCREEN_WIDTH, SCREEN_HEIGHT, 50, 0};
  game_art_preload(&other);
  expect(game_art_bytes_held() >= held && ui_game_intro_art_opa() == LV_OPA_COVER,
    "game start: no preload frees the pictures of an open cover");
  lv_obj_invalidate(lv_screen_active());
  next_start_frame();
  leave_start_game();
  ui_set_game_files(NULL, 0);
  ui_set_game_cover_preloader(NULL);
}

static void check_preload_after_each_game(void) {
  for (int game = 0; game < GAME_ART_GAMES; game++) {
    ui_games_play_built_in(game);
    wait_for_ready_cover();
    next_start_frames(20);
    press(UI_KEY_OK, 1);
    next_start_frames(10);
    leave_start_game();
    __atomic_store_n(&art_decodes, 0, __ATOMIC_RELEASE);
    const struct ui_game_art_request request = {game, SCREEN_WIDTH, SCREEN_HEIGHT, 50, 0};
    game_art_preload(&request);
    let_worker_finish();
    expect(__atomic_load_n(&art_decodes, __ATOMIC_ACQUIRE) == 2,
      "game start: a preload works again after a game");
    game_art_preload(NULL);
    game_art_apply();
  }
}

static void check_title_fall(int game) {
  char what[128];
  ui_games_play_built_in(game);
  wait_for_ready_cover();
  __atomic_store_n(&art_decodes, 0, __ATOMIC_RELEASE);
  next_start_frame();
  const char *scene = ui_animation_scene();
  snprintf(what, sizeof what, "game start: the %s entrance is its own frame scene",
    art_game_names[game]);
  expect(scene && !strcmp(scene, "cover-entrance"), what);
  int moved = 0;
  int held = 0;
  int turned = 0;
  int first_fall = -1;
  int last_step = 0;
  uint64_t most = 0;
  int top = ui_game_intro_title_top();
  for (int frame = 1; frame * START_FRAME_MS <= 720; frame++) {
    next_start_frame();
    const int step = ui_game_intro_title_top() - top;
    top += step;
    if (first_fall < 0 && step <= 0) continue;
    if (first_fall < 0) first_fall = frame;
    moved += step > 0;
    held += step == 0;
    turned += step + 1 < last_step;
    last_step = step;
    if (frame * START_FRAME_MS > 300 && motion_frame_pixels > most) most = motion_frame_pixels;
  }
  const int percent = (int)(most * 100 / ((uint64_t)WIDTH * (uint64_t)HEIGHT));
  fprintf(stderr, "game start: %s title falls in %d steps from frame %d, last step %d px, "
    "most redrawn %d%% of the screen\n", art_game_names[game], moved, first_fall, last_step,
    percent);
  snprintf(what, sizeof what, "game start: the %s title moves down in every refresh of its fall",
    art_game_names[game]);
  expect(moved >= 20 && !held && !turned, what);
  snprintf(what, sizeof what, "game start: the %s fall redraws under %d%% of the screen a frame",
    art_game_names[game], START_FALL_MOST_PERCENT);
  expect(percent <= START_FALL_MOST_PERCENT, what);
  snprintf(what, sizeof what, "game start: no art decodes during the %s entrance",
    art_game_names[game]);
  expect(!__atomic_load_n(&art_decodes, __ATOMIC_ACQUIRE), what);
  next_start_frames(20);
  wait_for_art();
  snprintf(what, sizeof what, "game start: the play art of %s decodes after the entrance",
    art_game_names[game]);
  expect(__atomic_load_n(&art_decodes, __ATOMIC_ACQUIRE) > 0, what);
  leave_start_game();
}

static void check_no_still_refresh(int game) {
  ui_games_play_built_in(game);
  wait_for_ready_cover();
  next_start_frame();
  int still = 0;
  for (int frame = 1; frame <= 48; frame++) {
    next_start_frame();
    still += !motion_frame_pixels;
  }
  char what[128];
  snprintf(what, sizeof what, "game start: something moves in each refresh of the %s entrance (%d still)",
    art_game_names[game], still);
  expect(!still, what);
  leave_start_game();
}

static void check_late_frame(void) {
  ui_games_play_built_in(0);
  wait_for_ready_cover();
  next_start_frames(18);
  const int before = ui_game_intro_title_top();
  next_start_frame();
  const int one = ui_game_intro_title_top() - before;
  start_refresh_steps = 6;
  next_start_frame();
  start_refresh_steps = 1;
  const int late = ui_game_intro_title_top() - before - one;
  expect(late > 0 && late < one * 4, "game start: a late frame does not make the title jump");
  leave_start_game();
}

static void check_cut_covers_on_disk(void) {
  snprintf(art_cache_directory, sizeof art_cache_directory, "%s", start_directory);
  uint32_t *cut = malloc((size_t)(WIDTH * HEIGHT) * sizeof *cut);
  for (int turn = 0; turn < 2; turn++) {
    __atomic_store_n(&cover_layer_reads, 0, __ATOMIC_RELEASE);
    ui_games_play_built_in(2);
    wait_for_ready_cover();
    next_start_frames(70);
    if (turn) {
      expect(!__atomic_load_n(&cover_layer_reads, __ATOMIC_ACQUIRE), "game start: a cover that is cut on disk needs no decode");
      expect(cut && !memcmp(cut, composed_frame(), (size_t)(WIDTH * HEIGHT) * sizeof *cut),
        "game start: the cover from disk has the same pixels");
    } else if (cut) {
      memcpy(cut, composed_frame(), (size_t)(WIDTH * HEIGHT) * sizeof *cut);
    }
    leave_start_game();
    const struct timespec pause = {0, 10000000};
    char path[600];
    snprintf(path, sizeof path, "%s/cut-bricks-%d.cover", start_directory, WIDTH);
    for (int waited = 0; !turn && waited < 6000 && access(path, F_OK); waited++) {
      nanosleep(&pause, NULL);
    }
    if (!turn) wait_for_art();
  }
  free(cut);
  art_cache_directory[0] = 0;
}

static void note_start_file(const struct ui_game_file *file) {
  start_file_right += !strcmp(file->path, START_FILE);
  start_file_plays++;
  start_file_plays_on_black += screen_is_plain() || !(composed_frame()[0] & 0xffffff);
}

static void note_start_file_quit(void) {
  start_file_quits++;
}

static int start_file_is_drawn(void) {
  return start_file_drawn;
}

static void check_file_start(void) {
  static const struct ui_game_file files[1] = {
    {.name = "Thwaite", .path = START_FILE, .system = UI_GAME_NES},
  };
  const struct ui_games_handlers handlers = {note_start_file, ignore_game_pause,
    ignore_game_action, note_start_file_quit, ignore_game_key, ignore_game_best, ignore_game_sound,
    note_deleted_game, note_cleared_game, ignore_game_sound, ignore_game_pause, NULL, NULL, NULL,
    NULL, NULL};
  ui_set_games_handlers(&handlers);
  ui_set_game_file_ready(start_file_is_drawn);
  ui_set_game_files(files, 1);
  for (int slow = 0; slow < 2; slow++) {
    open_games_list();
    start_file_plays = 0;
    start_file_plays_on_black = 0;
    start_file_drawn = 0;
    ui_games_play_path(START_FILE);
    expect(!start_file_plays, "game start: OK on your own game does no slow work before a frame");
    next_start_frames(START_BLACK_FRAMES);
    expect(screen_is_plain(), "game start: your own game starts on black");
    next_start_frames(3);
    expect(start_file_plays == 1 && start_file_plays_on_black == 1,
      "game start: the emulator starts once, when the black shows");
    next_start_frames(slow ? 40 : 3);
    expect(!ui_game_file_showing(), "game start: the wait shows until the emulator draws");
    start_file_drawn = 1;
    next_start_frames(slow ? 40 : 1);
    expect(ui_game_file_showing() && !!start_chips_noted == slow,
      "game start: chips show only for a slow emulator");
    press(UI_KEY_EXIT, 1);
  }
  start_file_right = 0;
  ui_set_game_files(&start_files[1], 1);
  ui_games_play_path(START_FILE);
  ui_set_game_files(start_files, 2);
  next_start_frames(5);
  expect(start_file_right == 1, "game start: a new list during the black starts the chosen game");
  press(UI_KEY_EXIT, 1);
  ui_set_game_files(files, 1);
  start_file_quits = 0;
  start_file_drawn = 0;
  ui_games_play_path(START_FILE);
  next_start_frames(20);
  press(UI_KEY_BACK, 1);
  expect(!ui_game_playing() && start_file_quits == 1,
    "game start: Back during the wait closes your own game");
  start_file_plays = 0;
  ui_games_play_path(START_FILE);
  press(UI_KEY_BACK, 1);
  next_start_frames(10);
  expect(!ui_game_playing() && !start_file_plays,
    "game start: Back before the black shows starts no emulator");
  ui_games_play_path(START_FILE);
  next_start_frames(START_FRAMES_LIMIT);
  expect(ui_game_file_showing(), "game start: an emulator that draws nothing stops the wait after 5 s");
  press(UI_KEY_EXIT, 1);
  ui_set_game_file_ready(NULL);
  ui_set_game_files(NULL, 0);
}

static int check_game_start(lv_display_t *display, const char *directory) {
  start_display = display;
  start_directory = directory;
  start_refresh_steps = 1;
  art_waits_for_entrance = 1;
  use_games_with_art(directory);
  ui_set_game_refresh(next_start_refresh);
  ui_set_game_stage_note(note_start_stage);
  lv_display_add_event_cb(display, count_motion_frame, LV_EVENT_RENDER_START, NULL);
  const int film = getenv("FREETVBOX_GAME_START_FILM") != NULL;
  check_slow_start(film);
  check_preloaded_start(film ? 2 : 0);
  if (film) return failures ? 1 : 0;
  check_quick_start();
  check_back_in_wait();
  check_voice_start_over_preload();
  check_new_files_under_cover(0);
  check_new_files_under_cover(1);
  check_preload_after_each_game();
  for (int game = 0; game < GAME_ART_GAMES; game++) check_title_fall(game);
  for (int game = 0; game < GAME_ART_GAMES; game++) check_no_still_refresh(game);
  check_late_frame();
  check_cut_covers_on_disk();
  check_file_start();
  return failures ? 1 : 0;
}

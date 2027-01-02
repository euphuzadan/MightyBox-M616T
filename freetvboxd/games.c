#include "network_library.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include "xbox_start.h"
#include "board_switch.h"
#include "display_output.h"
#include "durable_save.h"
#include "game_art.h"
#include "game_art_cache.h"
#include "game_art_pack.h"
#include "game_art_pack_files.h"
#include "game_files.h"
#include "game_screen.h"
#include "game_session.h"
#include "game_sounds.h"
#include "game_sticks.h"
#include "games.h"
#include "game_times.h"
#include "games_runner.h"
#include "imagery.h"
#include "library.h"
#include "monotonic.h"
#include "outside_stream.h"
#include "pads.h"
#include "reset_now.h"
#include "schedule.h"
#include "settings.h"
#include "sound_output.h"
#include "usb_mounts.h"
#include "vsync.h"

#define SCORES_FILE "/tmp/sda1/freetvbox/games/scores.txt"
#define GAMES_FOLDER "/tmp/sda1/freetvbox/games"
#define SCAN_INTERVAL_MS 3000
#define SCORE_NAME_LIMIT 32
#define SCORE_LIMIT 48
#define SCORE_SAVE_DELAY_MS 1000
#define PLACE_LOST_MS 6000
#define GAME_ART_CUT_DIRECTORY GAME_ART_PACK_DIRECTORY "/cut"
#define COVER_BUILDS_AFTER_MS (5 * 60 * 1000)
#define COVER_BUILDS_CLEAR_SECONDS (10 * 60)
#define COVER_WRITE_REST_MS 150
#define IOPRIO_WHO_PROCESS 1
#define IOPRIO_IDLE (3 << 13)
#define LOWEST_PRIORITY 19
#define COVER_BUILDS_LEAST_FREE_BYTES (2ULL * 1024 * 1024 * 1024)

struct saved_score {
  char name[SCORE_NAME_LIMIT];
  int score;
};

static struct ui_game_file shown[UI_GAME_FILE_LIMIT];
static struct saved_score session_bests[SCORE_LIMIT];
static int session_best_count;
static pthread_mutex_t session_bests_lock = PTHREAD_MUTEX_INITIALIZER;
static int shown_count = -1;
static unsigned files_generation;
static int64_t next_scan_ms;
static int playing_file;
static enum game_system playing_system;
static int playing_paused;
static int playing_board;
static struct ui_board_place board_place;
static uint32_t board_events_seen;
static uint32_t *board_still;
static const struct {
  enum ui_game_system ui;
  enum game_system game;
} system_pairs[] = {
  {UI_GAME_NES, GAME_SYSTEM_NES}, {UI_GAME_GAME_BOY, GAME_SYSTEM_GB},
  {UI_GAME_GAME_BOY_COLOR, GAME_SYSTEM_GBC}, {UI_GAME_SUPER_NINTENDO, GAME_SYSTEM_SNES},
  {UI_GAME_GAME_BOY_ADVANCE, GAME_SYSTEM_GBA}, {UI_GAME_MEGA_DRIVE, GAME_SYSTEM_MEGA_DRIVE},
  {UI_GAME_MASTER_SYSTEM, GAME_SYSTEM_MASTER_SYSTEM}, {UI_GAME_GAME_GEAR, GAME_SYSTEM_GAME_GEAR},
  {UI_GAME_PLAYSTATION, GAME_SYSTEM_PLAYSTATION}, {UI_GAME_ATARI_2600, GAME_SYSTEM_ATARI_2600},
};
#define SYSTEM_PAIR_COUNT (sizeof system_pairs / sizeof system_pairs[0])

static void play_file(const struct ui_game_file *file);
static void pause_file(int paused);
static void restart_file(void);
static void quit_file(void);
static void press_file_key(enum ui_key key);
static void hold_pad_buttons(void);
static enum ui_game_place ui_place_of(enum game_place place);
static int start_board(const char *game, const struct ui_board_place *place, int best,
  unsigned hints_seen);
static int board_can_start(const char *game);
static uint32_t board_difficulty(void);
static void key_board(enum ui_key key, enum ui_board_key_change change, int sends_release);
static int board_key_code(enum ui_key key);
static void voice_skipped_board(void);
static int board_state(void *out, size_t size);
static void board_timing(struct ui_board_timing *timing);
static int board_event(uint32_t *events);
static void pause_board(int paused);
static void restart_board(int best);
static void next_stage_board(void);
static void quit_board(void);
static int board_snapshot(const uint32_t **pixels, int *width, int *height);
static void check_board(void);
static void save_best(const char *game, int best);
static void note_session_best(const char *game, int best);
static void fill_scores(FILE *file);
static int read_saved_scores(struct saved_score *scores);
static int session_best_named(const char *name);
static void play_sound(const char *event);
static void play_engine_sound(const struct ui_engine_sound *sound);
static int pack_detailed(void);
static void note_stage(const char *game, const char *stage);
static int may_build_covers(void);
static int may_check_art(void);
static int long_after_start(void);
static int box_is_busy(void);
static void put_disk_last(int last);
static void put_check_last(int last);
static void delete_file(const struct ui_game_file *file);
static void clear_progress(const struct ui_game_file *file);
static void scan(void);
static void load_bests(void);
static enum game_system game_system_of(enum ui_game_system system);
static enum ui_game_system ui_system_of(enum game_system system);

void games_start(void) {
  sound_output_start();
  const struct ui_games_handlers handlers = {play_file, pause_file, restart_file, quit_file,
    press_file_key, save_best, play_sound, delete_file,
    clear_progress, sound_output_music, sound_output_pause_music, game_art_load, game_art_drop,
    play_engine_sound, sound_output_cue, game_sounds_use};
  ui_set_games_handlers(&handlers);
  ui_file_controls(game_session_menu);
  ui_cheat_sink(game_session_cheats);
  ui_set_game_thumbs_loader(game_art_thumbs);
  const struct ui_board_handlers board_handlers = {start_board, key_board, board_state,
    board_event, pause_board, quit_board, board_snapshot, next_stage_board,
    game_art_load_backdrop, voice_skipped_board};
  ui_set_board_handlers(&board_handlers);
  ui_set_board_ready(board_can_start);
  ui_set_board_timing(board_timing);
  ui_set_game_cover_preloader(game_art_preload);
  ui_set_game_file_ready(game_session_drawn);
  ui_set_game_stage_note(note_stage);
  const struct game_art_source art = {imagery_decode_jpeg, game_art_pack_read_file,
    game_art_pack_ready, game_art_pack_present, ui_game_cover_holds_decode,
    GAME_ART_CUT_DIRECTORY, may_build_covers, ui_game_cover_size, put_disk_last, COVER_WRITE_REST_MS};
  const struct game_art_pack_checks checks = {may_check_art, put_check_last};
  long_after_start();
  game_art_pack_start(&checks);
  game_art_start(&art);
  const struct game_sounds_source sounds = {game_art_pack_present, pack_detailed,
    settings_game_cues, settings_announcer_american, game_art_pack_read_file,
    sound_output_use_pack};
  game_sounds_set_source(&sounds);
  game_sounds_start();
  const struct usb_mount_sources mounts = usb_mounts_of_box();
  game_sticks_start(&mounts, GAME_SAVES_DIRECTORY);
  load_bests();
}

static int game_rate_pending;
void games_poll(void) {
  ui_mt_tick();
  if (playing_file && game_session_failed()) {
    playing_file = 0;
    display_output_set_game_rate(0);
    ui_game_file_failed("This game stopped. The file may not work on MightyBox");
  }
  check_board();
  if (playing_file && game_rate_pending && game_session_drawn()) {
    unsigned rate = game_session_mhz();
    if (rate) {
      game_rate_pending = 0;
      display_output_set_game_rate(rate >= 49000 && rate <= 51000 ? 50 :
        rate >= 59000 && rate <= 61000 ? 60 : -1);
    }
  }
  if (playing_file) hold_pad_buttons();
  if (playing_file) ui_game_set_place(ui_place_of(game_session_place()));
  if (playing_file) game_session_release_due();
  const int64_t now = monotonic_ms();
  if (now < next_scan_ms) return;
  next_scan_ms = now + SCAN_INTERVAL_MS;
  scan();
}

void games_describe_json(char *out, size_t size) {
  game_status_json(games_playing_system(), playing_paused, out, size);
}

void games_close(void) {
  if (playing_file) quit_file();
  quit_board();
}

int games_files(const struct ui_game_file **files) {
  *files = shown;
  return shown_count > 0 ? shown_count : 0;
}

unsigned games_files_generation(void) {
  return files_generation;
}

int games_frame(struct game_frame *frame) {
  return playing_file && ui_game_file_showing() && game_session_frame(frame);
}

int games_board_playing(struct ui_board_place *place) {
  if (!playing_board) return 0;
  *place = board_place;
  return 1;
}

void games_board_refresh(uint32_t refresh) {
  if (playing_board) game_session_board_refresh(refresh);
}

int games_board_frame(struct game_board_frame *frame, uint32_t refresh, int (*keep_waiting)(void)) {
  return playing_board && game_session_board_frame(frame, refresh, keep_waiting);
}

void games_board_frame_done(void) {
  game_session_board_frame_done();
}

enum game_system games_playing_system(void) {
  return playing_file ? playing_system : GAME_SYSTEM_NONE;
}

int games_hold_key(enum ui_key key, int64_t until_ms) {
  return playing_file && game_session_hold_until(game_button_of(playing_system, key), until_ms);
}

void games_keep_key(enum ui_key key, int64_t until_ms) {
  if (!playing_file || games_hold_key(key, until_ms)) return;
  press_file_key(key);
  games_hold_key(key, until_ms);
}

void games_lift_key(enum ui_key key) {
  if (playing_file) game_session_lift(game_button_of(playing_system, key));
}

static void play_file(const struct ui_game_file *file) {
  const enum game_system system = game_system_of(file->system);
  if (reset_now_waiting() || game_session_start(file->path, system)) {
    ui_game_file_failed("This game cannot start");
    return;
  }
  playing_file = 1;
  playing_system = system;
  playing_paused = 0;
  game_rate_pending = 1;
}

static void pause_file(int paused) {
  playing_paused = paused;
  game_session_pause(paused);
}

static void restart_file(void) {
  game_session_restart();
}

static void quit_file(void) {
  playing_file = 0;
  const enum game_place place = game_session_stop();
  if (place == GAME_PLACE_LOST) ui_show_message_for(UI_PLACE_LOST_TEXT, PLACE_LOST_MS);
  display_output_set_game_rate(0);
  next_scan_ms = 0;
}

static void press_file_key(enum ui_key key) {
  game_session_press(game_button_of(playing_system, key));
}

static void hold_pad_buttons(void) {
  static unsigned seen;
  unsigned msg=game_quick_notice();
  if (msg!=seen) {
    seen=msg;
    const char *labels[]={"","Slot 1 saved","Slot 1 loaded","Slot 2 saved","Slot 2 loaded",
      "Save failed","Slot empty or incompatible","No more rewind history"};
    if ((msg&255)>0 && (msg&255)<8) {
      ui_file_result(labels[msg&255]);
      if (!playing_paused) ui_show_message_for(labels[msg&255],1300);
    }
  }
  const uint32_t pad_buttons = pads_game_buttons(1);
  if (ui_game_file_showing() && xbox_options_pressed(pad_buttons)) {
    game_session_hold(0,0);
    ui_open_file_options();
    pads_file_options_opened(1);
    return;
  }
  const unsigned controls = pad_buttons & 0x03f00000u;
  const uint32_t second = game_system_second_player(playing_system) ? pads_game_buttons(2) : 0;
  game_session_hold(controls ? controls : game_pad_buttons(playing_system, pad_buttons),
    game_pad_buttons(playing_system, second));
}

static enum ui_game_place ui_place_of(enum game_place place) {
  if (place == GAME_PLACE_SAVED) return UI_GAME_PLACE_SAVED;
  return place == GAME_PLACE_LOST ? UI_GAME_PLACE_LOST : UI_GAME_PLACE_UNKNOWN;
}

static int start_board(const char *game, const struct ui_board_place *place, int best,
  unsigned hints_seen) {
  if (playing_board) {
    restart_board(best);
    return 0;
  }
  if (reset_now_waiting() || playing_file || !board_can_start(game)) return 1;
  const char *art = game_art_pack_ready() ? game_art_pack_folder() : NULL;
  const uint32_t hints = (hints_seen & UI_BOARD_HINT_SHIFT ? GAME_BOARD_HINT_SHIFT : 0) |
    (hints_seen & UI_BOARD_ANNOUNCER ? GAME_BOARD_ANNOUNCER : 0);
  const uint32_t difficulty = board_difficulty();
  if (game_session_start_board(game, place->width, place->height, best, hints, difficulty, art)) {
    return 1;
  }
  playing_board = 1;
  board_place = *place;
  board_events_seen = 0;
  return 0;
}

static int board_can_start(const char *game) {
  return !board_switch_lvgl_chosen(BOARD_SWITCH_FOLDER, game) && vsync_steady_50hz();
}

static uint32_t board_difficulty(void) {
  const struct game_players players = game_players();
  if (players.count == GAME_PLAYERS_MOST) return game_players_pack(&players);
  return (uint32_t)settings_game_difficulty();
}

static void key_board(enum ui_key key, enum ui_board_key_change change, int sends_release) {
  const int code = board_key_code(key);
  if (!playing_board || code < 0) return;
  const uint32_t flags = (change == UI_BOARD_KEY_RELEASED ? GAME_BOARD_KEY_RELEASED : 0) |
    (change == UI_BOARD_KEY_HELD ? GAME_BOARD_KEY_HELD : 0) |
    (sends_release ? GAME_BOARD_KEY_SENDS_RELEASE : 0);
  game_session_board_key((uint32_t)code | flags);
}

static void voice_skipped_board(void) {
  if (playing_board) game_session_board_key(GAME_BOARD_KEY_VOICE_SKIPPED);
}

static int board_key_code(enum ui_key key) {
  if (key == UI_KEY_OK) return GAME_BOARD_KEY_OK;
  if (key == UI_KEY_LEFT) return GAME_BOARD_KEY_LEFT;
  if (key == UI_KEY_RIGHT) return GAME_BOARD_KEY_RIGHT;
  if (key == UI_KEY_UP) return GAME_BOARD_KEY_UP;
  return key == UI_KEY_DOWN ? GAME_BOARD_KEY_DOWN : -1;
}

static int board_state(void *out, size_t size) {
  return playing_board && game_session_board_state(out, size);
}

static void board_timing(struct ui_board_timing *timing) {
  if (playing_board) game_session_board_timing(&timing->refreshes, &timing->keys_waiting);
}

static int board_event(uint32_t *events) {
  return playing_board && game_session_board_events(&board_events_seen, events);
}

static void pause_board(int paused) {
  if (playing_board) game_session_pause(paused);
}

static void restart_board(int best) {
  if (!playing_board) return;
  game_session_board_best(best);
  game_session_board_difficulty(board_difficulty());
  board_events_seen = game_session_board_events_written();
  game_session_restart();
}

static void next_stage_board(void) {
  if (playing_board) game_session_next_stage();
}

static void quit_board(void) {
  if (!playing_board) return;
  playing_board = 0;
  game_session_stop();
  free(board_still);
  board_still = NULL;
}

static int board_snapshot(const uint32_t **pixels, int *width, int *height) {
  struct game_board_frame frame;
  if (!playing_board || !game_session_board_newest(&frame)) return 0;
  const size_t count = (size_t)frame.width * (size_t)frame.height;
  uint32_t *still = malloc(count * sizeof still[0]);
  if (still) memcpy(still, frame.pixels, count * sizeof still[0]);
  game_session_board_frame_done();
  if (!still) return 0;
  free(board_still);
  board_still = still;
  *pixels = board_still;
  *width = frame.width;
  *height = frame.height;
  return 1;
}

static void check_board(void) {
  if (!playing_board) return;
  if (game_session_board_drawn()) ui_games_board_frame_ready();
  game_session_board_refresh(vsync_count());
  const int stalled = game_session_board_stalled();
  if (stalled) game_session_kill();
  if (!stalled && !game_session_failed()) return;
  printf("FREETVBOXD GAME BOARD FAILED STALLED=%d\n", stalled);
  ui_game_file_failed("This game stopped");
  quit_board();
}

static void save_best(const char *game, int best) {
  pthread_mutex_lock(&session_bests_lock);
  note_session_best(game, best);
  pthread_mutex_unlock(&session_bests_lock);
  durable_save_later(SCORES_FILE, fill_scores, SCORE_SAVE_DELAY_MS);
}

static void note_session_best(const char *game, int best) {
  for (int i = 0; i < session_best_count; i++) {
    if (strcmp(session_bests[i].name, game)) continue;
    session_bests[i].score = best;
    return;
  }
  if (session_best_count == SCORE_LIMIT) return;
  struct saved_score *added = &session_bests[session_best_count++];
  snprintf(added->name, sizeof added->name, "%s", game);
  added->score = best;
}

static void fill_scores(FILE *file) {
  struct saved_score saved[SCORE_LIMIT];
  const int saved_count = read_saved_scores(saved);
  mkdir(GAMES_FOLDER, 0755);
  pthread_mutex_lock(&session_bests_lock);
  for (int i = 0; i < saved_count; i++) {
    if (!session_best_named(saved[i].name)) fprintf(file, "%s=%d\n", saved[i].name, saved[i].score);
  }
  for (int i = 0; i < session_best_count; i++) {
    fprintf(file, "%s=%d\n", session_bests[i].name, session_bests[i].score);
  }
  pthread_mutex_unlock(&session_bests_lock);
}

static int read_saved_scores(struct saved_score *scores) {
  FILE *file = fopen(SCORES_FILE, "r");
  if (!file) return 0;
  int count = 0;
  while (count < SCORE_LIMIT &&
    fscanf(file, "%31[^=]=%d\n", scores[count].name, &scores[count].score) == 2) count++;
  fclose(file);
  return count;
}

static int session_best_named(const char *name) {
  for (int i = 0; i < session_best_count; i++) {
    if (!strcmp(session_bests[i].name, name)) return 1;
  }
  return 0;
}

static void play_sound(const char *event) {
  sound_output_play(event);
}

static void play_engine_sound(const struct ui_engine_sound *sound) {
  const struct sound_engine_drive drive = {sound->rev, sound->load, sound->squeal};
  sound_output_engine(&drive);
}

static int pack_detailed(void) {
  return !settings_game_simple();
}

static int may_build_covers(void) {
  if (!may_check_art()) return 0;
  mkdir(GAME_ART_CUT_DIRECTORY, 0755);
  return game_art_cache_has_room(GAME_ART_CUT_DIRECTORY, COVER_BUILDS_LEAST_FREE_BYTES);
}

static int may_check_art(void) {
  return long_after_start() && !box_is_busy();
}

static int long_after_start(void) {
  static int64_t first_asked_ms;
  const int64_t now = monotonic_ms();
  if (!first_asked_ms) first_asked_ms = now;
  return now - first_asked_ms >= COVER_BUILDS_AFTER_MS;
}

static int box_is_busy(void) {
  return ui_game_playing() || ui_shows_video() || outside_stream_active() ||
    library_recordings_now() ||
    schedule_recording_due((int64_t)time(NULL), COVER_BUILDS_CLEAR_SECONDS);
}

static void put_disk_last(int last) {
  syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, last ? IOPRIO_IDLE : 0);
}

static void put_check_last(int last) {
  put_disk_last(last);
  setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), last ? LOWEST_PRIORITY : 0);
}

static void note_stage(const char *game, const char *stage) {
  printf("FREETVBOXD GAME START STAGE=%s GAME=%s AT_MS=%lld\n", stage, game,
    (long long)monotonic_ms());
}

static void delete_file(const struct ui_game_file *file) {
  if (file->on_usb) return;
  const char *slash = strrchr(file->path, '/');
  const char *file_name = slash ? slash + 1 : file->path;
  const int deleted = game_file_delete(GAME_FILES_DIRECTORY, GAME_SAVES_DIRECTORY, file_name);
  printf("FREETVBOXD GAMES DELETE RESULT=%d\n", deleted);
  scan();
}

static void clear_progress(const struct ui_game_file *file) {
  if (playing_file) return;
  const char *slash = strrchr(file->path, '/');
  const char *file_name = slash ? slash + 1 : file->path;
  const int cleared = game_file_clear_progress(GAME_SAVES_DIRECTORY, file_name);
  printf("FREETVBOXD GAMES CLEAR PROGRESS RESULT=%d\n", cleared);
  scan();
}

static void scan(void) {
  static struct game_file_entry own[UI_GAME_FILE_LIMIT];
  static struct game_stick_file found[UI_GAME_FILE_LIMIT];
  const char *const folder[] = {GAME_FILES_DIRECTORY};
  const int on_usb[] = {0};
  int usb_folders = 0;
  int count = game_files_scan(folder, on_usb, 1, GAME_SAVES_DIRECTORY, own, UI_GAME_FILE_LIMIT);
  for (int i = 0; i < count; i++) {
    found[i] = (struct game_stick_file){own[i], game_added_time(own[i].path)};
  }
  count += game_sticks_read(found + count, UI_GAME_FILE_LIMIT - count, &usb_folders);
  game_sticks_ask();
  qsort(found, (size_t)count, sizeof found[0], game_file_compare);
  static struct ui_game_file files[UI_GAME_FILE_LIMIT];
  memset(files, 0, sizeof files);
  for (int i = 0; i < count; i++) {
    const struct game_file_entry *entry = &found[i].entry;
    snprintf(files[i].name, sizeof files[i].name, "%s", entry->name);
    snprintf(files[i].path, sizeof files[i].path, "%s", entry->path);
    files[i].system = ui_system_of(entry->system);
    files[i].on_usb = entry->on_usb;
    files[i].saved = entry->saved;
    files[i].progress = entry->progress;
    files[i].last_played = game_last_played_time(entry->path, GAME_SAVES_DIRECTORY);
    files[i].added = found[i].added;
  }
  const int changed = count != shown_count || memcmp(files, shown, sizeof files[0] * (size_t)count);
  if (!changed) return;
  memcpy(shown, files, sizeof files[0] * (size_t)count);
  shown_count = count;
  files_generation++;
  printf("FREETVBOXD GAMES FILES COUNT=%d USB_FOLDERS=%d\n", count, usb_folders);
  ui_set_game_files(files, count);
}

static void load_bests(void) {
  FILE *file = fopen(SCORES_FILE, "r");
  if (!file) return;
  char name[SCORE_NAME_LIMIT];
  int best = 0;
  while (fscanf(file, "%31[^=]=%d\n", name, &best) == 2) ui_set_game_best(name, best);
  fclose(file);
}

static enum game_system game_system_of(enum ui_game_system system) {
  for (size_t i = 0; i < SYSTEM_PAIR_COUNT; i++) {
    if (system_pairs[i].ui == system) return system_pairs[i].game;
  }
  return GAME_SYSTEM_NONE;
}

static enum ui_game_system ui_system_of(enum game_system system) {
  for (size_t i = 0; i < SYSTEM_PAIR_COUNT; i++) {
    if (system_pairs[i].game == system) return system_pairs[i].ui;
  }
  return UI_GAME_NES;
}

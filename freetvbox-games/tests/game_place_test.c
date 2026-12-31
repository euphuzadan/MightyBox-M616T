#define main runner_main
#include "../freetvbox-games.c"
#undef main
#include <sys/stat.h>

#define SAVES "build/tests/game-place"
#define PLACE_FILE SAVES "/game.nes.state"

static int failures;
static uint8_t place_now;
static size_t place_size = 1;

static void test_saved_and_lost(void);
static void test_new_command_forgets(void);
static void test_close(void);
static void test_close_during_save(void);
static void command(struct game_shared *shared, enum game_command wanted);
static void open_saves(int writable);
static int saved_place(void);
static size_t stand_in_size(void);
static int stand_in_save(uint8_t *out, size_t size);
static const uint8_t *stand_in_battery(size_t *size);
static void stand_in_reset(void);
static void expect(int condition, const char *what);

static struct game_shared shared_memory;
static const struct game_core core = {.state_size = stand_in_size, .save_state = stand_in_save,
  .battery = stand_in_battery, .reset = stand_in_reset};
static const struct runner_options options = {.game = "game.nes", .system = "nes", .saves = SAVES};

int main(void) {
  test_saved_and_lost();
  test_new_command_forgets();
  test_close();
  test_close_during_save();
  open_saves(1);
  if (failures) return 1;
  printf("game_place_test: ok\n");
  return 0;
}

int board_play(const char *game, const char *art_directory, struct game_shared *shared,
  volatile sig_atomic_t *stop) {
  (void)game;
  (void)art_directory;
  (void)shared;
  (void)stop;
  return 0;
}

static void test_saved_and_lost(void) {
  struct game_shared *shared = &shared_memory;
  for (int turn = 0; turn < 2; turn++) {
    open_saves(1);
    place_now = (uint8_t)(10 + turn);
    command(shared, GAME_COMMAND_PAUSE);
    expect(game_place_now(shared) == GAME_PLACE_SAVED && saved_place() == place_now,
      "a pause that saves says so");
    command(shared, GAME_COMMAND_RUN);
    place_now = 99;
    open_saves(0);
    command(shared, GAME_COMMAND_PAUSE);
    expect(game_place_now(shared) == GAME_PLACE_LOST, "a refused save says that it is lost");
    open_saves(1);
    expect(saved_place() == 10 + turn, "and the older place stays");
    command(shared, GAME_COMMAND_RUN);
    place_size = 0;
    command(shared, GAME_COMMAND_PAUSE);
    expect(game_place_now(shared) == GAME_PLACE_LOST, "a game with no place to save says so");
    place_size = 1;
    command(shared, GAME_COMMAND_RUN);
  }
}

static void test_new_command_forgets(void) {
  struct game_shared *shared = &shared_memory;
  command(shared, GAME_COMMAND_PAUSE);
  expect(game_place_now(shared) == GAME_PLACE_SAVED, "saved at the pause");
  shared->command = GAME_COMMAND_RUN;
  shared->command_serial++;
  expect(game_place_now(shared) == GAME_PLACE_UNKNOWN, "a game that goes on has no saved place");
  handle_command(&core, shared, &options);
  shared->command = GAME_COMMAND_PAUSE;
  shared->command_serial++;
  expect(game_place_now(shared) == GAME_PLACE_UNKNOWN, "a pause says nothing before its save");
}

static void test_close(void) {
  static struct game_shared shared;
  shared.state = GAME_STATE_STARTING;
  shared.command_serial = 1;
  expect(game_place_after_close(&shared, 0) == GAME_PLACE_UNKNOWN,
    "a game that never ran lost nothing");
  shared.state = GAME_STATE_RUNNING;
  shared.command_serial = 5;
  expect(game_place_after_close(&shared, 0) == GAME_PLACE_LOST,
    "a game that ran and was killed lost its place");
  shared.handled_serial = 5;
  game_place_note(&shared, 1);
  expect(game_place_after_close(&shared, 0) == GAME_PLACE_LOST,
    "a failed save at the close is lost");
  game_place_note(&shared, 0);
  expect(game_place_after_close(&shared, 0) == GAME_PLACE_SAVED,
    "a save at the close that works is saved");
}

static void test_close_during_save(void) {
  for (int close_fails = 0; close_fails < 2; close_fails++) {
    static struct game_shared shared;
    shared.state = GAME_STATE_PAUSED;
    shared.command_serial = 7;
    shared.handled_serial = 6;
    shared.saved_serial = 0;
    game_place_note(&shared, 0);
    expect(game_place_after_close(&shared, 0) == GAME_PLACE_LOST,
      "an older save of a game that went on is no saved place");
    if (close_fails) shared.handled_serial = 7;
    if (close_fails) game_place_note(&shared, 1);
    expect(game_place_after_close(&shared, 1) == GAME_PLACE_SAVED,
      "a save of the pause that ends after Exit counts");
  }
}

static void command(struct game_shared *shared, enum game_command wanted) {
  shared->command = wanted;
  shared->command_serial++;
  handle_command(&core, shared, &options);
}

static void open_saves(int writable) {
  mkdir(SAVES, 0755);
  chmod(SAVES, writable ? 0755 : 0555);
}

static int saved_place(void) {
  size_t size = 0;
  uint8_t *saved = read_whole(PLACE_FILE, &size);
  const int place = saved ? saved[0] : -1;
  free(saved);
  return place;
}

static size_t stand_in_size(void) {
  return place_size;
}

static int stand_in_save(uint8_t *out, size_t size) {
  (void)size;
  out[0] = place_now;
  return 0;
}

static const uint8_t *stand_in_battery(size_t *size) {
  *size = 0;
  return NULL;
}

static void stand_in_reset(void) {}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL game_place_test: %s\n", what);
  failures++;
}

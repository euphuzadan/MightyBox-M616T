#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "game_art_pack.h"
#include "game_art_pack_files.h"
#include "settings.h"

#define PATH_TEXT 300
#define OLD_PACK GAME_ART_PACK_ROOT "/game-art-0ld0ld00"
#define TORN_PACK GAME_ART_PACK_ROOT "/game-art-t0rnt0rn"
#define NEXT_PACK "game-art-ne87ne87"

const struct kit_spec game_art_kit_spec = {"freetvbox-game-art", GAME_ART_PACK_TAG,
  "game-art.json", "game-art.sig", NULL, 0, GAME_ART_PACK_FILE_BYTES_LIMIT, 1};

static int failures;
static int idle(void);
static void take_turns(int last);
static const struct game_art_pack_checks checks = {idle, take_turns};
static enum kit_state state = KIT_MISSING;
static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;

static void start_on_previous_pack(void);
static void start_after_a_game_on_previous(void);
static void start_with_damaged_own_pack(void);
static void own_pack_arrives_without_a_game(void);
static void run_apart(void (*scenario)(void));
static void wait_until_gone(const char *path);
static void wait_until_failed(void);
static void make_pack(const char *folder, const char *tag);
static void copy_file(const char *from, const char *to);
static void damage_file(const char *path);
static int reads(int index);
static int exists(const char *path);
static void set_state(enum kit_state next);
static enum kit_state state_now(void);
static void expect(int condition, const char *what);

int main(void) {
  kit_remove_tree(GAME_ART_PACK_ROOT);
  mkdir(GAME_ART_PACK_ROOT, 0755);
  make_pack(OLD_PACK, "game-art-0ld0ld00");
  make_pack(TORN_PACK, "another tag");
  run_apart(start_on_previous_pack);
  run_apart(start_after_a_game_on_previous);
  make_pack(OLD_PACK, "game-art-0ld0ld00");
  run_apart(start_with_damaged_own_pack);
  run_apart(own_pack_arrives_without_a_game);
  kit_remove_tree(GAME_ART_PACK_ROOT);
  printf(failures ? "game_art_pack_test: %d failures\n" : "game_art_pack_test: ok\n", failures);
  return failures != 0;
}

static void start_on_previous_pack(void) {
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(game_art_pack_present() && game_art_pack_ready(),
    "games are painted with the previous pack before the own pack is there");
  expect(reads(1), "a file that did not change reads from the previous pack");
  expect(!reads(0), "a file that changed between the packs is not used");
  expect(game_art_pack_present() && reads(1), "the other files stay in use after that");
  set_state(KIT_FAILED);
  sleep(2);
  expect(exists(OLD_PACK) && reads(1), "a failed download leaves the previous pack in place");
  expect(!strcmp(game_art_pack_folder(), OLD_PACK), "a game starts on the previous folder");
  expect(!game_art_pack_prefetch(NEXT_PACK), "the pack of the next version is fetched");
  copy_file(GAME_ART_PACK_HOST_DIRECTORY, GAME_ART_PACK_DIRECTORY);
  set_state(KIT_READY);
  expect(!strcmp(game_art_pack_folder(), GAME_ART_PACK_DIRECTORY) && reads(0),
    "the own pack is used as soon as it is ready");
  sleep(4);
  expect(exists(OLD_PACK), "the folder of a game that started on it stays in this run");
}

static void start_after_a_game_on_previous(void) {
  set_state(KIT_READY);
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(!strcmp(game_art_pack_folder(), GAME_ART_PACK_DIRECTORY), "the own pack is in use");
  expect(exists(OLD_PACK), "nothing goes at the start itself");
  wait_until_gone(OLD_PACK);
  expect(!exists(OLD_PACK) && !exists(TORN_PACK), "the other packs go at the next start");
  expect(exists(GAME_ART_PACK_DIRECTORY) && reads(0) && reads(1), "the games stay painted");
}

static void start_with_damaged_own_pack(void) {
  char path[PATH_TEXT];
  const int last = GAME_ART_PACK_FILE_COUNT - 1;
  snprintf(path, sizeof path, "%s/%s", GAME_ART_PACK_DIRECTORY, game_art_pack_files[last].name);
  damage_file(path);
  set_state(KIT_READY);
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  wait_until_failed();
  expect(state_now() == KIT_FAILED, "a damaged own pack is found without a game");
  expect(exists(GAME_ART_PACK_DIRECTORY) && reads(2), "its good files stay in use");
  expect(exists(OLD_PACK), "the previous pack stays while the own pack is damaged");
  expect(!strcmp(game_art_pack_folder(), GAME_ART_PACK_DIRECTORY),
    "a game starts on the own pack, which has the other files");
  expect(!reads(last), "the damaged file is not used");
  kit_remove_tree(GAME_ART_PACK_DIRECTORY);
}

static void own_pack_arrives_without_a_game(void) {
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(!game_art_pack_prefetch(NEXT_PACK), "the pack of the next version is fetched");
  copy_file(GAME_ART_PACK_HOST_DIRECTORY, GAME_ART_PACK_DIRECTORY);
  set_state(KIT_READY);
  wait_until_gone(OLD_PACK);
  expect(!exists(OLD_PACK), "with no game on it the previous pack goes in the same run");
  expect(exists(GAME_ART_PACK_ROOT "/" NEXT_PACK), "the pack of the next version stays");
}

static void run_apart(void (*scenario)(void)) {
  fflush(stdout);
  const pid_t child = fork();
  if (!child) {
    failures = 0;
    scenario();
    fflush(stdout);
    _exit(failures);
  }
  int status = 0;
  waitpid(child, &status, 0);
  failures += WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static void wait_until_gone(const char *path) {
  for (int i = 0; i < 150 && exists(path); i++) usleep(100000);
  usleep(300000);
}

static void wait_until_failed(void) {
  for (int i = 0; i < 600 && state_now() != KIT_FAILED; i++) usleep(100000);
}

static void damage_file(const char *path) {
  FILE *file = fopen(path, "r+");
  if (!file) return;
  fputc('x', file);
  fclose(file);
}

static void make_pack(const char *folder, const char *tag) {
  char path[PATH_TEXT];
  mkdir(folder, 0755);
  snprintf(path, sizeof path, "%s/kit.tag", folder);
  FILE *file = fopen(path, "w");
  fprintf(file, "%s\n", tag);
  fclose(file);
  snprintf(path, sizeof path, "%s/%s", folder, game_art_pack_files[0].name);
  file = fopen(path, "w");
  fprintf(file, "changed\n");
  fclose(file);
  char from[PATH_TEXT];
  snprintf(from, sizeof from, "%s/%s", GAME_ART_PACK_HOST_DIRECTORY, game_art_pack_files[1].name);
  copy_file(from, folder);
}

static void copy_file(const char *from, const char *to) {
  mkdir(to, 0755);
  char command[2 * PATH_TEXT + 20];
  struct stat found;
  const int folder = !stat(from, &found) && S_ISDIR(found.st_mode);
  snprintf(command, sizeof command, "cp -R '%s'%s '%s'/", from, folder ? "/." : "", to);
  expect(!system(command), "the test files are copied");
}

static int reads(int index) {
  size_t size = 0;
  unsigned char *bytes = game_art_pack_read_file(game_art_pack_files[index].name, &size);
  const int whole = bytes && size == (size_t)game_art_pack_files[index].bytes;
  free(bytes);
  return whole;
}

static int exists(const char *path) {
  return !access(path, F_OK);
}

static void set_state(enum kit_state next) {
  pthread_mutex_lock(&state_lock);
  state = next;
  pthread_mutex_unlock(&state_lock);
}

static int idle(void) {
  return 1;
}

static void take_turns(int last) {
  (void)last;
}

int settings_game_simple(void) {
  return 0;
}

void kit_start(struct kit_download *download) {
  (void)download;
}

void kit_request(struct kit_download *download) {
  (void)download;
}

enum kit_state kit_state(struct kit_download *download) {
  (void)download;
  return state_now();
}

static enum kit_state state_now(void) {
  pthread_mutex_lock(&state_lock);
  const enum kit_state now = state;
  pthread_mutex_unlock(&state_lock);
  return now;
}

int kit_install_now(struct kit_download *download) {
  expect(!strcmp(download->seed_directory, OLD_PACK), "unchanged files come from the pack in use");
  make_pack(download->directory, download->spec->tag);
  return 0;
}

void kit_reject_installed(struct kit_download *download) {
  (void)download;
  set_state(KIT_FAILED);
}

void kit_accept_installed(struct kit_download *download) {
  (void)download;
}

int kit_remove_tree(const char *path) {
  char command[PATH_TEXT + 20];
  snprintf(command, sizeof command, "rm -rf '%s'", path);
  return system(command);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

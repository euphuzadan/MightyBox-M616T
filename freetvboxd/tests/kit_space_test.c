#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include "game_art_kit_fixture.h"
#include "game_art_pack_files.h"
#include "kit.h"
#include "updates.h"

#define RESERVE_BYTES (64L * 1024 * 1024)
#define INCOMING "/incoming"
#define SEED ALPINE_ROOT "/seed"
#define INSTALLED ALPINE_ROOT "/installed"
#define COMMAND_TEXT 512

static int failures;
static long free_bytes;
static int fetched;

static void test_seeded_kit_needs_little_space(void);
static void test_full_kit_needs_its_own_size(void);
static int install_with(long room, const char *seed);
static long whole_kit(void);
static void write_text(const char *name, const char *text);
static void run(const char *command);
static void expect(int condition, const char *what);

int main(void) {
  char command[COMMAND_TEXT];
  run("rm -rf " ALPINE_ROOT);
  run("mkdir -p " ALPINE_ROOT);
  run("cp -R " GAME_ART_PACK_HOST_DIRECTORY " " SEED);
  snprintf(command, sizeof command, "rm " SEED "/%s", game_art_pack_files[0].name);
  run(command);
  test_seeded_kit_needs_little_space();
  test_full_kit_needs_its_own_size();
  run("rm -rf " ALPINE_ROOT);
  printf(failures ? "kit_space_test: %d failures\n" : "kit_space_test: ok\n", failures);
  return failures != 0;
}

static void test_seeded_kit_needs_little_space(void) {
  const long missing = game_art_pack_files[0].bytes;
  expect(install_with(RESERVE_BYTES + missing, SEED), "no install without room for the file");
  expect(!install_with(RESERVE_BYTES + missing + 4096, SEED) && fetched == 1,
    "room for the one missing file and the reserve is enough");
  expect(!access(INSTALLED "/kit.tag", F_OK), "the kit is in place");
}

static void test_full_kit_needs_its_own_size(void) {
  run("rm -rf " INSTALLED);
  expect(install_with(RESERVE_BYTES + whole_kit(), NULL) && !fetched,
    "a kit without a seed needs room for each file");
  expect(!install_with(RESERVE_BYTES + whole_kit() + 4096, NULL) &&
    fetched == GAME_ART_PACK_FILE_COUNT, "and no more than that");
}

static int install_with(long room, const char *seed) {
  struct kit_download download = KIT_DOWNLOAD(&game_art_kit_spec, INSTALLED, INCOMING, "TEST ART");
  download.seed_directory = seed;
  free_bytes = room;
  fetched = 0;
  return kit_install_now(&download);
}

static long whole_kit(void) {
  long bytes = 0;
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) bytes += game_art_pack_files[i].bytes;
  return bytes;
}

static void write_text(const char *name, const char *text) {
  char path[COMMAND_TEXT];
  snprintf(path, sizeof path, ALPINE_ROOT INCOMING "/%s", name);
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void run(const char *command) {
  expect(!system(command), command);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

int statvfs(const char *path, struct statvfs *out) {
  (void)path;
  memset(out, 0, sizeof *out);
  out->f_frsize = 1;
  out->f_bavail = (fsblkcnt_t)free_bytes;
  return 0;
}

int updates_clock_synced(void) {
  return 1;
}

int updates_read_kit_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]) {
  update_parse_hex(fixture_public_key, key, ED25519_PUBLIC_KEY_BYTES);
  return 0;
}

int updates_fetch_release_file(const char *chroot_directory, const char *tag, const char *name,
  long limit) {
  (void)chroot_directory;
  (void)tag;
  (void)limit;
  if (!strcmp(name, "game-art.json")) write_text(name, fixture_game_art_kit);
  else if (!strcmp(name, "game-art.sig")) write_text(name, fixture_game_art_kit_signature);
  else {
    char command[COMMAND_TEXT];
    snprintf(command, sizeof command,
      "cp " GAME_ART_PACK_HOST_DIRECTORY "/%s " ALPINE_ROOT INCOMING, name);
    run(command);
    fetched++;
  }
  return 0;
}

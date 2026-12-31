#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "game_session.h"
#include "games_runner.h"
#include "sound_output.h"

const char games_runner_sha256[] = "";
static int paused_now;

void sound_output_attach_game(struct sound_ring *ring) {
  (void)ring;
}

void sound_output_detach_game(void) {}

void sound_output_pause_game(int paused) {
  paused_now = paused;
}

static int test_save_identity(void) {
  char root[] = "/tmp/network-saves-XXXXXX";
  if (!mkdtemp(root)) return 1;
  char path[GAME_PATH_LIMIT], first[GAME_PATH_LIMIT], second[GAME_PATH_LIMIT];
  snprintf(path, sizeof path, "%s/Quest.nes", root);
  FILE *rom = fopen(path, "wb");
  if (!rom || fputs("abc", rom) < 0 || fclose(rom)) return 1;
  if (game_network_save_directory(root, path, first, sizeof first)) return 1;
  if (strcmp(first + strlen(root),
    "/ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")) return 1;
  if (game_network_save_directory(root, path, second, sizeof second) || strcmp(first, second))
    return 1;
  rom = fopen(path, "ab");
  if (!rom || fputs("d", rom) < 0 || fclose(rom)) return 1;
  if (game_network_save_directory(root, path, second, sizeof second) || !strcmp(first, second))
    return 1;
  /* A digest-named symlink to a writable directory must never be accepted. */
  if (rmdir(second) || symlink(first, second)) return 1;
  if (!game_network_save_directory(root, path, second, sizeof second)) return 1;
  if (unlink(second) || unlink(path) || rmdir(first) || rmdir(root)) return 1;
  return !game_network_save_directory(root, path, second, sizeof second);
}

int main(void) {
  if (test_save_identity()) {
    printf("FAIL game_session_sound_test: network save identity\n");
    return 1;
  }
  int failures = 0;
  for (int turn = 0; turn < 2; turn++) {
    game_session_pause(1);
    failures += !paused_now;
    game_session_next_stage();
    failures += paused_now;
    game_session_pause(1);
    game_session_restart();
    failures += paused_now;
    game_session_pause(1);
    game_session_pause(0);
    failures += paused_now;
  }
  if (failures) printf("FAIL game_session_sound_test: the sound does not follow the game\n");
  else printf("game_session_sound_test: ok\n");
  return failures != 0;
}

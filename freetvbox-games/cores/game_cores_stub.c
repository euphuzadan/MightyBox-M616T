#include "../game_cores.h"
#include <stdio.h>

int game_check_players(void) {
  fputs("The player check requires emulator cores. This host build only supports board games.\n", stderr);
  return 1;
}

void game_second_buttons(uint32_t buttons) {
  (void)buttons;
}

/* The board-only host runner never loads a libretro core. */
#define STUB_CHEATS(prefix) \
  void prefix##_retro_cheat_reset(void) {} \
  void prefix##_retro_cheat_set(unsigned index, _Bool enabled, const char *code) { \
    (void)index; (void)enabled; (void)code; \
  }

STUB_CHEATS(clownmdemu)
STUB_CHEATS(fceumm)
STUB_CHEATS(mgba)
STUB_CHEATS(pcsx)
#undef STUB_CHEATS

const struct game_core *game_core_for(const char *system) {
  (void)system;
  return 0;
}

void game_cores_construct(int argc, char **argv, char **environment) {
  (void)argc;
  (void)argv;
  (void)environment;
}

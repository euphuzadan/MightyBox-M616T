#ifndef FREETVBOX_GAME_ART_PACK_H
#define FREETVBOX_GAME_ART_PACK_H

#include <stddef.h>
#include "kit.h"

struct game_art_pack_checks {
  int (*may_run)(void);
  void (*run_last)(int last);
};

void game_art_pack_start(const struct game_art_pack_checks *checks);
void game_art_pack_keep_waiting(const char *tag);
int game_art_pack_prefetch(const char *tag);
int game_art_pack_ready(void);
int game_art_pack_present(void);
const char *game_art_pack_folder(void);
unsigned char *game_art_pack_read_file(const char *name, size_t *size);

#endif

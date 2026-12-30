#ifndef FREETVBOX_GAME_ART_CACHE_H
#define FREETVBOX_GAME_ART_CACHE_H

#include <stdint.h>
#include "ui.h"

int game_art_cache_has_room(const char *directory, uint64_t least_free_bytes);
#define GAME_ART_CACHE_CHUNK_BYTES (128 * 1024)

int game_art_cache_present(const char *path, uint32_t recipe);
int game_art_cache_load(const char *path, uint32_t recipe, struct ui_game_cover *out);
int game_art_cache_save(const char *path, uint32_t recipe, const struct ui_game_cover *cover,
  int (*rest)(void));
uint32_t game_art_cache_sum(uint32_t sum, const void *words, size_t bytes);
void game_art_cover_free(struct ui_game_cover *cover);

#endif

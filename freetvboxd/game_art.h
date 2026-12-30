#ifndef FREETVBOX_GAME_ART_H
#define FREETVBOX_GAME_ART_H

#include <stddef.h>
#include <stdint.h>
#include "picture.h"
#include "ui.h"

#define GAME_ART_GAMES 6

struct game_art_cell {
  int x;
  int y;
  int width;
  int height;
};

struct game_art_layout {
  int alpha_top;
  struct game_art_cell cells[UI_COVER_CELLS];
};

struct game_art_titles {
  int alpha_top;
  struct game_art_cell cells[UI_END_TITLE_COUNT];
};

struct game_art_sprites {
  int alpha_top;
  int count;
  struct game_art_cell cells[UI_COVER_IMAGES];
};

struct game_art_source {
  int (*decode)(const unsigned char *jpeg, size_t size, struct picture *out);
  unsigned char *(*read)(const char *name, size_t *size);
  int (*ready)(void);
  int (*present)(void);
  int (*holds_decode)(void);
  const char *cache_directory;
  int (*may_build_cache)(void);
  void (*cover_size)(int *width, int *height);
  void (*disk_last)(int last);
  int cache_rest_ms;
};

struct game_art_blob {
  const unsigned char *bytes;
  size_t size;
};

extern const struct game_art_layout game_art_layouts[GAME_ART_GAMES];
extern const struct game_art_sprites game_art_sprite_layouts[GAME_ART_GAMES];
extern const struct game_art_titles game_art_title_layout;
extern const struct game_art_blob game_art_simple_thumbs[GAME_ART_GAMES];
extern const struct game_art_blob game_art_kids_cards[GAME_ART_GAMES];

int game_art_start(const struct game_art_source *source);
int game_art_load(const struct ui_game_art_request *request);
void game_art_preload(const struct ui_game_art_request *request);
int game_art_load_backdrop(const struct ui_game_art_request *request);
void game_art_drop(enum ui_game_art kind);
void game_art_apply(void);
int game_art_busy(void);
size_t game_art_bytes_held(void);
int game_art_thumbs(int game, struct ui_game_thumbs *out);

#endif

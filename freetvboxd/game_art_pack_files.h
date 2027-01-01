#ifndef FREETVBOX_GAME_ART_PACK_FILES_H
#define FREETVBOX_GAME_ART_PACK_FILES_H

#include <stddef.h>
#include "game_art_pack_tag.h"

#ifndef GAME_ART_PACK_ROOT
#define GAME_ART_PACK_ROOT "/tmp/sda1/freetvbox/game-art"
#endif
#define GAME_ART_PACK_DIRECTORY GAME_ART_PACK_ROOT "/" GAME_ART_PACK_TAG
#define GAME_ART_PACK_HOST_DIRECTORY "build/game-art/" GAME_ART_PACK_TAG
#define GAME_ART_PACK_FILE_BYTES_LIMIT (2L * 1024 * 1024)

struct game_art_pack_file {
  const char *name;
  const char *sha256;
  long bytes;
};

extern const struct game_art_pack_file game_art_pack_files[GAME_ART_PACK_FILE_COUNT];
extern const char *const game_art_pack_names[GAME_ART_PACK_FILE_COUNT];

enum game_art_pack_read {
  GAME_ART_PACK_READ_GOOD,
  GAME_ART_PACK_READ_DAMAGED,
  GAME_ART_PACK_READ_FAILED,
};

int game_art_pack_index(const char *name);
unsigned char *game_art_pack_read(const char *directory, const char *name, int check_sha256,
  size_t *size);
enum game_art_pack_read game_art_pack_try_read(const char *directory, const char *name,
  int check_sha256, unsigned char **bytes, size_t *size);

#endif

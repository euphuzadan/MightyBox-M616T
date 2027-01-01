#include "game_art_pack_files.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sha256.h"

#define PATH_TEXT 256

static enum game_art_pack_read read_exactly(const char *path, long bytes, unsigned char **out);
static enum game_art_pack_read fill_exactly(FILE *file, unsigned char *data, size_t bytes);
static int matches_sha256(const unsigned char *bytes, size_t size, const char *expected);

int game_art_pack_index(const char *name) {
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) {
    if (!strcmp(game_art_pack_files[i].name, name)) return i;
  }
  return -1;
}

unsigned char *game_art_pack_read(const char *directory, const char *name, int check_sha256,
  size_t *size) {
  unsigned char *bytes = NULL;
  game_art_pack_try_read(directory, name, check_sha256, &bytes, size);
  return bytes;
}

enum game_art_pack_read game_art_pack_try_read(const char *directory, const char *name,
  int check_sha256, unsigned char **bytes, size_t *size) {
  *bytes = NULL;
  const int index = game_art_pack_index(name);
  if (index < 0) return GAME_ART_PACK_READ_FAILED;
  const struct game_art_pack_file *file = &game_art_pack_files[index];
  if (file->bytes > GAME_ART_PACK_FILE_BYTES_LIMIT) return GAME_ART_PACK_READ_FAILED;
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", directory, name);
  unsigned char *data = NULL;
  const enum game_art_pack_read result = read_exactly(path, file->bytes, &data);
  if (result != GAME_ART_PACK_READ_GOOD) return result;
  if (check_sha256 && !matches_sha256(data, (size_t)file->bytes, file->sha256)) {
    free(data);
    return GAME_ART_PACK_READ_DAMAGED;
  }
  *bytes = data;
  *size = (size_t)file->bytes;
  return GAME_ART_PACK_READ_GOOD;
}

static enum game_art_pack_read read_exactly(const char *path, long bytes, unsigned char **out) {
  FILE *file = fopen(path, "rb");
  if (!file) return errno == ENOENT ? GAME_ART_PACK_READ_DAMAGED : GAME_ART_PACK_READ_FAILED;
  unsigned char *data = malloc((size_t)bytes + 1);
  const enum game_art_pack_read result = fill_exactly(file, data, (size_t)bytes);
  fclose(file);
  if (result == GAME_ART_PACK_READ_GOOD) *out = data;
  else free(data);
  return result;
}

static enum game_art_pack_read fill_exactly(FILE *file, unsigned char *data, size_t bytes) {
  if (!data) return GAME_ART_PACK_READ_FAILED;
  const size_t got = fread(data, 1, bytes + 1, file);
  if (ferror(file)) return GAME_ART_PACK_READ_FAILED;
  return got == bytes ? GAME_ART_PACK_READ_GOOD : GAME_ART_PACK_READ_DAMAGED;
}

static int matches_sha256(const unsigned char *bytes, size_t size, const char *expected) {
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, bytes, size);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  return !strcmp(hex, expected);
}

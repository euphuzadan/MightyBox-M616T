#include "game_art_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/statvfs.h>
#include "durable_file.h"

#define CACHE_MAGIC 0x46434f56U
#define CACHE_IMAGES 16
#define SIDE_LIMIT 4096
#define PICTURES (CACHE_IMAGES + 2)

struct cache_header {
  uint32_t magic;
  uint32_t recipe;
  uint32_t image_count;
  uint32_t sum;
  uint32_t sizes[PICTURES][2];
};

static int write_slowly(FILE *file, const uint8_t *bytes, size_t size, int (*rest)(void));
static int read_header(FILE *file, uint32_t recipe, struct cache_header *out);
static int read_pictures(FILE *file, const struct cache_header *header,
  struct ui_game_cover *out);
static struct ui_cover_picture *picture_at(struct ui_game_cover *cover, int index);
static size_t bytes_of(const struct ui_cover_picture *picture);

int game_art_cache_has_room(const char *directory, uint64_t least_free_bytes) {
  struct statvfs disk;
  if (statvfs(directory, &disk)) return 0;
  return (uint64_t)disk.f_bavail * disk.f_frsize >= least_free_bytes;
}

int game_art_cache_present(const char *path, uint32_t recipe) {
  FILE *file = fopen(path, "rb");
  if (!file) return 0;
  struct cache_header header;
  const int present = !read_header(file, recipe, &header);
  fclose(file);
  return present;
}

int game_art_cache_load(const char *path, uint32_t recipe, struct ui_game_cover *out) {
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  struct cache_header header;
  const int failed = read_header(file, recipe, &header) || read_pictures(file, &header, out);
  fclose(file);
  if (failed) game_art_cover_free(out);
  return failed;
}

int game_art_cache_save(const char *path, uint32_t recipe, const struct ui_game_cover *cover,
  int (*rest)(void)) {
  if (cover->image_count < 1 || cover->image_count > CACHE_IMAGES) return 1;
  struct ui_game_cover copy = *cover;
  struct cache_header header = {CACHE_MAGIC, recipe, (uint32_t)cover->image_count, 0, {{0}}};
  for (int i = 0; i < cover->image_count + 2; i++) {
    const struct ui_cover_picture *picture = picture_at(&copy, i);
    if (!picture->pixels) return 1;
    header.sizes[i][0] = (uint32_t)picture->width;
    header.sizes[i][1] = (uint32_t)picture->height;
    header.sum = game_art_cache_sum(header.sum, picture->pixels, bytes_of(picture));
  }
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  int failed = fwrite(&header, sizeof header, 1, file) != 1;
  for (int i = 0; i < cover->image_count + 2 && !failed; i++) {
    const struct ui_cover_picture *picture = picture_at(&copy, i);
    failed = write_slowly(file, (const uint8_t *)picture->pixels, bytes_of(picture), rest);
  }
  if (failed) {
    fclose(file);
    unlink(temporary);
    return 1;
  }
  return durable_file_commit(file, temporary, path);
}

uint32_t game_art_cache_sum(uint32_t sum, const void *words, size_t bytes) {
  const uint32_t *at = words;
  for (size_t i = 0; i < bytes / sizeof *at; i++) sum = (sum << 5 | sum >> 27) ^ at[i];
  return sum;
}

void game_art_cover_free(struct ui_game_cover *cover) {
  free(cover->plate.pixels);
  free(cover->band.pixels);
  for (int i = 0; i < UI_COVER_IMAGES; i++) free(cover->images[i].pixels);
  memset(cover, 0, sizeof *cover);
}

static int write_slowly(FILE *file, const uint8_t *bytes, size_t size, int (*rest)(void)) {
  for (size_t at = 0; at < size; at += GAME_ART_CACHE_CHUNK_BYTES) {
    const size_t left = size - at;
    const size_t chunk = left < GAME_ART_CACHE_CHUNK_BYTES ? left : GAME_ART_CACHE_CHUNK_BYTES;
    if (fwrite(bytes + at, 1, chunk, file) != chunk || fflush(file)) return 1;
    if (fsync(fileno(file)) || rest()) return 1;
  }
  return 0;
}

static int read_header(FILE *file, uint32_t recipe, struct cache_header *out) {
  if (fread(out, sizeof *out, 1, file) != 1) return 1;
  return out->magic != CACHE_MAGIC || out->recipe != recipe || out->image_count < 1 ||
    out->image_count > CACHE_IMAGES;
}

static int read_pictures(FILE *file, const struct cache_header *header,
  struct ui_game_cover *out) {
  uint32_t sum = 0;
  out->image_count = (int)header->image_count;
  for (int i = 0; i < out->image_count + 2; i++) {
    const uint32_t width = header->sizes[i][0];
    const uint32_t height = header->sizes[i][1];
    if (!width || !height || width > SIDE_LIMIT || height > SIDE_LIMIT) return 1;
    struct ui_cover_picture *picture = picture_at(out, i);
    picture->pixels = malloc((size_t)width * height * sizeof *picture->pixels);
    if (!picture->pixels) return 1;
    picture->width = (int)width;
    picture->height = (int)height;
    if (fread(picture->pixels, 1, bytes_of(picture), file) != bytes_of(picture)) return 1;
    sum = game_art_cache_sum(sum, picture->pixels, bytes_of(picture));
  }
  return sum != header->sum;
}

static struct ui_cover_picture *picture_at(struct ui_game_cover *cover, int index) {
  if (index == 0) return &cover->plate;
  return index == 1 ? &cover->band : &cover->images[index - 2];
}

static size_t bytes_of(const struct ui_cover_picture *picture) {
  return (size_t)picture->width * (size_t)picture->height * sizeof *picture->pixels;
}

#include <signal.h>
#include <stdint.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/resource.h>
#include <unistd.h>
#include "game_art_cache.h"

#ifndef CACHE_TEST_FILE
#define CACHE_TEST_FILE "/tmp/freetvbox-cache-test.cover"
#endif

static int failures;

static void expect(int passed, const char *what) {
  if (passed) return;
  failures++;
  printf("FAIL game_art_cache_test: %s\n", what);
}

static struct ui_cover_picture picture(int width, int height, uint32_t seed) {
  struct ui_cover_picture made = {malloc((size_t)(width * height) * 4), width, height};
  for (int i = 0; i < width * height; i++) made.pixels[i] = seed * 2654435761U + (uint32_t)i;
  return made;
}

static int same(const struct ui_cover_picture *a, const struct ui_cover_picture *b) {
  return a->width == b->width && a->height == b->height &&
    !memcmp(a->pixels, b->pixels, (size_t)(a->width * a->height) * 4);
}

static void change_byte(long offset) {
  FILE *file = fopen(CACHE_TEST_FILE, "r+b");
  fseek(file, offset, SEEK_SET);
  const int byte = fgetc(file);
  fseek(file, offset, SEEK_SET);
  fputc(byte ^ 1, file);
  fclose(file);
}

static void limit_file_size(rlim_t bytes) {
  struct rlimit limit;
  getrlimit(RLIMIT_FSIZE, &limit);
  limit.rlim_cur = bytes;
  setrlimit(RLIMIT_FSIZE, &limit);
}

static int rests;
static int rests_allowed = 1000;

static int keep_going(void) {
  return ++rests > rests_allowed;
}

static void test_full_disk(const struct ui_game_cover *cover) {
  struct ui_game_cover kept = {0};
  signal(SIGXFSZ, SIG_IGN);
  limit_file_size(4096);
  expect(game_art_cache_save(CACHE_TEST_FILE, 9, cover, keep_going), "a save on a full disk fails");
  limit_file_size(RLIM_INFINITY);
  expect(access(CACHE_TEST_FILE ".new", F_OK) != 0, "and leaves no half file");
  expect(!game_art_cache_load(CACHE_TEST_FILE, 7, &kept), "and the cover from before still opens");
  game_art_cover_free(&kept);
  expect(game_art_cache_has_room("/tmp", 1) && !game_art_cache_has_room("/tmp", UINT64_MAX), "room");
  expect(!game_art_cache_has_room("/no-such-folder", 1), "no folder is no room");
}

static int no_leftover(void) {
  return access(CACHE_TEST_FILE ".new", F_OK) != 0;
}

static void test_trouble_while_writing(void) {
  static struct ui_game_cover cover;
  cover.plate = picture(512, 512, 5);
  cover.band = picture(9, 20, 6);
  cover.images[0] = picture(300, 200, 7);
  cover.image_count = 1;
  expect(!game_art_cache_save(CACHE_TEST_FILE, 9, &cover, keep_going), "a large cover saves");
  rests = 0;
  rests_allowed = 3;
  expect(game_art_cache_save(CACHE_TEST_FILE, 10, &cover, keep_going) && rests == 4,
    "a stop ends the write at the next chunk");
  expect(game_art_cache_present(CACHE_TEST_FILE, 9) && no_leftover(),
    "the file before it stays, and no half file");
  rests_allowed = 1000;
  signal(SIGXFSZ, SIG_IGN);
  struct rlimit before;
  getrlimit(RLIMIT_FSIZE, &before);
  const struct rlimit small = {300000, before.rlim_max};
  setrlimit(RLIMIT_FSIZE, &small);
  expect(game_art_cache_save(CACHE_TEST_FILE, 10, &cover, keep_going), "a failed write is a failure");
  setrlimit(RLIMIT_FSIZE, &before);
  expect(game_art_cache_present(CACHE_TEST_FILE, 9) && no_leftover(),
    "a disk that fails in the middle does no harm");
  expect(game_art_cache_save("/no-such-disk/cut.cover", 9, &cover, keep_going),
    "a missing disk is a failure");
  game_art_cover_free(&cover);
}

int main(void) {
  test_trouble_while_writing();
  static struct ui_game_cover cover;
  static struct ui_game_cover loaded;
  cover.plate = picture(64, 36, 1);
  cover.band = picture(9, 20, 2);
  cover.images[0] = picture(30, 20, 3);
  cover.images[1] = picture(11, 7, 4);
  cover.image_count = 2;
  remove(CACHE_TEST_FILE);
  expect(!game_art_cache_present(CACHE_TEST_FILE, 7), "no file is no cover");
  expect(!game_art_cache_save(CACHE_TEST_FILE, 7, &cover, keep_going), "a cover saves");
  expect(game_art_cache_present(CACHE_TEST_FILE, 7), "and is there");
  expect(!game_art_cache_load(CACHE_TEST_FILE, 7, &loaded) && loaded.image_count == 2 &&
    same(&cover.plate, &loaded.plate) && same(&cover.band, &loaded.band) &&
    same(&cover.images[0], &loaded.images[0]) && same(&cover.images[1], &loaded.images[1]),
    "every picture comes back the same");
  game_art_cover_free(&loaded);
  expect(!game_art_cache_present(CACHE_TEST_FILE, 8) &&
    game_art_cache_load(CACHE_TEST_FILE, 8, &loaded), "another recipe is another cover");
  change_byte(5000);
  expect(game_art_cache_load(CACHE_TEST_FILE, 7, &loaded) && !loaded.plate.pixels,
    "a changed byte refuses the file and keeps no memory");
  expect(!game_art_cache_save(CACHE_TEST_FILE, 7, &cover, keep_going), "a new save replaces it");
  test_full_disk(&cover);
  FILE *file = fopen(CACHE_TEST_FILE, "r+b");
  expect(file && !ftruncate(fileno(file), 6000), "the file is cut short");
  fclose(file);
  expect(game_art_cache_load(CACHE_TEST_FILE, 7, &loaded) && !loaded.plate.pixels,
    "a short file is refused");
  remove(CACHE_TEST_FILE);
  game_art_cover_free(&cover);
  if (!failures) printf("game_art_cache_test: ok\n");
  return failures != 0;
}

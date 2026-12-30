#include "game_art.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "game_art_cache.h"
#include "lodepng/lodepng.h"
#include "ui_game_cover_rules.h"

#define ALPHA_CLEAR 8
#define ALPHA_SOLID 247
#define TITLE_SOURCE_SCALE 1.5f
#define FIELD_ART_SCALE 1.5f
#define SPRITE_SOURCE_SCALE 1.5f
#define NAME_TEXT 32
#define PATH_TEXT 256
#define CUT_VERSION 1
#define BUILD_CHECK_SECONDS 5

enum art_part { PART_COVER, PART_PLAY, PART_BACKDROP, PART_BUILD, PART_COUNT };

struct art_job {
  struct ui_game_art_request request;
  unsigned generation;
  enum art_part part;
};

struct art_result {
  struct ui_game_cover cover;
  unsigned generation;
  int ready;
};

static pthread_mutex_t art_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t art_wake = PTHREAD_COND_INITIALIZER;
static const char *const game_names[GAME_ART_GAMES] = {
  "snake", "tennis", "bricks", "runner", "golf", "racer",
};
static const char *const part_names[PART_COUNT] = {"cover", "play", "backdrop",
  "build"};
static struct game_art_source art_source;
static struct art_job jobs[PART_COUNT];
static int pending[PART_COUNT];
static int decode_held;
static int working;
static struct ui_game_art_request preloaded;
static int preload_waits;
static int games_checked;
static int build_stopped;
static unsigned generation;
static struct art_result staged[UI_GAME_ART_COUNT];
static struct art_result shown[UI_GAME_ART_COUNT];
static int wanted[UI_GAME_ART_COUNT];
static int cover_wanted;
static struct ui_game_thumbs thumbs;

static void *art_thread(void *argument);
static struct art_job next_job(void);
static int next_part(void);
static void wait_for_part(void);
static void plan_build(void);
static void build_cache(const struct art_job *taken);
static int rest_from_writing(void);
static int load_cached(const struct art_job *taken, struct ui_game_cover *out);
static int keeps_cache(void);
static int cache_path(const struct ui_game_art_request *request, char *out, size_t size);
static uint32_t cover_recipe(const struct ui_game_art_request *request);
static int cut_cover(const struct art_job *taken, struct ui_game_cover *out);
static void begin_request(const struct ui_game_art_request *request);
static void ask_for(enum art_part part, const struct ui_game_art_request *request);
static int take_preload(const struct ui_game_art_request *request);
static void drop_preload(void);
static void forget_pending(void);
static void let_decode_run(void);
static int64_t clock_ms(void);
static void finish_job(void);
static void decode_art(enum ui_game_art kind, const struct art_job *taken);
static int superseded(const struct art_job *taken);
static int any_wanted(void);
static int cover_dropped(const struct art_job *taken);
static float request_scale(const struct ui_game_art_request *request);
static int decode_named(const char *name, struct picture *out);
static int decode_game_file(const char *pattern, int game, struct picture *out);
static int decode_tile(int game, const struct ui_game_art_request *request,
  struct ui_cover_picture *out);
static int decode_field(int game, const struct ui_game_art_request *request,
  struct ui_cover_picture *out);
static int decode_backdrop(int game, const struct ui_game_art_request *request,
  struct ui_cover_picture *out);
static int decode_cover(const struct art_job *taken, struct ui_game_cover *out);
static int decode_sprites(const struct art_job *taken, struct ui_game_cover *out);
static int decode_titles(const struct art_job *taken, struct ui_game_cover *out);
static int fit_plate(struct picture *source, const struct ui_game_art_request *request,
  struct ui_cover_picture *out);
static int fit_field(struct picture *source, float scale, struct ui_cover_picture *out);
static int cut_layers(const struct picture *atlas, const struct art_job *taken,
  struct ui_game_cover *out);
static int cut_layer(const struct picture *atlas, int alpha_top, struct game_art_cell cell,
  struct ui_cover_picture *out);
static uint32_t sample_layer(const struct picture *atlas, int alpha_top, struct game_art_cell cell,
  float x, float y);
static uint32_t blend_rows(uint32_t top_left, uint32_t top_right, uint32_t bottom_left,
  uint32_t bottom_right, int across, int down);
static int draw_band(struct ui_game_cover *out, float scale);
static int allocate_picture(struct ui_cover_picture *out, int width, int height);
static size_t picture_bytes(const struct ui_cover_picture *picture);
static void dim_pixels(uint32_t *pixels, size_t count, int percent);
static void stage_result(enum ui_game_art kind, struct art_result result);
static void forget_result(struct art_result *result);
static int decode_simple_thumb(int game, struct ui_cover_picture *out);
static int decode_detailed_thumb(int game, struct ui_cover_picture *out);
static int pack_present(void);

int game_art_start(const struct game_art_source *source) {
  art_source = *source;
  pthread_t thread;
  if (pthread_create(&thread, NULL, art_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

int game_art_thumbs(int game, struct ui_game_thumbs *out) {
  free(thumbs.detailed.pixels);
  free(thumbs.simple.pixels);
  memset(&thumbs, 0, sizeof thumbs);
  memset(out, 0, sizeof *out);
  if (game < 0 || game >= GAME_ART_GAMES) return 1;
  decode_simple_thumb(game, &thumbs.simple);
  if (pack_present()) decode_detailed_thumb(game, &thumbs.detailed);
  *out = thumbs;
  return !thumbs.simple.pixels && !thumbs.detailed.pixels;
}

int game_art_load(const struct ui_game_art_request *request) {
  const int known_game = request->game >= 0 && request->game < GAME_ART_GAMES;
  if (!known_game || !art_source.decode || !art_source.read) return 1;
  if (art_source.ready && !art_source.ready()) return 1;
  const int cover_coming = take_preload(request);
  if (!cover_coming) begin_request(request);
  pthread_mutex_lock(&art_lock);
  decode_held = 1;
  ask_for(PART_PLAY, request);
  pthread_mutex_unlock(&art_lock);
  for (int kind = 0; kind < UI_GAME_ART_COUNT; kind++) wanted[kind] = 1;
  return 0;
}

void game_art_preload(const struct ui_game_art_request *request) {
  if (!request) {
    drop_preload();
    return;
  }
  const int known_game = request->game >= 0 && request->game < GAME_ART_GAMES;
  if (!known_game || !art_source.decode || !art_source.read || !pack_present()) return;
  if (any_wanted()) return;
  if (preload_waits && !memcmp(&preloaded, request, sizeof preloaded)) return;
  begin_request(request);
  preloaded = *request;
  preload_waits = 1;
}

int game_art_load_backdrop(const struct ui_game_art_request *request) {
  const int known_game = request->game >= 0 && request->game < GAME_ART_GAMES;
  if (!known_game || request->backdrop <= 0 || !art_source.decode || !art_source.read) return 1;
  if (art_source.ready && !art_source.ready()) return 1;
  wanted[UI_GAME_ART_FIELD] = 1;
  pthread_mutex_lock(&art_lock);
  ask_for(PART_BACKDROP, request);
  pthread_mutex_unlock(&art_lock);
  return 0;
}

void game_art_drop(enum ui_game_art kind) {
  wanted[kind] = 0;
  pthread_mutex_lock(&art_lock);
  if (kind == UI_GAME_ART_COVER) cover_wanted = 0;
  if (!any_wanted()) forget_pending();
  pthread_mutex_unlock(&art_lock);
  if (!any_wanted()) preload_waits = 0;
  forget_result(&shown[kind]);
}

void game_art_apply(void) {
  if (!art_source.holds_decode || !art_source.holds_decode()) let_decode_run();
  if (preload_waits) return;
  struct art_result taken[UI_GAME_ART_COUNT];
  pthread_mutex_lock(&art_lock);
  const unsigned current = generation;
  memcpy(taken, staged, sizeof taken);
  memset(staged, 0, sizeof staged);
  pthread_mutex_unlock(&art_lock);
  for (int kind = 0; kind < UI_GAME_ART_COUNT; kind++) {
    if (!taken[kind].ready) continue;
    const int has_pixels = taken[kind].cover.plate.pixels || taken[kind].cover.image_count;
    const int usable = has_pixels && taken[kind].generation == current && wanted[kind];
    if (!usable) {
      const int cover_failed = kind == UI_GAME_ART_COVER && taken[kind].generation == current &&
        wanted[kind];
      forget_result(&taken[kind]);
      if (cover_failed) ui_games_cover_failed();
      continue;
    }
    forget_result(&shown[kind]);
    shown[kind] = taken[kind];
    if (kind == UI_GAME_ART_COVER) {
      ui_games_cover_ready(&shown[kind].cover);
      continue;
    }
    if (kind == UI_GAME_ART_TITLES) {
      ui_games_titles_ready(&shown[kind].cover);
      continue;
    }
    if (kind == UI_GAME_ART_SPRITES) {
      ui_games_sprites_ready(&shown[kind].cover);
      continue;
    }
    const struct ui_cover_picture *picture = &shown[kind].cover.plate;
    ui_games_art_ready((enum ui_game_art)kind, picture->pixels, picture->width, picture->height);
  }
}

int game_art_busy(void) {
  pthread_mutex_lock(&art_lock);
  int busy = working;
  for (int part = 0; part < PART_COUNT; part++) busy |= pending[part];
  for (int kind = 0; kind < UI_GAME_ART_COUNT && !preload_waits; kind++) busy |= staged[kind].ready;
  pthread_mutex_unlock(&art_lock);
  return busy;
}

size_t game_art_bytes_held(void) {
  size_t bytes = 0;
  for (int kind = 0; kind < UI_GAME_ART_COUNT; kind++) {
    const struct ui_game_cover *cover = &shown[kind].cover;
    bytes += picture_bytes(&cover->plate) + picture_bytes(&cover->band);
    for (int i = 0; i < cover->image_count; i++) bytes += picture_bytes(&cover->images[i]);
  }
  return bytes;
}

static void *art_thread(void *argument) {
  (void)argument;
  for (;;) {
    const struct art_job taken = next_job();
    const int64_t started_ms = clock_ms();
    if (taken.part == PART_BUILD) build_cache(&taken);
    if (taken.part == PART_COVER) decode_art(UI_GAME_ART_COVER, &taken);
    if (taken.part == PART_PLAY) decode_art(UI_GAME_ART_TILE, &taken);
    if (taken.part == PART_PLAY || taken.part == PART_BACKDROP) {
      decode_art(UI_GAME_ART_FIELD, &taken);
    }
    if (taken.part == PART_PLAY) {
      decode_art(UI_GAME_ART_SPRITES, &taken);
      decode_art(UI_GAME_ART_TITLES, &taken);
    }
    printf("FREETVBOXD GAME ART PART=%s GAME=%s MS=%lld AT_MS=%lld\n", part_names[taken.part],
      game_names[taken.request.game], (long long)(clock_ms() - started_ms), (long long)clock_ms());
    finish_job();
  }
  return NULL;
}

static void finish_job(void) {
  pthread_mutex_lock(&art_lock);
  working = 0;
  pthread_mutex_unlock(&art_lock);
}

static struct art_job next_job(void) {
  pthread_mutex_lock(&art_lock);
  while (next_part() == PART_COUNT) wait_for_part();
  const int part = next_part();
  const struct art_job taken = jobs[part];
  pending[part] = 0;
  working = 1;
  pthread_mutex_unlock(&art_lock);
  return taken;
}

static int next_part(void) {
  if (pending[PART_COVER]) return PART_COVER;
  if (decode_held) return PART_COUNT;
  if (pending[PART_PLAY]) return PART_PLAY;
  if (pending[PART_BACKDROP]) return PART_BACKDROP;
  return pending[PART_BUILD] ? PART_BUILD : PART_COUNT;
}

static void wait_for_part(void) {
  const int builds = keeps_cache() && games_checked < GAME_ART_GAMES;
  if (!builds) {
    pthread_cond_wait(&art_wake, &art_lock);
    return;
  }
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += BUILD_CHECK_SECONDS;
  const int woken = !pthread_cond_timedwait(&art_wake, &art_lock, &until);
  if (!woken && !decode_held && art_source.may_build_cache() && pack_present()) plan_build();
}

static void plan_build(void) {
  struct ui_game_art_request request = {.game = games_checked};
  art_source.cover_size(&request.cover_width, &request.cover_height);
  char path[PATH_TEXT];
  games_checked++;
  if (cache_path(&request, path, sizeof path)) return;
  if (game_art_cache_present(path, cover_recipe(&request))) return;
  ask_for(PART_BUILD, &request);
}

static void build_cache(const struct art_job *taken) {
  struct ui_game_cover cover = {0};
  char path[PATH_TEXT];
  if (art_source.disk_last) art_source.disk_last(1);
  build_stopped = 0;
  const int failed = cache_path(&taken->request, path, sizeof path) || cut_cover(taken, &cover) ||
    game_art_cache_save(path, cover_recipe(&taken->request), &cover, rest_from_writing);
  const int stopped = build_stopped || cover_dropped(taken);
  if (art_source.disk_last) art_source.disk_last(0);
  game_art_cover_free(&cover);
  if (stopped) games_checked = taken->request.game;
  printf("FREETVBOXD GAME ART CACHE GAME=%s FAILED=%d STOPPED=%d\n",
    game_names[taken->request.game], failed, stopped);
}

static int rest_from_writing(void) {
  const struct timespec rest = {0, art_source.cache_rest_ms * 1000000L};
  nanosleep(&rest, NULL);
  pthread_mutex_lock(&art_lock);
  const int cover_asked = pending[PART_COVER];
  pthread_mutex_unlock(&art_lock);
  build_stopped = cover_asked || !art_source.may_build_cache();
  return build_stopped;
}

static int load_cached(const struct art_job *taken, struct ui_game_cover *out) {
  char path[PATH_TEXT];
  if (!keeps_cache() || cache_path(&taken->request, path, sizeof path)) return 1;
  const int missing = game_art_cache_load(path, cover_recipe(&taken->request), out);
  printf("FREETVBOXD GAME ART CACHED=%d GAME=%s\n", !missing, game_names[taken->request.game]);
  pthread_mutex_lock(&art_lock);
  if (missing && games_checked > taken->request.game) games_checked = taken->request.game;
  pthread_mutex_unlock(&art_lock);
  return missing;
}

static int keeps_cache(void) {
  return art_source.cache_directory && art_source.cache_directory[0];
}

static int cache_path(const struct ui_game_art_request *request, char *out, size_t size) {
  const int length = snprintf(out, size, "%s/cut-%s-%d.cover", art_source.cache_directory,
    game_names[request->game], request->cover_width);
  return length < 0 || (size_t)length >= size;
}

static uint32_t cover_recipe(const struct ui_game_art_request *request) {
  struct ui_cover_need needs[UI_COVER_IMAGES];
  const int count = ui_game_cover_needs(request->game, needs);
  const uint32_t size[] = {CUT_VERSION, (uint32_t)request->cover_width,
    (uint32_t)request->cover_height};
  const uint32_t sum = game_art_cache_sum(game_art_cache_sum(0, size, sizeof size), needs,
    (size_t)count * sizeof needs[0]);
  return game_art_cache_sum(sum, &game_art_layouts[request->game], sizeof game_art_layouts[0]);
}

static void begin_request(const struct ui_game_art_request *request) {
  for (int kind = 0; kind < UI_GAME_ART_COUNT; kind++) game_art_drop((enum ui_game_art)kind);
  pthread_mutex_lock(&art_lock);
  forget_pending();
  cover_wanted = 1;
  ask_for(PART_COVER, request);
  pthread_mutex_unlock(&art_lock);
}

static void ask_for(enum art_part part, const struct ui_game_art_request *request) {
  jobs[part] = (struct art_job){*request, generation, part};
  pending[part] = 1;
  pthread_cond_signal(&art_wake);
}

static int take_preload(const struct ui_game_art_request *request) {
  const int matches = preload_waits && preloaded.game == request->game &&
    preloaded.cover_width == request->cover_width &&
    preloaded.cover_height == request->cover_height;
  preload_waits = 0;
  return matches;
}

static void drop_preload(void) {
  if (!preload_waits) return;
  preload_waits = 0;
  pthread_mutex_lock(&art_lock);
  cover_wanted = 0;
  forget_pending();
  pthread_mutex_unlock(&art_lock);
}

static void forget_pending(void) {
  generation++;
  decode_held = 0;
  memset(pending, 0, sizeof pending);
}

static void let_decode_run(void) {
  pthread_mutex_lock(&art_lock);
  if (decode_held) pthread_cond_signal(&art_wake);
  decode_held = 0;
  pthread_mutex_unlock(&art_lock);
}

static int64_t clock_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void decode_art(enum ui_game_art kind, const struct art_job *taken) {
  if (superseded(taken)) return;
  struct art_result result = {.generation = taken->generation, .ready = 1};
  const int game = taken->request.game;
  const int failed = kind == UI_GAME_ART_COVER ? decode_cover(taken, &result.cover)
    : kind == UI_GAME_ART_TITLES ? decode_titles(taken, &result.cover)
    : kind == UI_GAME_ART_SPRITES ? decode_sprites(taken, &result.cover)
    : kind == UI_GAME_ART_FIELD ? decode_field(game, &taken->request, &result.cover.plate)
    : decode_tile(game, &taken->request, &result.cover.plate);
  if (failed) forget_result(&result);
  result.generation = taken->generation;
  result.ready = 1;
  stage_result(kind, result);
}

static int superseded(const struct art_job *taken) {
  pthread_mutex_lock(&art_lock);
  const int newer = taken->generation != generation;
  pthread_mutex_unlock(&art_lock);
  return newer;
}

static int any_wanted(void) {
  for (int kind = 0; kind < UI_GAME_ART_COUNT; kind++) {
    if (wanted[kind]) return 1;
  }
  return 0;
}

static int decode_tile(int game, const struct ui_game_art_request *request,
  struct ui_cover_picture *out) {
  struct picture tile = {0};
  if (decode_game_file("tiles-%s.jpg", game, &tile)) {
    picture_free(&tile);
    return 1;
  }
  *out = (struct ui_cover_picture){tile.pixels, tile.width, tile.height};
  dim_pixels(out->pixels, (size_t)out->width * (size_t)out->height, request->tile_percent);
  return 0;
}

static int decode_field(int game, const struct ui_game_art_request *request,
  struct ui_cover_picture *out) {
  if (request->backdrop) return decode_backdrop(game, request, out);
  struct picture field = {0};
  const float scale = request_scale(request) / FIELD_ART_SCALE;
  const int failed = decode_game_file("fields-%s.jpg", game, &field) ||
    fit_field(&field, scale, out);
  picture_free(&field);
  return failed;
}

static int decode_backdrop(int game, const struct ui_game_art_request *request,
  struct ui_cover_picture *out) {
  char name[NAME_TEXT];
  snprintf(name, sizeof name, "fields-%s-stand-%d.jpg", game_names[game], request->backdrop);
  struct picture stand = {0};
  const int failed = decode_named(name, &stand) || fit_plate(&stand, request, out);
  picture_free(&stand);
  return failed;
}

static int decode_cover(const struct art_job *taken, struct ui_game_cover *out) {
  if (cover_dropped(taken)) return 1;
  return load_cached(taken, out) && cut_cover(taken, out);
}

static int cut_cover(const struct art_job *taken, struct ui_game_cover *out) {
  const int game = taken->request.game;
  struct picture picture = {0};
  const int plate_failed = decode_game_file("covers-%s-plate.jpg", game, &picture) ||
    fit_plate(&picture, &taken->request, &out->plate);
  picture_free(&picture);
  if (plate_failed || cover_dropped(taken)) return 1;
  const int layers_failed = decode_game_file("covers-%s-layers.jpg", game, &picture) ||
    cut_layers(&picture, taken, out);
  picture_free(&picture);
  if (layers_failed) return 1;
  const float scale = request_scale(&taken->request);
  ui_game_cover_draw_scrim(out->plate.pixels, out->plate.width, out->plate.height, scale);
  return draw_band(out, scale);
}

static int decode_titles(const struct art_job *taken, struct ui_game_cover *out) {
  enum ui_end_title titles[UI_COVER_IMAGES];
  const int count = ui_game_end_titles(taken->request.game, titles);
  struct picture atlas = {0};
  const float scale = request_scale(&taken->request) / TITLE_SOURCE_SCALE;
  int failed = !count || decode_named("end-titles-titles.jpg", &atlas);
  for (int i = 0; i < count && !failed; i++) {
    const struct game_art_cell cell = game_art_title_layout.cells[titles[i]];
    const int width = (int)lroundf((float)cell.width * scale);
    const int height = (int)lroundf((float)cell.height * scale);
    failed = allocate_picture(&out->images[i], width, height);
    if (!failed) out->image_count = i + 1;
    failed = failed || cut_layer(&atlas, game_art_title_layout.alpha_top, cell, &out->images[i]);
  }
  picture_free(&atlas);
  return failed;
}

static int decode_sprites(const struct art_job *taken, struct ui_game_cover *out) {
  const int game = taken->request.game;
  const struct game_art_sprites *layout = &game_art_sprite_layouts[game];
  struct picture atlas = {0};
  const float scale = request_scale(&taken->request) / SPRITE_SOURCE_SCALE;
  int failed = !layout->count || decode_game_file("sprites-%s.jpg", game, &atlas);
  for (int i = 0; i < layout->count && !failed; i++) {
    const struct game_art_cell cell = layout->cells[i];
    failed = allocate_picture(&out->images[i], (int)lroundf((float)cell.width * scale),
      (int)lroundf((float)cell.height * scale));
    if (!failed) out->image_count = i + 1;
    failed = failed || cut_layer(&atlas, layout->alpha_top, cell, &out->images[i]);
  }
  picture_free(&atlas);
  return failed;
}

static int cover_dropped(const struct art_job *taken) {
  pthread_mutex_lock(&art_lock);
  const int dropped = taken->part == PART_BUILD ? pending[PART_COVER]
    : taken->generation != generation || !cover_wanted;
  pthread_mutex_unlock(&art_lock);
  return dropped;
}

static float request_scale(const struct ui_game_art_request *request) {
  return (float)request->cover_width / UI_DESIGN_WIDTH;
}

static int decode_named(const char *name, struct picture *out) {
  size_t size = 0;
  unsigned char *bytes = art_source.read(name, &size);
  const int failed = !bytes || art_source.decode(bytes, size, out);
  free(bytes);
  return failed;
}

static int decode_game_file(const char *pattern, int game, struct picture *out) {
  char name[NAME_TEXT];
  snprintf(name, sizeof name, pattern, game_names[game]);
  return decode_named(name, out);
}

static int fit_plate(struct picture *source, const struct ui_game_art_request *request,
  struct ui_cover_picture *out) {
  const int same_size = source->width == request->cover_width &&
    source->height == request->cover_height;
  if (same_size) {
    *out = (struct ui_cover_picture){source->pixels, source->width, source->height};
    source->pixels = NULL;
    return 0;
  }
  if (allocate_picture(out, request->cover_width, request->cover_height)) return 1;
  picture_cover(source, out->pixels, out->width, out->height);
  return 0;
}

static int fit_field(struct picture *source, float scale, struct ui_cover_picture *out) {
  const int width = (int)lroundf((float)source->width * scale);
  const int height = (int)lroundf((float)source->height * scale);
  if (width == source->width && height == source->height) {
    *out = (struct ui_cover_picture){source->pixels, source->width, source->height};
    source->pixels = NULL;
    return 0;
  }
  if (allocate_picture(out, width, height)) return 1;
  picture_cover(source, out->pixels, out->width, out->height);
  return 0;
}

static int cut_layers(const struct picture *atlas, const struct art_job *taken,
  struct ui_game_cover *out) {
  const int game = taken->request.game;
  struct ui_cover_need needs[UI_COVER_IMAGES];
  const int count = ui_game_cover_needs(game, needs);
  const struct game_art_layout *layout = &game_art_layouts[game];
  const float screen_scale = request_scale(&taken->request);
  for (int i = 0; i < count; i++) {
    if (cover_dropped(taken)) return 1;
    const struct game_art_cell cell = layout->cells[needs[i].cell];
    const float scale = screen_scale * (float)needs[i].scale_percent / 100.0f;
    const int width = (int)lroundf((float)cell.width * scale);
    const int height = (int)lroundf((float)cell.height * scale);
    if (allocate_picture(&out->images[i], width, height)) return 1;
    out->image_count = i + 1;
    if (cut_layer(atlas, layout->alpha_top, cell, &out->images[i])) return 1;
  }
  return count < 2;
}

static int cut_layer(const struct picture *atlas, int alpha_top, struct game_art_cell cell,
  struct ui_cover_picture *out) {
  const int outside = cell.x < 0 || cell.y < 0 || alpha_top < 0 ||
    cell.x + cell.width > atlas->width || alpha_top + cell.y + cell.height > atlas->height;
  if (outside) return 1;
  const float step_x = (float)cell.width / (float)out->width;
  const float step_y = (float)cell.height / (float)out->height;
  for (int y = 0; y < out->height; y++) {
    const float source_y = ((float)y + 0.5f) * step_y - 0.5f;
    for (int x = 0; x < out->width; x++) {
      const float source_x = ((float)x + 0.5f) * step_x - 0.5f;
      out->pixels[y * out->width + x] = sample_layer(atlas, alpha_top, cell, source_x, source_y);
    }
  }
  return 0;
}

static uint32_t sample_layer(const struct picture *atlas, int alpha_top, struct game_art_cell cell,
  float x, float y) {
  const float clamped_x = fminf(fmaxf(x, 0), (float)(cell.width - 1));
  const float clamped_y = fminf(fmaxf(y, 0), (float)(cell.height - 1));
  const int left = (int)clamped_x;
  const int top = (int)clamped_y;
  const int right = left + 1 < cell.width ? left + 1 : left;
  const int bottom = top + 1 < cell.height ? top + 1 : top;
  const int across = (int)((clamped_x - (float)left) * 256);
  const int down = (int)((clamped_y - (float)top) * 256);
  const uint32_t *colour = atlas->pixels + (size_t)cell.y * (size_t)atlas->width + (size_t)cell.x;
  const uint32_t *alpha = colour + (size_t)alpha_top * (size_t)atlas->width;
  const size_t row_top = (size_t)top * (size_t)atlas->width;
  const size_t row_bottom = (size_t)bottom * (size_t)atlas->width;
  const uint32_t rgb = blend_rows(colour[row_top + left], colour[row_top + right],
    colour[row_bottom + left], colour[row_bottom + right], across, down);
  const uint32_t opacity = blend_rows(alpha[row_top + left], alpha[row_top + right],
    alpha[row_bottom + left], alpha[row_bottom + right], across, down) >> 8 & 0xff;
  if (opacity < ALPHA_CLEAR) return 0;
  return (opacity > ALPHA_SOLID ? 0xffu : opacity) << 24 | (rgb & 0xffffffu);
}

static uint32_t blend_rows(uint32_t top_left, uint32_t top_right, uint32_t bottom_left,
  uint32_t bottom_right, int across, int down) {
  uint32_t mixed = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    const int a = (int)(top_left >> shift & 0xff);
    const int b = (int)(top_right >> shift & 0xff);
    const int c = (int)(bottom_left >> shift & 0xff);
    const int d = (int)(bottom_right >> shift & 0xff);
    const int upper = a * 256 + (b - a) * across;
    const int lower = c * 256 + (d - c) * across;
    const int value = (upper * 256 + (lower - upper) * down + (1 << 15)) >> 16;
    mixed |= (uint32_t)value << shift;
  }
  return mixed;
}

static int draw_band(struct ui_game_cover *out, float scale) {
  const int height = out->images[COVER_LOGO_IMAGE].height;
  if (allocate_picture(&out->band, ui_game_cover_band_width(height, scale), height)) return 1;
  ui_game_cover_draw_band(out->band.pixels, out->band.width, out->band.height, scale);
  return 0;
}

static int allocate_picture(struct ui_cover_picture *out, int width, int height) {
  out->pixels = width > 0 && height > 0
    ? malloc((size_t)width * (size_t)height * sizeof *out->pixels) : NULL;
  out->width = out->pixels ? width : 0;
  out->height = out->pixels ? height : 0;
  return !out->pixels;
}

static size_t picture_bytes(const struct ui_cover_picture *picture) {
  return picture->pixels ? (size_t)picture->width * (size_t)picture->height * 4 : 0;
}

static void dim_pixels(uint32_t *pixels, size_t count, int percent) {
  const uint32_t scale = (uint32_t)(percent * 256 / 100);
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = pixels[i];
    const uint32_t red = ((pixel >> 16 & 0xff) * scale) >> 8;
    const uint32_t green = ((pixel >> 8 & 0xff) * scale) >> 8;
    const uint32_t blue = ((pixel & 0xff) * scale) >> 8;
    pixels[i] = 0xff000000u | red << 16 | green << 8 | blue;
  }
}

static void stage_result(enum ui_game_art kind, struct art_result result) {
  pthread_mutex_lock(&art_lock);
  forget_result(&staged[kind]);
  staged[kind] = result;
  pthread_mutex_unlock(&art_lock);
}

static void forget_result(struct art_result *result) {
  game_art_cover_free(&result->cover);
  memset(result, 0, sizeof *result);
}

static int decode_simple_thumb(int game, struct ui_cover_picture *out) {
  const struct game_art_blob *blob = &game_art_simple_thumbs[game];
  if (!blob->size) return 1;
  unsigned char *rgba = NULL;
  unsigned width = 0;
  unsigned height = 0;
  const unsigned failed = lodepng_decode32(&rgba, &width, &height, blob->bytes, blob->size);
  struct picture picture = {0};
  const int converted = !failed && !picture_from_rgba(rgba, (int)width, (int)height, &picture);
  free(rgba);
  if (!converted) return 1;
  *out = (struct ui_cover_picture){picture.pixels, picture.width, picture.height};
  return 0;
}

static int decode_detailed_thumb(int game, struct ui_cover_picture *out) {
  struct picture picture = {0};
  if (!art_source.read || decode_game_file("thumbs-%s.jpg", game, &picture)) return 1;
  *out = (struct ui_cover_picture){picture.pixels, picture.width, picture.height};
  return 0;
}

static int pack_present(void) {
  if (art_source.present) return art_source.present();
  return art_source.ready && art_source.ready();
}

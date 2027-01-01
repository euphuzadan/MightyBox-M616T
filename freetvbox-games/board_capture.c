#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "board_art.h"
#include "game_art_pack_files.h"
#include "lodepng/lodepng.h"
#include "runner_board.h"
#include "sprite_core.h"

#define REFRESH_MS 20
#define ZONE_FRAMES 1000
#define CLIP_FRAMES 250
#define PATH_LIMIT 512
#define ZONE_COUNT 3
#define SCENE_COUNT 4
#define SCENE_FRAMES 40
#define SCENE_STEPS 2
#define SCENE_METRES 300
#define SHEET_ZONES 10
#define SHEET_SETTLE_FRAMES 200
#define SHEET_PORTAL_LIMIT 600
#define SHEET_BEAM_FRAMES 30
#define BAIT_METRES 1500
#define BAIT_SEEDS 200
#define BAIT_FRAMES 160
#define BAIT_AIR_MS 340
#define ROPE_SCENES 10
#define ROPE_METRES 3000
#define ROPE_FRAME_LIMIT 400
#define ROPE_FRAMES_AFTER 60
#define ROPE_PRESS_MS 140

struct capture {
  const char *folder;
  const char *look;
  struct sprite_frame frame;
  uint32_t *times;
  int clip;
};

static const int zone_metres[ZONE_COUNT] = {0, 3000, 7000};
static const int zone_numbers[ZONE_COUNT] = {1, 4, 8};

struct scene {
  const char *name;
  int lives;
  int shields;
  int chip;
};

static const struct scene scenes[SCENE_COUNT] = {{"death", RUNNER_START_LIVES, 0, 0},
  {"shield", RUNNER_START_LIVES, 1, 0}, {"pop", RUNNER_START_LIVES, 0, 1},
  {"last-life", 1, 0, 0}};

static void play_zone(struct capture *capture, int zone);
static void play_scene(struct capture *capture, const struct scene *scene);
static void play_sheet(struct capture *capture);
static void play_sheet_zone(struct capture *capture, int zone);
static void play_sheet_portal(struct capture *capture);
static int portal_on_field(void);
static void play_bait(struct capture *capture);
static int stage_bait(void);
static int bait_cue_shown(const struct runner_game *game);
static void play_ropes(struct capture *capture);
static void play_rope_scene(struct capture *capture, int scene);
static void press_mid_window(int *due_ms);
static int ropes_behind(const struct runner_game *game);
static void stage(const struct scene *scene);
static void autopilot(void);
static uint32_t timed_step(struct capture *capture);
static void report(const struct capture *capture, int zone, int frames);
static void save_png(const struct capture *capture, const char *name);
static uint64_t now_us(void);
static int ascending(const void *a, const void *b);

int main(int argc, char **argv) {
  if (argc < 4) {
    fprintf(stderr, "usage: board-capture <folder> <width> <height> [plain] [clip]\n");
    return 64;
  }
  const int width = atoi(argv[2]);
  const int height = atoi(argv[3]);
  const int plain = argc > 4 && !strcmp(argv[4], "plain");
  struct capture capture = {argv[1], plain ? "plain" : "art",
    {calloc((size_t)width * (size_t)height, sizeof(uint32_t)), width, height, width},
    calloc(ZONE_FRAMES, sizeof(uint32_t)), argc > 5 && !strcmp(argv[5], "clip")};
  const uint64_t load_started = now_us();
  struct runner_art_files art;
  board_art_read(plain ? NULL : GAME_ART_PACK_HOST_DIRECTORY, &art);
  const int failed = runner_board_start(width, height, &art);
  board_art_free(&art);
  if (failed) return 1;
  printf("BOARD CAPTURE LOAD_US=%llu ART=%d\n", (unsigned long long)(now_us() - load_started),
    runner_board_has_art());
  const int effects = argc > 5 && !strcmp(argv[5], "effects");
  if (argc > 5 && !strcmp(argv[5], "bait")) {
    play_bait(&capture);
    runner_board_stop();
    free(capture.frame.pixels);
    free(capture.times);
    return 0;
  }
  if (argc > 5 && !strcmp(argv[5], "ropes")) {
    play_ropes(&capture);
    runner_board_stop();
    free(capture.frame.pixels);
    free(capture.times);
    return 0;
  }
  if (argc > 5 && !strcmp(argv[5], "sheet")) {
    play_sheet(&capture);
    runner_board_stop();
    free(capture.frame.pixels);
    free(capture.times);
    return 0;
  }
  for (int i = 0; effects && i < SCENE_COUNT; i++) play_scene(&capture, &scenes[i]);
  for (int zone = 0; !effects && zone < ZONE_COUNT; zone++) play_zone(&capture, zone);
  runner_board_stop();
  free(capture.frame.pixels);
  free(capture.times);
  return 0;
}

static void play_zone(struct capture *capture, int zone) {
  runner_board_restart(5, 400);
  if (zone_metres[zone]) runner_board_jump_to(zone_metres[zone]);
  const int frames = capture->clip ? CLIP_FRAMES : ZONE_FRAMES;
  for (int i = 0; i < frames; i++) {
    if (runner_board_game()->over) runner_board_restart(7 + (uint32_t)i, 400);
    capture->times[i] = timed_step(capture);
    char name[64];
    const int still = !capture->clip && (i == 200 || i == 600 || i == 900);
    if (still) snprintf(name, sizeof name, "runner-sprites-%s-%dp-zone%d-%03d", capture->look,
      capture->frame.height * 4 / 3, zone_numbers[zone], i);
    if (capture->clip) snprintf(name, sizeof name, "clip-%s-z%d-%04d", capture->look,
      zone_numbers[zone], i);
    if (still || capture->clip) save_png(capture, name);
  }
  report(capture, zone_numbers[zone], frames);
}

static void play_scene(struct capture *capture, const struct scene *scene) {
  runner_board_restart(5, 0);
  stage(scene);
  for (int i = 0; i < SCENE_FRAMES; i++) {
    for (int step = 0; step < SCENE_STEPS; step++) {
      const uint64_t started = now_us();
      runner_board_advance(REFRESH_MS);
      runner_board_draw(&capture->frame, REFRESH_MS);
      capture->times[i] = (uint32_t)(now_us() - started);
    }
    char name[64];
    snprintf(name, sizeof name, "effects-%s-%03d", scene->name, i);
    save_png(capture, name);
  }
  report(capture, 0, SCENE_FRAMES);
}

static void play_sheet(struct capture *capture) {
  runner_board_restart(5, 400);
  char name[64];
  for (int i = 0; i < SHEET_BEAM_FRAMES; i++) {
    timed_step(capture);
    if (i % 6 != 5) continue;
    snprintf(name, sizeof name, "runner-sheet-%s-beam-%02d", capture->look, i);
    save_png(capture, name);
  }
  for (int zone = 1; zone <= SHEET_ZONES; zone++) play_sheet_zone(capture, zone);
  play_sheet_portal(capture);
}

static void play_sheet_zone(struct capture *capture, int zone) {
  runner_board_restart(5 + (uint32_t)zone, 400);
  if (zone > 1) runner_board_jump_to((zone - 1) * RUNNER_ZONE_METRES);
  for (int i = 0; i < SHEET_SETTLE_FRAMES; i++) {
    if (runner_board_game()->over) runner_board_restart(9 + (uint32_t)i, 400);
    timed_step(capture);
  }
  char name[64];
  snprintf(name, sizeof name, "runner-sheet-%s-zone%02d", capture->look, zone);
  save_png(capture, name);
}

static void play_sheet_portal(struct capture *capture) {
  for (int phrase = 0; phrase < runner_phrase_count(); phrase++) {
    struct runner_game *game = runner_board_stage();
    runner_start_phrases(game, 3, 4000, phrase, phrase);
    game->best_metres = 400;
    for (int i = 0; i < SHEET_PORTAL_LIMIT && !runner_board_game()->over; i++) {
      timed_step(capture);
      if (!portal_on_field()) continue;
      char name[64];
      snprintf(name, sizeof name, "runner-sheet-%s-portal", capture->look);
      save_png(capture, name);
      return;
    }
  }
}

static int portal_on_field(void) {
  const struct runner_portal *portal = &runner_board_game()->portal;
  return portal->shown && portal->x > RUNNER_X + 120.0f && portal->x < RUNNER_X + 360.0f;
}

static void play_bait(struct capture *capture) {
  if (!stage_bait()) {
    fprintf(stderr, "board-capture: no bait found\n");
    return;
  }
  int air_ms = -1;
  for (int i = 0; i < BAIT_FRAMES && !runner_board_game()->over; i++) {
    const struct runner_game *game = runner_board_game();
    const int bait = runner_bait_due(game);
    if (bait && game->grounded && air_ms < 0) {
      runner_board_press();
      air_ms = 0;
    }
    if (bait && !game->grounded && air_ms >= BAIT_AIR_MS) runner_board_press();
    if (air_ms >= 0) air_ms += REFRESH_MS;
    capture->times[i] = timed_step(capture);
    char name[64];
    snprintf(name, sizeof name, "bait-%s-%03d", capture->look, i);
    save_png(capture, name);
  }
  report(capture, 0, BAIT_FRAMES);
}

static int stage_bait(void) {
  for (int phrase = 0; phrase < runner_phrase_count(); phrase++) {
    for (uint32_t seed = 1; seed <= BAIT_SEEDS; seed++) {
      struct runner_game *game = runner_board_stage();
      runner_start_phrases(game, seed, BAIT_METRES, phrase, 0);
      game->best_metres = 0;
      if (bait_cue_shown(game)) return 1;
    }
  }
  return 0;
}

static int bait_cue_shown(const struct runner_game *game) {
  for (int i = 0; i < game->cue_count; i++) {
    if (game->cues[i].extra == RUNNER_BAIT_CUE) return 1;
  }
  return 0;
}

static void play_ropes(struct capture *capture) {
  for (int scene = 0; scene < ROPE_SCENES; scene++) play_rope_scene(capture, scene);
}

static void play_rope_scene(struct capture *capture, int scene) {
  struct runner_game *game = runner_board_stage();
  const int phrase = runner_phrase_count() - ROPE_SCENES + scene;
  runner_start_phrases(game, 5, ROPE_METRES, phrase, 0);
  game->best_metres = 0;
  int due_ms = -1;
  int frames = 0;
  int after = 0;
  while (frames < ROPE_FRAME_LIMIT && after < ROPE_FRAMES_AFTER) {
    press_mid_window(&due_ms);
    const uint64_t started = now_us();
    runner_board_advance(REFRESH_MS);
    runner_board_draw(&capture->frame, REFRESH_MS);
    capture->times[frames] = (uint32_t)(now_us() - started);
    char name[64];
    snprintf(name, sizeof name, "ropes-%s-%d-%03d", capture->look, scene, frames++);
    save_png(capture, name);
    after += ropes_behind(game);
  }
  report(capture, scene, frames);
}

static void press_mid_window(int *due_ms) {
  const struct runner_game *game = runner_board_game();
  const int due = runner_press_due(game) || runner_extra_due(game);
  *due_ms = !due ? -1 : *due_ms < 0 ? 0 : *due_ms + REFRESH_MS;
  if (*due_ms < ROPE_PRESS_MS) return;
  runner_board_press();
  *due_ms = -1;
}

static int ropes_behind(const struct runner_game *game) {
  if (!game->grounded) return 0;
  for (int i = 0; i < RUNNER_ROPES; i++) {
    if (game->ropes[i].shown && !game->ropes[i].spent && game->ropes[i].x > RUNNER_X) return 0;
  }
  return game->ropes[0].spent;
}

static void stage(const struct scene *scene) {
  struct runner_game *game = runner_board_stage();
  game->hazard_count = 0;
  game->platform_count = 0;
  game->cue_count = 0;
  memset(game->pickups, 0, sizeof game->pickups);
  memset(game->ropes, 0, sizeof game->ropes);
  memset(game->flyers, 0, sizeof game->flyers);
  memset(&game->portal, 0, sizeof game->portal);
  game->forced_count = 0;
  game->course_end = 1e9f;
  game->clear_from = 1e9f;
  game->running = 1;
  game->beam_ms = 0;
  game->metres = SCENE_METRES;
  game->next_milestone = SCENE_METRES + RUNNER_MILESTONE_METRES;
  game->next_bonus = SCENE_METRES + RUNNER_BONUS_LIFE_METRES;
  game->lives = scene->lives;
  game->shields = scene->shields;
  if (scene->chip) {
    game->pickups[0] = (struct runner_pickup){RUNNER_X + 160.0f - RUNNER_PICKUP_SIZE / 2,
      (RUNNER_SIZE - RUNNER_PICKUP_SIZE) / 2, 1, RUNNER_YELLOW_CHIP, 0};
    return;
  }
  game->hazards[game->hazard_count++] = (struct runner_hazard){RUNNER_X + 200.0f, RUNNER_CHIP,
    RUNNER_STACK, 2, 0};
}

static void autopilot(void) {
  const struct runner_game *game = runner_board_game();
  if (runner_press_due(game) || runner_extra_due(game)) runner_board_press();
}

static uint32_t timed_step(struct capture *capture) {
  const uint64_t started = now_us();
  autopilot();
  runner_board_advance(REFRESH_MS);
  runner_board_draw(&capture->frame, REFRESH_MS);
  return (uint32_t)(now_us() - started);
}

static void report(const struct capture *capture, int zone, int frames) {
  uint64_t total = 0;
  for (int i = 0; i < frames; i++) total += capture->times[i];
  qsort(capture->times, (size_t)frames, sizeof capture->times[0], ascending);
  printf("BOARD CAPTURE SCENE=game:runner-sprites LOOK=%s WIDTH=%d HEIGHT=%d ZONE=%d FRAMES=%d "
    "RENDER_US_MEAN=%llu RENDER_US_P95=%u RENDER_US_MAX=%u\n", capture->look, capture->frame.width,
    capture->frame.height, zone, frames, (unsigned long long)(total / (uint64_t)frames),
    capture->times[(frames * 95 + 99) / 100 - 1], capture->times[frames - 1]);
}

static void save_png(const struct capture *capture, const char *name) {
  const struct sprite_frame *frame = &capture->frame;
  const size_t count = (size_t)frame->width * (size_t)frame->height;
  unsigned char *rgba = malloc(count * 4);
  if (!rgba) return;
  for (size_t i = 0; i < count; i++) {
    const uint32_t pixel = frame->pixels[i];
    rgba[i * 4] = (unsigned char)(pixel >> 16);
    rgba[i * 4 + 1] = (unsigned char)(pixel >> 8);
    rgba[i * 4 + 2] = (unsigned char)pixel;
    rgba[i * 4 + 3] = 0xff;
  }
  char path[PATH_LIMIT];
  snprintf(path, sizeof path, "%s/%s.png", capture->folder, name);
  if (!lodepng_encode32_file(path, rgba, (unsigned)frame->width, (unsigned)frame->height)) {
    if (!capture->clip) printf("%s\n", path);
  }
  free(rgba);
}

static uint64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
}

static int ascending(const void *a, const void *b) {
  const uint32_t left = *(const uint32_t *)a;
  const uint32_t right = *(const uint32_t *)b;
  return (left > right) - (left < right);
}

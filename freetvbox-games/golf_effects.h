#ifndef FREETVBOX_GOLF_EFFECTS_H
#define FREETVBOX_GOLF_EFFECTS_H

#include <stdint.h>
#include "sprite_core.h"
#include "sprite_sheet.h"
#include "ui_game_players.h"
#include "ui_golf_rules.h"

#define GOLF_ZONE_SAND 1
#define GOLF_WATER_RESET_MS 950

struct golf_effects_view {
  int board_px;
  int board_tall;
  const struct sprite_sheet *sheet;
  const uint8_t *zones;
  int balls;
};

int golf_effects_start(const struct golf_effects_view *view, const struct golf_hole *hole);
void golf_effects_hit(const struct golf_game *game);
void golf_effects_advance(const struct golf_game *game, int elapsed_ms, int rolling);
void golf_effects_splash(const struct golf_game *game);
void golf_effects_draw_ground(const struct sprite_frame *frame);
void golf_effects_draw_air(const struct sprite_frame *frame);
void golf_effects_draw_ball(const struct sprite_frame *frame, float x, float y, float scale,
  int opacity);
void golf_effects_draw_shadow(const struct sprite_frame *frame, float x, float y, float scale);
void golf_effects_use_ball(int ball);
void golf_effects_draw_resting(const struct sprite_frame *frame, int ball, float x, float y);
int golf_effects_ball_sinking(void);
void golf_effects_drop(void);
void golf_effects_draw_dropped(const struct sprite_frame *frame, float x, float y, float scale,
  int step);
int golf_effects_reset_age_ms(void);
void golf_effects_stop(void);

#endif

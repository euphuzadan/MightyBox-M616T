#ifndef FREETVBOX_PAD_PLAYERS_H
#define FREETVBOX_PAD_PLAYERS_H

#include <stdint.h>
#include "ui.h"

#define PAD_PLAYERS 2
#define PAD_QUIET_MS 700
#define PAD_SETTLE_MS 60

struct pad_links {
  int connected[PAD_PLAYERS];
  int saved_number[PAD_PLAYERS];
  uint32_t held[PAD_PLAYERS];
};

struct pad_scene {
  int game_open;
  int file_showing;
  int built_in_showing;
  int paused;
  int ok_pauses;
  int built_in_for_two;
  int player_to_play;
};

struct pad_seat {
  int connected;
  int player;
  int played;
  int guarded;
  int64_t quiet_from_ms;
  uint32_t held;
  uint32_t ignored;
  uint8_t down[UI_KEY_COUNT];
};

struct pad_players {
  struct pad_seat seats[PAD_PLAYERS];
  struct pad_scene scene;
  int64_t showing_from_ms;
  int opener;
};

int pad_players_update(struct pad_players *players, const struct pad_links *links,
  const struct pad_scene *scene, int64_t now_ms);
int pad_players_take_press(struct pad_players *players, int pad, enum ui_key key,
  const struct pad_scene *scene, int64_t now_ms);
int pad_players_take_release(struct pad_players *players, int pad, enum ui_key key);
int pad_players_number(const struct pad_players *players, int pad);
int pad_players_both(const struct pad_players *players);
uint32_t pad_players_buttons(const struct pad_players *players, int player);

#endif

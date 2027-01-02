#include "pads.h"
#include "bluetooth.h"
#include "game_screen.h"
#include "monotonic.h"
#include "pad_players.h"

static struct pad_players players;

static struct pad_scene scene_now(void);

void pads_poll(void) {
  struct pad_links links;
  bluetooth_pad_links(&links);
  const struct pad_scene scene = scene_now();
  if (pad_players_update(&players, &links, &scene, monotonic_ms())) ui_game_interrupt();
  ui_games_note_pads(pad_players_both(&players));
}

/* The held-button shortcut bypasses UI_KEY_MENU. Attribute the transition
   before polling again so only the other pad gets the quiet-time guard. */
void pads_file_options_opened(int player) {
  if (!ui_game_paused() || !players.scene.file_showing) return;
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    const struct pad_seat *seat = &players.seats[pad];
    if (seat->connected && seat->player == player) {
      players.opener = pad + 1;
      pads_poll();
      return;
    }
  }
}

int pads_take_press(int pad, enum ui_key key) {
  const struct pad_scene scene = scene_now();
  return pad_players_take_press(&players, pad, key, &scene, monotonic_ms());
}

int pads_take_release(int pad, enum ui_key key) {
  return pad_players_take_release(&players, pad, key);
}

int pads_player(int pad) {
  return pad_players_number(&players, pad);
}

int pads_newly_pressed(void) {
  static uint32_t held_before[PAD_PLAYERS];
  struct pad_links links;
  bluetooth_pad_links(&links);
  int pressed = 0;
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    pressed |= game_pad_newly_pressed(links.held[pad], &held_before[pad]);
  }
  return pressed;
}

uint32_t pads_game_buttons(int player) {
  return pad_players_buttons(&players, player);
}

static struct pad_scene scene_now(void) {
  return (struct pad_scene){ui_game_playing(), ui_game_file_showing(), ui_game_built_in_showing(),
    ui_game_paused(), ui_game_ok_pauses(), ui_game_for_two(), ui_game_player_to_play()};
}

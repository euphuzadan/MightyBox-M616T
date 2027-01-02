#include "pad_players.h"

static void number_pads(struct pad_players *players, const struct pad_links *links);
static void seat_new_pads(struct pad_players *players, const struct pad_links *links);
static void seat_pad(struct pad_players *players, int pad);
static void note_scene(struct pad_players *players, const struct pad_scene *scene, int64_t now_ms);
static void guard_menu(struct pad_players *players, int64_t now_ms);
static void note_held(struct pad_players *players, const struct pad_links *links, int64_t now_ms);
static int plays_built_in(const struct pad_players *players, int pad);

int pad_players_update(struct pad_players *players, const struct pad_links *links,
  const struct pad_scene *scene, int64_t now_ms) {
  const int opens = scene->game_open && !players->scene.game_open;
  const int showing = scene->file_showing || scene->built_in_showing;
  int player_left = 0;
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    const struct pad_seat *seat = &players->seats[pad];
    const int plays = seat->played || (scene->built_in_showing && scene->built_in_for_two);
    player_left |= showing && seat->connected && !links->connected[pad] && plays;
  }
  if (opens || !scene->game_open) number_pads(players, links);
  else seat_new_pads(players, links);
  note_scene(players, scene, now_ms);
  note_held(players, links, now_ms);
  return player_left;
}

int pad_players_take_press(struct pad_players *players, int pad, enum ui_key key,
  const struct pad_scene *scene, int64_t now_ms) {
  note_scene(players, scene, now_ms);
  struct pad_seat *seat = &players->seats[pad];
  const int opens_menu = key == UI_KEY_MENU;
  const int pauses = opens_menu || key == UI_KEY_BACK || (key == UI_KEY_OK && scene->ok_pauses);
  if (scene->file_showing && !opens_menu) return 0;
  const int on_both_pads = opens_menu || (scene->built_in_for_two && key == UI_KEY_BACK);
  if (scene->built_in_showing && !on_both_pads && !plays_built_in(players, pad)) return 0;
  if (seat->guarded) {
    seat->quiet_from_ms = now_ms;
    return 0;
  }
  if (scene->built_in_showing) seat->played = 1;
  if (pauses) players->opener = pad + 1;
  seat->down[key] = 1;
  return 1;
}

int pad_players_take_release(struct pad_players *players, int pad, enum ui_key key) {
  struct pad_seat *seat = &players->seats[pad];
  const int was_down = seat->down[key];
  seat->down[key] = 0;
  const int turns = players->scene.built_in_showing && players->scene.built_in_for_two;
  return was_down && (!turns || plays_built_in(players, pad));
}

int pad_players_number(const struct pad_players *players, int pad) {
  return pad_players_both(players) ? players->seats[pad].player : 0;
}

int pad_players_both(const struct pad_players *players) {
  return players->seats[0].connected && players->seats[1].connected;
}

uint32_t pad_players_buttons(const struct pad_players *players, int player) {
  if (!players->scene.file_showing) return 0;
  uint32_t buttons = 0;
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    const struct pad_seat *seat = &players->seats[pad];
    if (seat->connected && seat->player == player) buttons |= seat->held & ~seat->ignored;
  }
  return buttons;
}

static void number_pads(struct pad_players *players, const struct pad_links *links) {
  const int both = links->connected[0] && links->connected[1];
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    struct pad_seat *seat = &players->seats[pad];
    seat->connected = links->connected[pad];
    seat->played = 0;
    seat->player = !seat->connected ? 0 : both ? links->saved_number[pad] : 1;
  }
}

static void seat_new_pads(struct pad_players *players, const struct pad_links *links) {
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    if (!links->connected[pad]) players->seats[pad].connected = 0;
  }
  for (int numbered = 1; numbered >= 0; numbered--) {
    for (int pad = 0; pad < PAD_PLAYERS; pad++) {
      const struct pad_seat *seat = &players->seats[pad];
      const int arrives = links->connected[pad] && !seat->connected;
      if (arrives && (seat->player > 0) == numbered) seat_pad(players, pad);
    }
  }
}

static void seat_pad(struct pad_players *players, int pad) {
  struct pad_seat *seat = &players->seats[pad];
  const struct pad_seat *other = &players->seats[!pad];
  const int taken = other->connected ? other->player : 0;
  const int wanted = seat->player ? seat->player : 1;
  seat->connected = 1;
  seat->player = wanted == taken ? PAD_PLAYERS + 1 - taken : wanted;
}

static void note_scene(struct pad_players *players, const struct pad_scene *scene,
  int64_t now_ms) {
  const int resumes = scene->file_showing && !players->scene.file_showing;
  const int pauses = scene->paused && !players->scene.paused;
  if (resumes) players->showing_from_ms = now_ms;
  if (pauses) guard_menu(players, now_ms);
  players->opener = 0;
  for (int pad = 0; pad < PAD_PLAYERS && !scene->paused; pad++) players->seats[pad].guarded = 0;
  players->scene = *scene;
}

static void guard_menu(struct pad_players *players, int64_t now_ms) {
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    struct pad_seat *seat = &players->seats[pad];
    seat->guarded = players->opener != pad + 1;
    seat->quiet_from_ms = now_ms;
  }
}

static void note_held(struct pad_players *players, const struct pad_links *links,
  int64_t now_ms) {
  const int settling = now_ms - players->showing_from_ms < PAD_SETTLE_MS;
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    struct pad_seat *seat = &players->seats[pad];
    seat->held = seat->connected ? links->held[pad] : 0;
    if (!players->scene.file_showing || settling) seat->ignored |= seat->held;
    seat->ignored &= seat->held;
    if (players->scene.file_showing && (seat->held & ~seat->ignored)) seat->played = 1;
    if (seat->held) seat->quiet_from_ms = now_ms;
    if (now_ms - seat->quiet_from_ms >= PAD_QUIET_MS) seat->guarded = 0;
  }
}

static int plays_built_in(const struct pad_players *players, int pad) {
  if (!players->seats[!pad].connected) return 1;
  const int player = players->seats[pad].player;
  if (!players->scene.built_in_for_two) return player == 1;
  return !players->scene.player_to_play || player == players->scene.player_to_play;
}

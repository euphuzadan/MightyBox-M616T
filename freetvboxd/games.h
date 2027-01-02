#ifndef FREETVBOX_GAMES_H
#define FREETVBOX_GAMES_H

#include "game_session.h"
#include "ui.h"

void games_start(void);
void games_poll(void);
void games_close(void);
int games_frame(struct game_frame *frame);
int games_board_playing(struct ui_board_place *place);
void games_board_refresh(uint32_t refresh);
int games_board_frame(struct game_board_frame *frame, uint32_t refresh, int (*keep_waiting)(void));
void games_board_frame_done(void);
enum game_system games_playing_system(void);
int games_hold_key(enum ui_key key, int64_t until_ms);
void games_keep_key(enum ui_key key, int64_t until_ms);
void games_lift_key(enum ui_key key);
void games_describe_json(char *out, size_t size);
int games_files(const struct ui_game_file **files);
unsigned games_files_generation(void);

#endif

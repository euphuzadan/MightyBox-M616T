#ifndef FREETVBOX_SECOND_PICTURE_H
#define FREETVBOX_SECOND_PICTURE_H

#include "mosaic.h"

#define MAKERS_PICTURE 0
#define SECOND_PICTURE 1

int second_picture_main_is_hd(void);
int second_picture_open_main_at_hd(void);
void second_picture_give_main_back(void);
int second_picture_open(const struct mosaic_tile_spec specs[PIP_PICTURES],
  const struct mosaic_place places[PIP_PICTURES]);
int second_picture_restart(const struct mosaic_tile_spec *spec);
int second_picture_start_main(const struct mosaic_tile_spec *spec);
int second_picture_main_is_ours(void);
uint16_t second_picture_sound_pid(int picture);
void second_picture_choose_sound(int picture, uint16_t pid, uint32_t codec);
int second_picture_place(const struct mosaic_place places[PIP_PICTURES], int big);
int second_picture_close(void);
int second_picture_is_open(void);
void second_picture_log(const char *when);

#endif

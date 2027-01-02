#ifndef FREETVBOX_VOLUME_H
#define FREETVBOX_VOLUME_H

#include "tv_volume.h"
#include "ui.h"

void volume_load(const char *path);
void volume_apply(void);
void volume_silence(int silent);
void volume_read(int *level, int *muted, int *silenced);
int volume_handles(enum ui_key key);
int volume_box_first(enum volume_order order);
void volume_stand_in(enum volume_order order, int *level, int *muted);
void volume_return_to_usual(void);
int volume_enter_places(int in_game, int in_locked_kids);
void volume_press(enum ui_key key, int *level, int *muted);

#endif

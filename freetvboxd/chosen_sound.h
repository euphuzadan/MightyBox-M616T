#ifndef FREETVBOX_CHOSEN_SOUND_H
#define FREETVBOX_CHOSEN_SOUND_H

#include <stdint.h>

#define CHOSEN_SOUND_NONE 2

int chosen_sound_to_picture(int picture);
int chosen_sound_to_maker(void);
void chosen_sound_rest(void);
void chosen_sound_give_back(void);
void chosen_sound_let_maker_stop(void);
void chosen_sound_maker_stopped(int comes_again);
void chosen_sound_take_over(void);
void chosen_sound_plays_through(int (*maker_stop)(void), int *stopped);
int chosen_sound_plays(int picture);
int chosen_sound_rests(void);
int chosen_sound_lost(void);
int chosen_sound_is_ours(void);
uint32_t chosen_sound_frames(void);

#endif

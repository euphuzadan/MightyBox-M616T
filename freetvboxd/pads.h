#ifndef FREETVBOX_PADS_H
#define FREETVBOX_PADS_H

#include <stdint.h>
#include "ui.h"

void pads_poll(void);
void pads_file_options_opened(int player);
int pads_take_press(int pad, enum ui_key key);
int pads_take_release(int pad, enum ui_key key);
int pads_player(int pad);
int pads_newly_pressed(void);
uint32_t pads_game_buttons(int player);

#endif

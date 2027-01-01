#ifndef FREETVBOX_DISPLAY_OUTPUT_H
#define FREETVBOX_DISPLAY_OUTPUT_H

#include <stddef.h>
#include "output_format.h"
#include "ui.h"

void display_output_choose(enum ui_resolution resolution, enum ui_picture_rate rate);
void display_output_start(void);
int display_output_wants_sharp_ui(void);
void display_output_note_hotplug(void);
void display_output_poll(void);
void display_output_rest(int resting);
void display_output_try(enum ui_resolution setting);
void display_output_try_rate(enum ui_picture_rate rate);
void display_output_answer(int keep);
void display_output_cancel_trial(void);
void display_output_set_game_rate(int sixty_hertz);
void display_output_set_pip(int open, int needs_full_hd);
int display_output_in_4k(void);
void display_banner_format(char *out, size_t size, char *brief, size_t capacity, unsigned width, unsigned height);
int display_output_make_ready_for_pip(void);
int display_output_request_4k_trial(int hertz, int seconds);
int display_output_offer_due(void);
void display_output_describe_offer(struct ui_notice *notice);
void display_output_answer_offer(int accepted);
int display_output_sharp_menus_due(void);
void display_output_sharp_menus_told(void);
enum output_shown display_output_shown(void);
int display_output_shown_hertz(void);
void display_output_describe_json(char *out, size_t size);

#endif

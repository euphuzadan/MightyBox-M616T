#ifndef FREETVBOX_REMOTE_BUTTONS_H
#define FREETVBOX_REMOTE_BUTTONS_H

#include <stdint.h>
#include "remote.h"
#include "ui.h"

#define REMOTE_BUTTON_NONE -1

void remote_buttons_load(const char *path);
struct ui_button_choice remote_button_choice(int button);
int remote_button_set(int button, const struct ui_button_choice *choice);
int remote_button_choice_valid(const struct ui_button_choice *choice);
int remote_button_available(int button);
int remote_buttons_full(void);
int remote_buttons_use_other_remote(void);
int remote_button_learn(uint32_t code);
int remote_button_forget(int button);
uint32_t remote_button_code(int button);
int remote_button_code_usable(uint32_t code);
enum ui_key remote_button_extra_key(uint32_t code);
int remote_button_held(enum ui_key key, const struct remote_signal *signal);
void remote_button_wait_for_end(enum ui_key key, int64_t at_ms);

#endif

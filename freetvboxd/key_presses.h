#ifndef FREETVBOX_KEY_PRESSES_H
#define FREETVBOX_KEY_PRESSES_H

#include "infrared_hold.h"
#include "key_dedupe.h"
#include "remote.h"
#include "ui.h"

struct key_presses {
  struct key_dedupe last;
  struct infrared_hold infrared;
};

struct key_press {
  enum ui_key key;
  enum key_source source;
  int accepted;
  int starts;
};

struct key_press key_presses_hear(struct key_presses *presses, const struct remote_signal *signal);
enum ui_key key_presses_key(const struct remote_signal *signal);
enum key_source key_presses_source(uint32_t code);

#endif

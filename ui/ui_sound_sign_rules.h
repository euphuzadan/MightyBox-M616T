#ifndef FREETVBOX_UI_SOUND_SIGN_RULES_H
#define FREETVBOX_UI_SOUND_SIGN_RULES_H

#include <stdint.h>
#include "ui.h"

#define UI_SOUND_SIGN_DELAY_MS 500
#define UI_SOUND_SIGN_WHOLE_MS 10000

enum ui_sound_sign_place { UI_SOUND_SIGN_NOWHERE, UI_SOUND_SIGN_LIVE, UI_SOUND_SIGN_MENU };
enum ui_sound_sign_look { UI_SOUND_SIGN_HIDDEN, UI_SOUND_SIGN_WHOLE, UI_SOUND_SIGN_ICON };

struct ui_sound_sign {
  int silent;
  int at_zero;
  uint32_t silent_since_ms;
  int seen;
  uint32_t seen_since_ms;
};

struct ui_sound_sign_width {
  int whole;
  int at_zero;
  enum ui_sound_hint hint;
};

enum ui_sound_sign_look ui_sound_sign_step(struct ui_sound_sign *sign,
  const struct ui_box_sound *sound, enum ui_sound_sign_place place, uint32_t now_ms);
const char *ui_sound_sign_words(const struct ui_box_sound *sound);
int ui_sound_sign_width_known(const struct ui_sound_sign_width *width,
  const struct ui_box_sound *sound);
void ui_sound_sign_note_width(struct ui_sound_sign_width *width, const struct ui_box_sound *sound,
  int whole);
enum ui_sound_sign_look ui_sound_sign_look_in(const struct ui_sound_sign_width *width, int room);

#endif

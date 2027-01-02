#include "ui_sound_sign_rules.h"

static void note_sound(struct ui_sound_sign *sign, const struct ui_box_sound *sound,
  uint32_t now_ms);
static int zero_is_silent(const struct ui_sound_sign *sign, const struct ui_box_sound *sound);

enum ui_sound_sign_look ui_sound_sign_step(struct ui_sound_sign *sign,
  const struct ui_box_sound *sound, enum ui_sound_sign_place place, uint32_t now_ms) {
  note_sound(sign, sound, now_ms);
  const int settled = sign->silent && now_ms - sign->silent_since_ms >= UI_SOUND_SIGN_DELAY_MS;
  if (!settled || place == UI_SOUND_SIGN_NOWHERE) return UI_SOUND_SIGN_HIDDEN;
  if (!sign->seen) sign->seen_since_ms = now_ms;
  sign->seen = 1;
  const int is_new = now_ms - sign->seen_since_ms < UI_SOUND_SIGN_WHOLE_MS;
  return place == UI_SOUND_SIGN_MENU || is_new ? UI_SOUND_SIGN_WHOLE : UI_SOUND_SIGN_ICON;
}

const char *ui_sound_sign_words(const struct ui_box_sound *sound) {
  return sound->muted ? "Muted" : "Volume 0";
}

int ui_sound_sign_width_known(const struct ui_sound_sign_width *width,
  const struct ui_box_sound *sound) {
  return width->whole && width->at_zero == !sound->muted && width->hint == sound->hint;
}

void ui_sound_sign_note_width(struct ui_sound_sign_width *width, const struct ui_box_sound *sound,
  int whole) {
  *width = (struct ui_sound_sign_width){.whole = whole, .at_zero = !sound->muted,
    .hint = sound->hint};
}

enum ui_sound_sign_look ui_sound_sign_look_in(const struct ui_sound_sign_width *width, int room) {
  return width->whole > room ? UI_SOUND_SIGN_ICON : UI_SOUND_SIGN_WHOLE;
}

static void note_sound(struct ui_sound_sign *sign, const struct ui_box_sound *sound,
  uint32_t now_ms) {
  const int at_zero = !sound->muted;
  if (!sound->muted && !zero_is_silent(sign, sound)) {
    *sign = (struct ui_sound_sign){0};
    return;
  }
  if (sign->silent && sign->at_zero == at_zero) return;
  *sign = (struct ui_sound_sign){.silent = 1, .at_zero = at_zero,
    .silent_since_ms = sign->silent ? sign->silent_since_ms : now_ms};
}

static int zero_is_silent(const struct ui_sound_sign *sign, const struct ui_box_sound *sound) {
  if (sound->level || sound->path == UI_SOUND_PATH_BITSTREAM) return 0;
  return sound->path == UI_SOUND_PATH_BOX_VOLUME || (sign->silent && sign->at_zero);
}

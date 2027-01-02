#ifndef FREETVBOX_VOICE_SOUNDS_H
#define FREETVBOX_VOICE_SOUNDS_H

#include <stddef.h>

#define VOICE_SOUNDS_ROOM 80
#define VOICE_SOUNDS_LETTERS 128

struct voice_sounds {
  const char *text;
  int length;
};

struct voice_sounds_costs {
  unsigned char change[VOICE_SOUNDS_LETTERS][VOICE_SOUNDS_LETTERS];
  unsigned char left_out[VOICE_SOUNDS_LETTERS];
};

void voice_sounds_costs(struct voice_sounds_costs *out);
void voice_sounds_spell(const char *text, char *out, size_t size);
int voice_sounds_likeness(const struct voice_sounds_costs *costs, const struct voice_sounds *a,
  const struct voice_sounds *b, int least);

#endif

#ifndef FREETVBOX_VOICE_USE_H
#define FREETVBOX_VOICE_USE_H

#include "voice_rank.h"

#define VOICE_USE_KEPT 180

void voice_use_load(const char *path);
void voice_use_note(uint32_t key);
int voice_use_copy(struct voice_use *out, int room);

#endif

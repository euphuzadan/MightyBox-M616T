#ifndef FREETVBOX_VOICE_RANK_THREAD_H
#define FREETVBOX_VOICE_RANK_THREAD_H

#include "voice_rank_box.h"

int voice_rank_start(void);
int voice_rank_offer(const struct voice_catalogue_sources *sources);
int voice_rank_ask(const char *heard, const struct voice_situation *situation);
void voice_rank_forget(void);
int voice_rank_take(struct voice_answer *out);

#endif

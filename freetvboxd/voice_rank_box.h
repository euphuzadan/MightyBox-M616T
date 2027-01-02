#ifndef FREETVBOX_VOICE_RANK_BOX_H
#define FREETVBOX_VOICE_RANK_BOX_H

#include "voice_rank.h"

struct voice_rank_box {
  struct voice_names *offered;
  struct voice_names *ready;
  uint64_t offered_mark;
  char heard[VOICE_INTENT_TEXT];
  struct voice_situation situation;
  int asked;
  int wanted;
  int answered;
  struct voice_answer answer;
  struct voice_times times;
  int copied_us;
};

struct voice_rank_work {
  struct voice_names *prepare;
  int preparing;
  int took_us;
  int copied_us;
  int question;
  char heard[VOICE_INTENT_TEXT];
  struct voice_situation situation;
  struct voice_answer answer;
};

int voice_rank_box_offer(struct voice_rank_box *box,
  const struct voice_catalogue_sources *sources);
void voice_rank_box_ask(struct voice_rank_box *box, const char *heard,
  const struct voice_situation *situation);
void voice_rank_box_forget(struct voice_rank_box *box);
int voice_rank_box_take(struct voice_rank_box *box, struct voice_answer *out);
int voice_rank_box_next(struct voice_rank_box *box, struct voice_rank_work *work);
void voice_rank_box_work(const struct voice_rank_box *box, struct voice_rank_work *work);
void voice_rank_box_done(struct voice_rank_box *box, struct voice_rank_work *work);

#endif

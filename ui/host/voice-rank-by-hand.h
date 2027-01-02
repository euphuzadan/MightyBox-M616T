#include "voice_rank_thread.h"

static struct voice_rank_box hand_rank;
static int hand_rank_missing;
static int hand_rank_held;

int voice_rank_start(void) {
  return 0;
}

int voice_rank_offer(const struct voice_catalogue_sources *sources) {
  return voice_rank_box_offer(&hand_rank, sources);
}

int voice_rank_ask(const char *heard, const struct voice_situation *situation) {
  if (hand_rank_missing) return -1;
  voice_rank_box_ask(&hand_rank, heard, situation);
  return 0;
}

void voice_rank_forget(void) {
  voice_rank_box_forget(&hand_rank);
}

int voice_rank_take(struct voice_answer *out) {
  static struct voice_rank_work work;
  while (!hand_rank_held && voice_rank_box_next(&hand_rank, &work)) {
    voice_rank_box_work(&hand_rank, &work);
    voice_rank_box_done(&hand_rank, &work);
  }
  return voice_rank_box_take(&hand_rank, out);
}

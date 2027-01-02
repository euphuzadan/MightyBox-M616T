#include <stdio.h>
#include <string.h>
#include <time.h>
#include "voice_rank_box.h"

static int64_t now_us(void);

int voice_rank_box_offer(struct voice_rank_box *box,
  const struct voice_catalogue_sources *sources) {
  const int64_t start = now_us();
  const uint64_t mark = voice_sources_mark(sources);
  if (mark == box->offered_mark) return 0;
  struct voice_names *names = voice_names_collect(sources);
  if (!names) return -1;
  voice_names_free(box->offered);
  box->offered = names;
  box->offered_mark = mark;
  box->copied_us = (int)(now_us() - start);
  return 0;
}

void voice_rank_box_ask(struct voice_rank_box *box, const char *heard,
  const struct voice_situation *situation) {
  snprintf(box->heard, sizeof box->heard, "%s", heard);
  box->situation = *situation;
  box->wanted = ++box->asked;
  box->answered = 0;
}

void voice_rank_box_forget(struct voice_rank_box *box) {
  box->wanted = 0;
  box->answered = 0;
}

int voice_rank_box_take(struct voice_rank_box *box, struct voice_answer *out) {
  if (!box->answered) return 0;
  *out = box->answer;
  box->answered = 0;
  return 1;
}

int voice_rank_box_next(struct voice_rank_box *box, struct voice_rank_work *work) {
  const int answers_now = box->wanted && box->ready;
  work->prepare = answers_now ? NULL : box->offered;
  work->question = 0;
  work->preparing = work->prepare != NULL;
  if (work->prepare) {
    box->offered = NULL;
    work->copied_us = box->copied_us;
    return 1;
  }
  if (!box->wanted) return 0;
  work->question = box->wanted;
  work->situation = box->situation;
  memcpy(work->heard, box->heard, sizeof work->heard);
  return 1;
}

void voice_rank_box_work(const struct voice_rank_box *box, struct voice_rank_work *work) {
  const int64_t start = now_us();
  if (work->prepare && voice_names_prepare(work->prepare)) {
    voice_names_free(work->prepare);
    work->prepare = NULL;
  }
  if (!work->preparing) {
    memset(&work->answer, 0, sizeof work->answer);
    if (box->ready) voice_rank(work->heard, box->ready, &work->situation, &work->answer);
  }
  work->took_us = (int)(now_us() - start);
}

void voice_rank_box_done(struct voice_rank_box *box, struct voice_rank_work *work) {
  if (work->preparing && !work->prepare && !box->offered) box->offered_mark = 0;
  if (work->prepare) {
    voice_names_free(box->ready);
    box->ready = work->prepare;
    box->times = (struct voice_times){.copy_us = work->copied_us, .prepare_us = work->took_us};
    return;
  }
  if (!work->question || work->question != box->wanted) return;
  box->answer = work->answer;
  box->answer.times = box->times;
  box->answer.times.text_us = work->took_us;
  box->answered = 1;
  box->wanted = 0;
}

static int64_t now_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000;
}

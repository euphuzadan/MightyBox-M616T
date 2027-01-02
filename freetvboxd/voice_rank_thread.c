#include <pthread.h>
#include "voice_rank_thread.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static struct voice_rank_box shared;
static volatile int started;

static void *run(void *unused);

int voice_rank_start(void) {
  pthread_t thread;
  if (started) return 0;
  if (pthread_create(&thread, NULL, run, NULL)) return -1;
  pthread_detach(thread);
  started = 1;
  return 0;
}

int voice_rank_offer(const struct voice_catalogue_sources *sources) {
  pthread_mutex_lock(&lock);
  const int failed = voice_rank_box_offer(&shared, sources);
  pthread_cond_signal(&changed);
  pthread_mutex_unlock(&lock);
  return failed;
}

int voice_rank_ask(const char *heard, const struct voice_situation *situation) {
  if (!started) return -1;
  pthread_mutex_lock(&lock);
  voice_rank_box_ask(&shared, heard, situation);
  pthread_cond_signal(&changed);
  pthread_mutex_unlock(&lock);
  return 0;
}

void voice_rank_forget(void) {
  pthread_mutex_lock(&lock);
  voice_rank_box_forget(&shared);
  pthread_mutex_unlock(&lock);
}

int voice_rank_take(struct voice_answer *out) {
  pthread_mutex_lock(&lock);
  const int taken = voice_rank_box_take(&shared, out);
  pthread_mutex_unlock(&lock);
  return taken;
}

static void *run(void *unused) {
  static struct voice_rank_work work;
  (void)unused;
  pthread_mutex_lock(&lock);
  for (;;) {
    while (!voice_rank_box_next(&shared, &work)) pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
    voice_rank_box_work(&shared, &work);
    pthread_mutex_lock(&lock);
    voice_rank_box_done(&shared, &work);
  }
  return NULL;
}

#include <pthread.h>
#include "ui_game_cover_crew.h"

enum helper { HELPER_UNTRIED, HELPER_RUNS, HELPER_MISSING };

struct crew_job {
  void (*part)(const void *context, int index);
  const void *context;
  int count;
  int next;
  int finished;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER;
static pthread_cond_t all_done = PTHREAD_COND_INITIALIZER;
static struct crew_job job;
static enum helper helper;

static void *help(void *unused);
static void do_parts(void);
static void start_helper(void);

void cover_crew_run(void (*part)(const void *context, int index), const void *context,
  int count) {
  if (helper == HELPER_UNTRIED) start_helper();
  pthread_mutex_lock(&lock);
  job = (struct crew_job){part, context, count, 0, 0};
  if (helper == HELPER_RUNS && count > 1) pthread_cond_signal(&work);
  do_parts();
  while (job.finished < job.count) pthread_cond_wait(&all_done, &lock);
  job.count = 0;
  pthread_mutex_unlock(&lock);
}

static void start_helper(void) {
  pthread_t thread;
  helper = pthread_create(&thread, NULL, help, NULL) ? HELPER_MISSING : HELPER_RUNS;
  if (helper == HELPER_RUNS) pthread_detach(thread);
}

static void *help(void *unused) {
  (void)unused;
  pthread_mutex_lock(&lock);
  for (;;) {
    while (job.next >= job.count) pthread_cond_wait(&work, &lock);
    do_parts();
  }
  return NULL;
}

static void do_parts(void) {
  while (job.next < job.count) {
    const int index = job.next++;
    pthread_mutex_unlock(&lock);
    job.part(job.context, index);
    pthread_mutex_lock(&lock);
    job.finished++;
    if (job.finished == job.count) pthread_cond_signal(&all_done);
  }
}

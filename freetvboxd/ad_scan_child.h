#ifndef FREETVBOX_AD_SCAN_CHILD_H
#define FREETVBOX_AD_SCAN_CHILD_H

#include <stdint.h>
#include <sys/types.h>

struct ad_scan_child {
  pid_t pid;
  int paused;
  int orders;
  int pace;
  int told_to_finish;
  int64_t started_ms;
  double cpu_counted;
};

struct ad_scan_child_job {
  const char *program;
  const char *recording;
  const char *output;
  int follows;
  int kb_per_second;
};

enum ad_scan_child_end {
  AD_SCAN_CHILD_RUNS,
  AD_SCAN_CHILD_DONE,
  AD_SCAN_CHILD_FAILED,
};

int ad_scan_child_launch(struct ad_scan_child *child, const struct ad_scan_child_job *job);
void ad_scan_child_pause(struct ad_scan_child *child);
void ad_scan_child_resume(struct ad_scan_child *child);
void ad_scan_child_set_pace(struct ad_scan_child *child, int kb_per_second);
void ad_scan_child_finish(struct ad_scan_child *child);
double ad_scan_child_new_cpu_seconds(struct ad_scan_child *child);
enum ad_scan_child_end ad_scan_child_reap(struct ad_scan_child *child, double *new_cpu_seconds);
double ad_scan_child_kill(struct ad_scan_child *child);

#endif

#ifndef FREETVBOX_AD_SCAN_RULES_H
#define FREETVBOX_AD_SCAN_RULES_H

#include <stdint.h>

#define AD_SCAN_STOP_CELSIUS 88
#define AD_SCAN_RESUME_CELSIUS 82
#define AD_SCAN_RECORDING_LEAD_SECONDS 900
#define AD_SCAN_NIGHT_CPU_SECONDS 1800
#ifndef AD_SCAN_CHECK_SECONDS
#define AD_SCAN_CHECK_SECONDS 5
#endif
#define AD_SCAN_FAILURE_LIMIT 2
#define AD_SCAN_ON_STOP_CELSIUS 84
#define AD_SCAN_ON_RESUME_CELSIUS 81
#define AD_SCAN_ON_LEAD_SECONDS 60
#define AD_SCAN_ON_KB_PER_SECOND 8192
#define AD_SCAN_LEAST_KB_PER_SECOND 512
#define AD_SCAN_TUNE_HOLD_MS 10000
#define AD_SCAN_OPENING_HOLD_MS 5000
#define AD_SCAN_STALL_MS 2000
#define AD_SCAN_STALL_HOLD_MS 60000

enum ad_scan_mode {
  AD_SCAN_STANDBY_ONLY,
  AD_SCAN_FOLLOW_ONLY,
  AD_SCAN_WHILE_ON,
};

enum ad_scan_job {
  AD_SCAN_FINISHED_FILE,
  AD_SCAN_GROWING_FILE,
  AD_SCAN_JOBS,
};

enum ad_scan_verdict {
  AD_SCAN_OFF,
  AD_SCAN_WAIT_RECORDING,
  AD_SCAN_WAIT_AWAKE,
  AD_SCAN_WAIT_HEAT,
  AD_SCAN_WAIT_BUDGET,
  AD_SCAN_WAIT_GAME,
  AD_SCAN_WAIT_HOLD,
  AD_SCAN_WAIT_PICTURES,
  AD_SCAN_RUN,
};

struct ad_scan_inputs {
  int enabled;
  int standing_by;
  int recording_now;
  int64_t now;
  int64_t next_recording_start;
  int celsius;
  double night_cpu_seconds;
  enum ad_scan_mode mode;
  enum ad_scan_job job;
  int game_running;
  int held;
  int making_pictures;
};

struct ad_scan_sight {
  unsigned tunes;
  int opening;
  int should_move;
  uint32_t pts;
};

struct ad_scan_hold {
  unsigned tunes_seen;
  uint32_t pts_seen;
  int moving;
  int64_t moved_ms;
  int64_t until_ms;
};

struct ad_scan_candidate {
  int playing;
  int next_episode;
  int watched;
  int64_t stop_time;
};

enum ad_scan_verdict ad_scan_decide(const struct ad_scan_inputs *inputs, int *too_hot);
const char *ad_scan_verdict_name(enum ad_scan_verdict verdict);
long ad_scan_night_of(int64_t now, long utc_offset_seconds);
void ad_scan_read_switch(const char *text, enum ad_scan_mode *mode, int *kb_per_second);
int ad_scan_pace(const struct ad_scan_inputs *inputs, int kb_per_second);
int ad_scan_holds(struct ad_scan_hold *hold, const struct ad_scan_sight *sight, int64_t now_ms);
int ad_scan_better(const struct ad_scan_candidate *one, const struct ad_scan_candidate *other);

#endif

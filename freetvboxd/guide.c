#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "cancel_recording.h"
#include "guide_event.h"
#include "guide.h"
#include "guide_gaps.h"
#include "guide_grab.h"
#include "guide_icons.h"
#include "guide_store.h"
#include "live_record.h"
#include "recording_rules.h"
#include "schedule.h"
#include "settings.h"
#include "signal_check.h"
#include "stopped_episodes.h"
#include "tvh.h"
#include "watch_words.h"
#include "watch_words_guide.h"

#define CLOCK_SET_AFTER 1577836800
#define EPG_REFRESH_SECONDS 900
#define EPG_RETRY_SECONDS 30
#define MARKS_REFRESH_SECONDS 60
#define CHANNEL_PAUSE_US 20000
#define PAGE_LIMIT 1000
#define QUEUE_LIMIT 16
#define UUID_TEXT 40
#define FORM_TEXT 512
#define SERIES_RULE_LIMIT 256
#define FOLLOW_UP_SECONDS 5
#define OTA_TRIGGER_PATH "/api/epggrab/ota/trigger"
#define OTA_SUBSCRIPTION "epggrab"
#define UPDATE_CHECK_SECONDS 10
#define UPDATE_START_GRACE_SECONDS 60
#define UPDATE_LIMIT_SECONDS 1200
#define UPDATE_FAILED "The guide could not be updated"
#define UPDATE_RUNNING -1
#define SIGNAL_CHANNEL_LIMIT 256
#define SAME_SHOW_SUFFIX "( ?[-:(].*)?$"
#define REGEX_SYNTAX ".*+?^${}()|[]\\"
#define START_CHECK_SECONDS 30
#define CHANNEL_LISTING_LIMIT 1000
#define SAME_START_SECONDS 120
#define UNKNOWN_LIMIT 64
#define NOW_LISTING_PATH "/api/epg/events/grid?mode=now&limit=300"
#define REREAD_AFTER_SECONDS 45
#define START_CHECK_LIMIT 8
#define NOT_STARTED "The recording did not start. Check the recordings disk"
#define NO_TUNER_STARTED "The recording did not start. All tuners were busy"

enum request_kind {
  REQUEST_EVENT,
  REQUEST_WATCH_WORDS,
  REQUEST_SERIES_RULES,
  REQUEST_ENTRY_PADDING,
  REQUEST_MANUAL,
};

struct request {
  enum request_kind kind;
  enum ui_guide_action action;
  uint32_t event_id;
  struct ui_recording_rules rules;
  char text[UI_LONG_TEXT];
  int descriptions;
  int minutes;
  int forced;
};

struct programme {
  uint32_t event_id;
  char title[UI_LONG_TEXT];
  char channel[UUID_TEXT];
  int64_t start;
  int64_t stop;
};

struct held_event {
  int64_t start;
  int64_t stop;
  uint32_t id;
  uint32_t title_key;
  int channel_number;
};

struct held_guide {
  struct held_event *events;
  int count;
};

struct created_entry {
  char uuid[UUID_TEXT];
  int64_t start;
};

struct start_check {
  char uuid[UUID_TEXT];
  int64_t due;
};

struct guide_update {
  int active;
  int seen_grab;
  int64_t started;
  int64_t next_check;
};

struct upcoming {
  uint32_t event_id;
  char uuid[UUID_TEXT];
  char autorec[UUID_TEXT];
  char title[UI_LONG_TEXT];
  char channel[UUID_TEXT];
  int recording;
  int64_t start;
  int64_t stop;
};

static pthread_mutex_t guide_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t guide_wake;
static const char *cache_file;
static struct ui_guide *published;
static struct ui_guide_mark marks[GUIDE_MARK_LIMIT];
static int mark_count;
static unsigned marks_generation;
static int marks_wanted;
static int guide_started;
static unsigned requested;
static unsigned handled;
static struct request queue[QUEUE_LIMIT];
static int queue_count;
static char message[UI_LONG_TEXT];
static struct upcoming upcoming[GUIDE_MARK_LIMIT];
static int upcoming_count;
static int next_look_seconds = MARKS_REFRESH_SECONDS;
static char config_uuid[UUID_TEXT];
static struct tvh_guide_channel guide_channels[UI_GUIDE_CHANNELS];
static int guide_channel_count;
static guide_tuner_view_fn tuner_view;
static struct guide_live_clash live_clash;
static int live_clash_ready;
static struct start_check start_checks[START_CHECK_LIMIT];
static struct guide_manual_recording read_manual;
static struct guide_manual_recording published_manual = {-1, 0};
static int guide_shown;
static struct tvh_series_rule series_rules[SERIES_RULE_LIMIT];
static int update_wanted;
static struct ui_guide_status guide_status;
static struct guide_update update;
static struct held_guide held;
static struct held_guide held_before;
static uint32_t still_unknown[UNKNOWN_LIMIT];
static int still_unknown_next;
static int64_t guide_read_at;
static int guide_changed;

static void *guide_thread(void *argument);
static void wait_for_clock(void);
static void wait_for_work(int64_t deadline);
static int64_t monotonic_seconds(void);
static int take_marks_wanted(void);
static int take_update_wanted(void);
static void start_update(void);
static int run_update(void);
static int grab_running(void);
static void finish_update(int fresh);
static void set_updating(int updating);
static void note_guide_read(int channels, int with_programmes);
static void note_guide_gaps(const unsigned char *has_programmes, int count);
static void tell_guide_gaps(void);
static void queue_request(const struct request *request);
static struct ui_recording_rules default_rules(void);
static int run_requests(void);
static const char *perform(const struct request *request);
static const char *perform_event(const struct request *request);
static const char *record(uint32_t event_id, const struct ui_recording_rules *rules,
  const char *comment, struct created_entry *created);
static uint32_t event_still_airing(uint32_t event_id, char *title, size_t size);
static uint32_t current_event(uint32_t event_id, int is_live);
static uint32_t find_moved(const struct held_event *shown, int is_live);
static uint32_t event_airing_on(const char *channel_uuid, char *title, size_t size);
static int is_same_programme(const struct programme *programme, const struct held_event *shown);
static void hold_guide(const struct ui_guide *guide);
static const struct held_event *event_in(const struct held_guide *guide, uint32_t event_id);
static uint32_t shown_event_of(const struct upcoming *entry);
static uint32_t shown_event_in(const struct held_guide *guide, const struct upcoming *entry);
static int is_event_of(const struct held_event *event, const struct upcoming *entry,
  int channel_number, uint32_t title_key);
static const struct held_guide *guide_that_shows(uint32_t event_id);
static void look_for_moved_programmes(void);
static int was_unknown(uint32_t event_id);
static void check_start_later(const struct created_entry *created);
static void check_start_when_due(void);
static struct start_check *free_start_check(void);
static int64_t next_start_check(void);
static void forget_start_check(const char *uuid);
static int entry_running_now(const char *uuid);
static const char *stop_entry(const char *uuid, const char *success);
static const char *cancel_entry(const char *uuid, const char *cancelled, const char *stopped);
static const char *run_step(const struct live_record_step *step);
static const char *record_live(const struct request *request);
static int is_shown_on_now(uint32_t event_id);
static const char *record_shown_by_time(const struct request *request);
static const char *record_manual(const struct request *request);
static const char *stop_manual(int channel_number);
static const struct tvh_guide_channel *guide_channel_numbered(int number);
static int tuner_free_for(const char *service);
static uint32_t frequency_of(const char *service);
static void note_manual_recording(const cJSON *grid);
static int channel_number_with_uuid(const char *uuid);
static void ensure_guide_channels(void);
static void hold_live_clash(const struct request *request);
static void post_conf(const char *path, cJSON *conf, char *uuid, size_t size);
static int has_series_rule(const struct upcoming *entry, int rule_count);
static void series_rule_of(const struct upcoming *entry, struct tvh_series_rule *out);
static const char *stop_other_episodes(const struct tvh_series_rule *rule,
  const char *stopped_uuid);
static int records_series(const struct upcoming *entry, const struct tvh_series_rule *rule);
static const char *stop_and_cancel_series(uint32_t event_id);
static void rule_of_ended_episode(uint32_t event_id, struct tvh_series_rule *out);
static const char *record_series(uint32_t event_id, const struct ui_recording_rules *rules);
static const char *watch_words(const char *words, int descriptions);
static enum watch_words_verdict judge_words(const char *words, int descriptions, int channels);
static int records_from(const void *channels, const char *channel_uuid);
static cJSON *words_rule_conf(const struct programme *named, const struct ui_recording_rules *rules,
  const char *comment, const char *words, int descriptions);
static const char *save_series_rules(const char *uuid, const struct ui_recording_rules *rules);
static const char *save_entry_padding(const char *uuid, const struct ui_recording_rules *padding);
static int recorded(const char *result);
static int load_programme(uint32_t event_id, struct programme *out);
static int find_series_rule(const struct programme *programme,
  const struct tvh_series_rule **found);
static const char *enable_series_rule(const struct tvh_series_rule *rule,
  const struct programme *programme, const struct ui_recording_rules *rules);
static void create_series_rule(const struct programme *programme,
  const struct ui_recording_rules *rules, const char *comment, char *uuid, size_t size);
static cJSON *series_rule_conf(const struct programme *programme,
  const struct ui_recording_rules *rules, const char *comment);
static void anchored_title(const char *title, char *out, size_t size);
static const char *result_without_an_entry(uint32_t event_id);
static void remove_skipped_entry(uint32_t event_id);
static void first_uuid(const cJSON *created, char *out, size_t size);
static int save_padding(const char *uuid, int start_early, int finish_late);
static int save_node(cJSON *node);
static cJSON *find_rule_json(const cJSON *grid, const char *uuid);
static const char *cancel(uint32_t event_id);
static const char *cancel_series(uint32_t event_id);
static const char *post_uuid(const char *path, const char *uuid, const char *success);
static const struct upcoming *find_upcoming(uint32_t event_id);
static int ensure_config(void);
static void refresh_marks(unsigned finished);
static int read_recordings(int *rule_count);
static void put_marks(int rule_count);
static int read_upcoming(void);
static int refresh_guide(void);
static int fetch_channel_events(struct guide_builder *builder, int channel, const char *uuid);
static struct ui_guide *with_history(struct ui_guide *fresh);
static void publish_guide_with_marks(struct ui_guide *guide);
static void publish_guide(struct ui_guide *guide);
static struct ui_guide *put_guide(struct ui_guide *guide);
static void set_message(const char *text);
static void form_encode(const char *text, char *out, size_t size);

int guide_start(const char *cache_path) {
  cache_file = cache_path;
  pthread_condattr_t attributes;
  pthread_condattr_init(&attributes);
  pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
  pthread_cond_init(&guide_wake, &attributes);
  pthread_condattr_destroy(&attributes);
  pthread_mutex_lock(&guide_lock);
  guide_started = 1;
  pthread_mutex_unlock(&guide_lock);
  pthread_t thread;
  if (pthread_create(&thread, NULL, guide_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

void guide_update_now(void) {
  pthread_mutex_lock(&guide_lock);
  if (!guide_status.updating) {
    guide_status.updating = 1;
    update_wanted = 1;
    pthread_cond_signal(&guide_wake);
  }
  pthread_mutex_unlock(&guide_lock);
}

void guide_copy_status(struct ui_guide_status *status) {
  pthread_mutex_lock(&guide_lock);
  *status = guide_status;
  pthread_mutex_unlock(&guide_lock);
}

struct ui_guide *guide_take(void) {
  pthread_mutex_lock(&guide_lock);
  struct ui_guide *guide = published;
  published = NULL;
  pthread_mutex_unlock(&guide_lock);
  return guide;
}

void guide_free(struct ui_guide *guide) {
  guide_store_free(guide);
}

unsigned guide_marks_generation(void) {
  pthread_mutex_lock(&guide_lock);
  const unsigned generation = marks_generation;
  pthread_mutex_unlock(&guide_lock);
  return generation;
}

int guide_copy_marks(struct ui_guide_mark *out, int limit, unsigned *generation) {
  pthread_mutex_lock(&guide_lock);
  if (handled != requested) {
    pthread_mutex_unlock(&guide_lock);
    return -1;
  }
  const int count = mark_count < limit ? mark_count : limit;
  memcpy(out, marks, sizeof marks[0] * (size_t)count);
  *generation = marks_generation;
  pthread_mutex_unlock(&guide_lock);
  return count;
}

void guide_request(enum ui_guide_action action, uint32_t event_id) {
  const struct ui_recording_rules rules = default_rules();
  guide_record(action, event_id, &rules);
}

void guide_record(enum ui_guide_action action, uint32_t event_id,
  const struct ui_recording_rules *padding) {
  struct request request = {.kind = REQUEST_EVENT, .action = action, .event_id = event_id};
  request.rules = padding ? *padding : default_rules();
  queue_request(&request);
}

void guide_record_live(uint32_t event_id, const char *service, int forced) {
  struct request request = {.kind = REQUEST_EVENT, .action = UI_GUIDE_RECORD_LIVE,
    .event_id = event_id, .rules = default_rules(), .forced = forced};
  snprintf(request.text, sizeof request.text, "%s", service ? service : "");
  queue_request(&request);
}

void guide_record_manual(int channel_number, int minutes, const char *service, int forced) {
  struct request request = {.kind = REQUEST_MANUAL, .event_id = (uint32_t)channel_number,
    .rules = default_rules(), .minutes = minutes, .forced = forced};
  snprintf(request.text, sizeof request.text, "%s", service ? service : "");
  queue_request(&request);
}

void guide_set_tuner_view(guide_tuner_view_fn view) {
  pthread_mutex_lock(&guide_lock);
  tuner_view = view;
  pthread_mutex_unlock(&guide_lock);
}

struct guide_manual_recording guide_manual_recording(void) {
  pthread_mutex_lock(&guide_lock);
  const struct guide_manual_recording manual = published_manual;
  pthread_mutex_unlock(&guide_lock);
  return manual;
}

int guide_take_live_clash(struct guide_live_clash *out) {
  pthread_mutex_lock(&guide_lock);
  const int ready = live_clash_ready;
  if (ready) *out = live_clash;
  live_clash_ready = 0;
  pthread_mutex_unlock(&guide_lock);
  return ready;
}

void guide_watch_words(const char *words, int descriptions) {
  struct request request = {.kind = REQUEST_WATCH_WORDS, .descriptions = descriptions};
  watch_words_tidy(words, request.text, WATCH_WORDS_LIMIT + 1);
  if (request.text[0]) queue_request(&request);
}

void guide_set_series_rules(const char *uuid, const struct ui_recording_rules *rules) {
  struct request request = {.kind = REQUEST_SERIES_RULES, .rules = *rules};
  snprintf(request.text, sizeof request.text, "%s", uuid);
  if (strlen(uuid) < UUID_TEXT && strspn(uuid, "0123456789abcdef") == strlen(uuid)) {
    queue_request(&request);
  }
}

void guide_set_recording_padding(const char *uuid, const struct ui_recording_rules *padding) {
  struct request request = {.kind = REQUEST_ENTRY_PADDING, .rules = *padding};
  snprintf(request.text, sizeof request.text, "%s", uuid);
  if (strlen(uuid) < UUID_TEXT && strspn(uuid, "0123456789abcdef") == strlen(uuid)) {
    queue_request(&request);
  }
}

static void queue_request(const struct request *request) {
  pthread_mutex_lock(&guide_lock);
  if (queue_count < QUEUE_LIMIT) {
    queue[queue_count++] = *request;
    requested++;
  }
  pthread_cond_signal(&guide_wake);
  pthread_mutex_unlock(&guide_lock);
}

static struct ui_recording_rules default_rules(void) {
  return (struct ui_recording_rules){
    settings_start_early(), settings_finish_late(), UI_KEEP_DEFAULT, settings_watch_channels(),
    0,
  };
}

void guide_refresh_marks(void) {
  pthread_mutex_lock(&guide_lock);
  if (guide_started) {
    marks_wanted = 1;
    pthread_cond_signal(&guide_wake);
  }
  pthread_mutex_unlock(&guide_lock);
}

int guide_take_message(char *out, size_t size) {
  pthread_mutex_lock(&guide_lock);
  const int ready = message[0] != 0;
  if (ready) snprintf(out, size, "%s", message);
  message[0] = 0;
  pthread_mutex_unlock(&guide_lock);
  return ready;
}

static void *guide_thread(void *argument) {
  (void)argument;
  wait_for_clock();
  const int64_t now = (int64_t)time(NULL);
  struct ui_guide *cached = guide_store_load(cache_file, guide_history_start(now));
  printf("FREETVBOXD GUIDE CACHE EVENTS=%d\n", cached ? cached->event_count : -1);
  if (cached) publish_guide(cached);
  int64_t next_guide = 0;
  int64_t next_marks = 0;
  for (;;) {
    if (run_requests()) next_marks = monotonic_seconds() + FOLLOW_UP_SECONDS;
    if (guide_changed) next_guide = 0;
    guide_changed = 0;
    const int asked = take_marks_wanted();
    if (asked || monotonic_seconds() >= next_marks) {
      refresh_marks(0);
      look_for_moved_programmes();
      next_marks = monotonic_seconds() +
        (asked && next_look_seconds > FOLLOW_UP_SECONDS ? FOLLOW_UP_SECONDS : next_look_seconds);
    }
    if (take_update_wanted()) start_update();
    const int updated = update.active && monotonic_seconds() >= update.next_check
      ? run_update() : UPDATE_RUNNING;
    if (updated != UPDATE_RUNNING) {
      next_guide = monotonic_seconds() + (updated ? EPG_REFRESH_SECONDS : EPG_RETRY_SECONDS);
    }
    if (monotonic_seconds() >= next_guide) {
      const int fresh = refresh_guide();
      next_guide = monotonic_seconds() + (fresh ? EPG_REFRESH_SECONDS : EPG_RETRY_SECONDS);
    }
    check_start_when_due();
    int64_t deadline = next_marks < next_guide ? next_marks : next_guide;
    const int64_t start_due = next_start_check();
    if (start_due < deadline) deadline = start_due;
    if (update.active && update.next_check < deadline) deadline = update.next_check;
    wait_for_work(deadline);
  }
  return NULL;
}

static void wait_for_clock(void) {
  while (time(NULL) < CLOCK_SET_AFTER) sleep(1);
}

static void wait_for_work(int64_t deadline) {
  pthread_mutex_lock(&guide_lock);
  while (!queue_count && !marks_wanted && !update_wanted && monotonic_seconds() < deadline) {
    struct timespec until = {(time_t)deadline, 0};
    if (pthread_cond_timedwait(&guide_wake, &guide_lock, &until) == ETIMEDOUT) break;
  }
  pthread_mutex_unlock(&guide_lock);
}

static int64_t monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec;
}

static int take_marks_wanted(void) {
  pthread_mutex_lock(&guide_lock);
  const int wanted = marks_wanted;
  marks_wanted = 0;
  pthread_mutex_unlock(&guide_lock);
  return wanted;
}

static int take_update_wanted(void) {
  pthread_mutex_lock(&guide_lock);
  const int wanted = update_wanted;
  update_wanted = 0;
  pthread_mutex_unlock(&guide_lock);
  return wanted;
}

static void start_update(void) {
  if (update.active) return;
  const int failed = tvh_post_form(OTA_TRIGGER_PATH, "trigger=1");
  printf("FREETVBOXD GUIDE UPDATE TRIGGER FAILED=%d\n", failed);
  if (failed) {
    set_message(UPDATE_FAILED);
    set_updating(0);
    return;
  }
  update.active = 1;
  update.seen_grab = 0;
  update.started = monotonic_seconds();
  update.next_check = update.started + UPDATE_CHECK_SECONDS;
}

static int run_update(void) {
  const int64_t elapsed = monotonic_seconds() - update.started;
  const int running = grab_running();
  if (running > 0) update.seen_grab = 1;
  const int waiting = running > 0 || (!update.seen_grab && elapsed < UPDATE_START_GRACE_SECONDS);
  if (waiting && elapsed < UPDATE_LIMIT_SECONDS) {
    update.next_check = monotonic_seconds() + UPDATE_CHECK_SECONDS;
    return UPDATE_RUNNING;
  }
  printf("FREETVBOXD GUIDE UPDATE GRAB_SEEN=%d SECONDS=%lld\n", update.seen_grab,
    (long long)elapsed);
  update.active = 0;
  const int fresh = refresh_guide();
  finish_update(fresh);
  return fresh;
}

static int grab_running(void) {
  cJSON *subscriptions = tvh_get_json("/api/status/subscriptions");
  if (!subscriptions) return -1;
  int running = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(subscriptions, "entries")) {
    if (!strcmp(tvh_string(entry, "title"), OTA_SUBSCRIPTION)) running = 1;
  }
  cJSON_Delete(subscriptions);
  return running;
}

static void finish_update(int fresh) {
  if (!fresh) set_message(UPDATE_FAILED);
  else tell_guide_gaps();
  set_updating(0);
}

static void tell_guide_gaps(void) {
  struct ui_guide_status status;
  guide_copy_status(&status);
  char gaps[UI_LONG_TEXT];
  char text[UI_LONG_TEXT];
  if (!ui_health_describe_guide_gaps(&status.gaps, gaps, sizeof gaps)) return;
  if (snprintf(text, sizeof text, "Guide updated. %s", gaps) < (int)sizeof text) set_message(text);
}

static void set_updating(int updating) {
  pthread_mutex_lock(&guide_lock);
  guide_status.updating = updating;
  pthread_mutex_unlock(&guide_lock);
}

static void note_guide_read(int channels, int with_programmes) {
  pthread_mutex_lock(&guide_lock);
  guide_status.updated_at = (int64_t)time(NULL);
  guide_status.channels = channels;
  guide_status.channels_with_programmes = with_programmes;
  pthread_mutex_unlock(&guide_lock);
}

static void note_guide_gaps(const unsigned char *has_programmes, int count) {
  static struct signal_channel channels[SIGNAL_CHANNEL_LIMIT];
  if (grab_running() != 0) return;
  const int found = signal_check_channels(channels, SIGNAL_CHANNEL_LIMIT);
  if (found <= 0) return;
  const struct ui_guide_gaps gaps = guide_gaps_of(channels, found, guide_channels, has_programmes,
    count);
  printf("FREETVBOXD GUIDE NETWORKS_WITHOUT=%d CHANNELS=%d\n", gaps.networks, gaps.channels);
  pthread_mutex_lock(&guide_lock);
  guide_status.gaps = gaps;
  pthread_mutex_unlock(&guide_lock);
}

static int run_requests(void) {
  struct request taken[QUEUE_LIMIT];
  pthread_mutex_lock(&guide_lock);
  const int count = queue_count;
  memcpy(taken, queue, sizeof queue[0] * (size_t)count);
  queue_count = 0;
  pthread_mutex_unlock(&guide_lock);
  if (!count) return 0;
  for (int i = 0; i < count; i++) {
    read_upcoming();
    const char *result = perform(&taken[i]);
    printf("FREETVBOXD GUIDE REQUEST=%d ACTION=%d EVENT=%u RESULT=%s\n", (int)taken[i].kind,
      (int)taken[i].action, taken[i].event_id, result);
    if (result[0]) set_message(result);
  }
  refresh_marks((unsigned)count);
  return count;
}

static const char *perform(const struct request *request) {
  if (request->kind == REQUEST_WATCH_WORDS) {
    const char *result = watch_words(request->text, request->descriptions);
    schedule_refresh();
    return result;
  }
  if (request->kind == REQUEST_ENTRY_PADDING) {
    const char *result = save_entry_padding(request->text, &request->rules);
    schedule_refresh();
    return result;
  }
  if (request->kind == REQUEST_SERIES_RULES) {
    const char *result = save_series_rules(request->text, &request->rules);
    schedule_refresh();
    return result;
  }
  if (request->kind == REQUEST_MANUAL) {
    if (!request->minutes) return stop_manual((int)request->event_id);
    const char *result = record_manual(request);
    schedule_refresh();
    return result;
  }
  return perform_event(request);
}

static const char *perform_event(const struct request *request) {
  if (request->action == UI_GUIDE_RECORD_LIVE) return record_live(request);
  if (request->action == UI_GUIDE_RECORD || request->action == UI_GUIDE_RECORD_SERIES) {
    const uint32_t event_id = current_event(request->event_id, 0);
    const char *result = request->action == UI_GUIDE_RECORD
      ? record(event_id, &request->rules, NULL, NULL)
      : record_series(event_id, &request->rules);
    if (recorded(result)) schedule_watch_event(event_id);
    return result;
  }
  const uint32_t event_id = request->event_id;
  if (request->action == UI_GUIDE_CANCEL) return cancel(event_id);
  if (request->action == UI_GUIDE_STOP_AND_CANCEL_SERIES) return stop_and_cancel_series(event_id);
  return cancel_series(event_id);
}

static const char *record_live(const struct request *request) {
  static char switched[UI_LONG_TEXT + 16];
  if (!request->forced && !tuner_free_for(request->text)) {
    hold_live_clash(request);
    return "";
  }
  static struct programme airing;
  char title[UI_LONG_TEXT] = "";
  const uint32_t shown = current_event(request->event_id, 1);
  if (!shown && is_shown_on_now(request->event_id)) return record_shown_by_time(request);
  const uint32_t event_id = event_still_airing(shown, title, sizeof title);
  struct created_entry created = {0};
  const char *result = record(event_id, &request->rules, LIVE_RECORD_COMMENT, &created);
  if (!recorded(result)) return result;
  schedule_watch_event(event_id);
  check_start_later(&created);
  const struct held_event *pressed = event_in(&held, request->event_id);
  if (load_programme(event_id, &airing)) return "";
  if (pressed && live_record_title_key(airing.title) == pressed->title_key) return "";
  if (!pressed && event_id == shown) return "";
  snprintf(switched, sizeof switched, "Recording \xc2\xb7 %s", airing.title);
  return switched;
}

static int is_shown_on_now(uint32_t event_id) {
  const struct held_guide *guide = guide_that_shows(event_id);
  const struct held_event *shown = guide ? event_in(guide, event_id) : NULL;
  const int64_t now = (int64_t)time(NULL);
  return shown && shown->start <= now && now < shown->stop;
}

static const char *record_shown_by_time(const struct request *request) {
  const struct held_event *shown = event_in(guide_that_shows(request->event_id),
    request->event_id);
  struct request by_time = *request;
  by_time.kind = REQUEST_MANUAL;
  by_time.forced = 1;
  by_time.event_id = (uint32_t)shown->channel_number;
  by_time.minutes = (int)((shown->stop - (int64_t)time(NULL) + 59) / 60) + settings_finish_late();
  const char *result = record_manual(&by_time);
  schedule_refresh();
  return result;
}

static uint32_t event_still_airing(uint32_t event_id, char *title, size_t size) {
  struct programme programme;
  const int64_t now = (int64_t)time(NULL);
  if (load_programme(event_id, &programme) || programme.stop > now) return event_id;
  const uint32_t now_id = event_airing_on(programme.channel, title, size);
  printf("FREETVBOXD GUIDE LIVE_RECORD ENDED=%u NOW=%u\n", event_id, now_id);
  return now_id ? now_id : event_id;
}

static uint32_t event_airing_on(const char *channel_uuid, char *title, size_t size) {
  char path[128];
  snprintf(path, sizeof path, "/api/epg/events/grid?mode=now&limit=1&channel=%s", channel_uuid);
  cJSON *airing = tvh_get_json(path);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(airing, "entries"), 0);
  const uint32_t event_id = (uint32_t)tvh_number(event, "eventId");
  snprintf(title, size, "%s", tvh_string(event, "title"));
  cJSON_Delete(airing);
  return event_id;
}

static uint32_t current_event(uint32_t event_id, int is_live) {
  const struct held_event *shown = event_in(&held, event_id);
  if (!shown) shown = event_in(&held_before, event_id);
  struct programme programme;
  const int is_loaded = !load_programme(event_id, &programme) && programme.event_id == event_id;
  if (!shown || (is_loaded && is_same_programme(&programme, shown))) return event_id;
  const uint32_t current = find_moved(shown, is_live);
  printf("FREETVBOXD GUIDE MOVED EVENT=%u CURRENT=%u\n", event_id, current);
  guide_changed = 1;
  return current;
}

static uint32_t find_moved(const struct held_event *shown, int is_live) {
  const struct tvh_guide_channel *channel = guide_channel_numbered(shown->channel_number);
  if (!channel) return 0;
  char path[160];
  snprintf(path, sizeof path, "/api/epg/events/grid?channel=%s&sort=start&dir=ASC&limit=%d",
    channel->uuid, CHANNEL_LISTING_LIMIT);
  cJSON *listing = tvh_get_json(path);
  const uint32_t found = live_record_same_show(listing, shown->title_key, shown->start,
    shown->stop);
  cJSON_Delete(listing);
  const int64_t now = (int64_t)time(NULL);
  const int is_on_now = shown->start <= now && now < shown->stop;
  if (found || !is_live || !is_on_now) return found;
  char title[UI_LONG_TEXT];
  return event_airing_on(channel->uuid, title, sizeof title);
}

static int is_same_programme(const struct programme *programme, const struct held_event *shown) {
  const struct tvh_guide_channel *channel = guide_channel_numbered(shown->channel_number);
  if (channel && strcmp(channel->uuid, programme->channel)) return 0;
  const int64_t apart = programme->start > shown->start ? programme->start - shown->start
    : shown->start - programme->start;
  return apart <= SAME_START_SECONDS || live_record_title_key(programme->title) == shown->title_key;
}

static const struct held_event *event_in(const struct held_guide *guide, uint32_t event_id) {
  for (int i = 0; event_id && i < guide->count; i++) {
    if (guide->events[i].id == event_id) return &guide->events[i];
  }
  return NULL;
}

static uint32_t shown_event_of(const struct upcoming *entry) {
  return shown_event_in(&held, entry);
}

static uint32_t shown_event_in(const struct held_guide *guide, const struct upcoming *entry) {
  const int channel_number = channel_number_with_uuid(entry->channel);
  const uint32_t title_key = live_record_title_key(entry->title);
  const struct held_event *same_number = event_in(guide, entry->event_id);
  if (same_number && is_event_of(same_number, entry, channel_number, title_key)) {
    return same_number->id;
  }
  const struct held_event *nearest = NULL;
  int64_t nearest_apart = 0;
  for (int i = 0; i < guide->count; i++) {
    const struct held_event *event = &guide->events[i];
    if (event->channel_number != channel_number || event->title_key != title_key) continue;
    if (event->start >= entry->stop || event->stop <= entry->start) continue;
    const int64_t apart = event->start > entry->start ? event->start - entry->start
      : entry->start - event->start;
    if (nearest && apart >= nearest_apart) continue;
    nearest = event;
    nearest_apart = apart;
  }
  if (nearest) return nearest->id;
  return same_number ? 0 : entry->event_id;
}

static int is_event_of(const struct held_event *event, const struct upcoming *entry,
  int channel_number, uint32_t title_key) {
  if (channel_number >= 0 && event->channel_number != channel_number) return 0;
  return event->title_key == title_key ||
    (event->start < entry->stop && entry->start < event->stop);
}

static const struct held_guide *guide_that_shows(uint32_t event_id) {
  if (event_in(&held, event_id)) return &held;
  return event_in(&held_before, event_id) ? &held_before : NULL;
}

static void hold_guide(const struct ui_guide *guide) {
  if (!guide) return;
  struct held_event *events = calloc((size_t)guide->event_count + 1, sizeof *events);
  if (!events) return;
  for (int i = 0; i < guide->event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    events[i] = (struct held_event){
      .start = event->start,
      .stop = event->stop,
      .id = event->id,
      .title_key = live_record_title_key(guide->text + event->title),
      .channel_number = guide->channels[event->channel].number,
    };
  }
  free(held_before.events);
  held_before = held;
  held = (struct held_guide){events, guide->event_count};
}

static void look_for_moved_programmes(void) {
  if (!held.count || monotonic_seconds() - guide_read_at < REREAD_AFTER_SECONDS) return;
  cJSON *listing = tvh_get_json(NOW_LISTING_PATH);
  const cJSON *event;
  int moved = 0;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(listing, "entries")) {
    const uint32_t event_id = (uint32_t)tvh_number(event, "eventId");
    if (!event_id || event_in(&held, event_id) || was_unknown(event_id)) continue;
    still_unknown[still_unknown_next] = event_id;
    still_unknown_next = (still_unknown_next + 1) % UNKNOWN_LIMIT;
    moved++;
  }
  cJSON_Delete(listing);
  if (!moved) return;
  printf("FREETVBOXD GUIDE MOVED ON_NOW=%d\n", moved);
  guide_changed = 1;
}

static int was_unknown(uint32_t event_id) {
  for (int i = 0; i < UNKNOWN_LIMIT; i++) {
    if (still_unknown[i] == event_id) return 1;
  }
  return 0;
}

static void check_start_later(const struct created_entry *created) {
  if (!created->uuid[0]) return;
  struct start_check *slot = free_start_check();
  const int64_t wait = created->start - (int64_t)time(NULL);
  *slot = (struct start_check){.due = monotonic_seconds() + (wait > 0 ? wait : 0) +
    START_CHECK_SECONDS};
  snprintf(slot->uuid, sizeof slot->uuid, "%s", created->uuid);
}

static struct start_check *free_start_check(void) {
  struct start_check *soonest = &start_checks[0];
  for (int i = 0; i < START_CHECK_LIMIT; i++) {
    if (!start_checks[i].uuid[0]) return &start_checks[i];
    if (start_checks[i].due < soonest->due) soonest = &start_checks[i];
  }
  return soonest;
}

static int64_t next_start_check(void) {
  int64_t due = INT64_MAX;
  for (int i = 0; i < START_CHECK_LIMIT; i++) {
    if (start_checks[i].uuid[0] && start_checks[i].due < due) due = start_checks[i].due;
  }
  return due;
}

static void check_start_when_due(void) {
  if (monotonic_seconds() < next_start_check()) return;
  cJSON *upcoming = tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  cJSON *failed = upcoming ? tvh_get_json("/api/dvr/entry/grid_failed?limit=1000") : NULL;
  int warned = 0;
  for (int i = 0; i < START_CHECK_LIMIT; i++) {
    struct start_check *check = &start_checks[i];
    if (!check->uuid[0] || monotonic_seconds() < check->due) continue;
    const enum live_record_start outcome = upcoming
      ? live_record_start_outcome(upcoming, failed, check->uuid) : LIVE_RECORD_GONE;
    printf("FREETVBOXD GUIDE START_CHECK UUID=%s OUTCOME=%d\n", check->uuid, (int)outcome);
    check->uuid[0] = 0;
    if (outcome == LIVE_RECORD_NO_TUNER) set_message(NO_TUNER_STARTED);
    if (outcome == LIVE_RECORD_NOT_STARTED) set_message(NOT_STARTED);
    warned |= outcome == LIVE_RECORD_NO_TUNER || outcome == LIVE_RECORD_NOT_STARTED;
  }
  cJSON_Delete(failed);
  cJSON_Delete(upcoming);
  if (warned) refresh_marks(0);
}

static void forget_start_check(const char *uuid) {
  for (int i = 0; i < START_CHECK_LIMIT; i++) {
    if (!strcmp(start_checks[i].uuid, uuid)) start_checks[i].uuid[0] = 0;
  }
}

static int entry_running_now(const char *uuid) {
  cJSON *grid = tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  const int running = live_record_entry_running(grid, uuid, (int64_t)time(NULL));
  cJSON_Delete(grid);
  return running;
}

static const char *stop_entry(const char *uuid, const char *success) {
  forget_start_check(uuid);
  return tvh_stop_recording(uuid) ? "The recording could not be changed" : success;
}

static const char *cancel_entry(const char *uuid, const char *cancelled, const char *stopped) {
  forget_start_check(uuid);
  const struct cancel_port tvheadend = {tvh_get_json, tvh_post_form};
  const enum cancel_result result = cancel_recording(&tvheadend, uuid);
  if (result == CANCEL_ALREADY_RECORDING) return stop_entry(uuid, stopped);
  return result == CANCEL_FAILED ? "The recording could not be changed" : cancelled;
}

static const char *run_step(const struct live_record_step *step) {
  if (step->kind == LIVE_RECORD_STOP) return stop_entry(step->uuid, "");
  if (step->kind == LIVE_RECORD_CANCEL) return cancel_entry(step->uuid, "", "");
  return post_uuid(LIVE_RECORD_DELETE_PATH, step->uuid, "");
}

static const char *record_manual(const struct request *request) {
  if (!ensure_config()) return "The recorder is not ready yet";
  const struct tvh_guide_channel *channel = guide_channel_numbered((int)request->event_id);
  if (!channel) return "The recording could not be scheduled";
  if (!request->forced && !tuner_free_for(request->text)) {
    hold_live_clash(request);
    return "";
  }
  const struct live_record_manual manual = {
    channel->uuid, channel->name, config_uuid, (int64_t)time(NULL), request->minutes,
    settings_clock_24_hour(),
  };
  char uuid[UUID_TEXT] = "";
  post_conf("/api/dvr/entry/create", live_record_manual_conf(&manual), uuid, sizeof uuid);
  struct created_entry created = {.start = manual.start};
  snprintf(created.uuid, sizeof created.uuid, "%s", uuid);
  check_start_later(&created);
  printf("FREETVBOXD GUIDE MANUAL CHANNEL=%u MINUTES=%d UUID=%s\n", request->event_id,
    request->minutes, uuid[0] ? uuid : "none");
  return uuid[0] ? "" : "The recording could not be scheduled";
}

static const char *stop_manual(int channel_number) {
  const struct tvh_guide_channel *channel = guide_channel_numbered(channel_number);
  cJSON *grid = channel ? tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000") : NULL;
  const cJSON *entry = live_record_manual_entry(grid, channel ? channel->uuid : "");
  char uuid[UUID_TEXT];
  snprintf(uuid, sizeof uuid, "%s", tvh_string(entry, "uuid"));
  const int running = live_record_entry_running(grid, uuid, (int64_t)time(NULL)) > 0;
  cJSON_Delete(grid);
  if (!uuid[0]) return "That recording is no longer scheduled";
  const struct live_record_step step = {running ? LIVE_RECORD_STOP : LIVE_RECORD_CANCEL, uuid};
  return run_step(&step);
}

static const struct tvh_guide_channel *guide_channel_numbered(int number) {
  ensure_guide_channels();
  for (int i = 0; i < guide_channel_count; i++) {
    if (guide_channels[i].number == number) return &guide_channels[i];
  }
  return NULL;
}

static int tuner_free_for(const char *service) {
  pthread_mutex_lock(&guide_lock);
  const guide_tuner_view_fn view = tuner_view;
  pthread_mutex_unlock(&guide_lock);
  struct ui_tuner tuners[UI_TUNERS] = {0};
  if (view) view(tuners, UI_TUNERS);
  if (!tuners[0].state[0] || live_record_tuner_free(tuners, NULL, UI_TUNERS, 0)) return 1;
  cJSON *subscriptions = tvh_get_json("/api/status/subscriptions");
  if (!subscriptions) return 1;
  int recording[UI_TUNERS];
  for (int i = 0; i < UI_TUNERS; i++) {
    recording[i] = subscriptions_record_on(subscriptions, tuners[i].frequency_hz);
  }
  cJSON_Delete(subscriptions);
  const int tuner_free = live_record_tuner_free(tuners, recording, UI_TUNERS,
    frequency_of(service));
  printf("FREETVBOXD GUIDE TUNER_CHECK FREE=%d RECORDING=%d,%d,%d,%d\n", tuner_free, recording[0],
    recording[1], recording[2], recording[3]);
  return tuner_free;
}

static uint32_t frequency_of(const char *service) {
  struct tvh_live_service live = {0};
  return service[0] && !tvh_read_live_service(service, &live) ? live.frequency_hz : 0;
}

static void hold_live_clash(const struct request *request) {
  pthread_mutex_lock(&guide_lock);
  live_clash = (struct guide_live_clash){
    .event_id = request->kind == REQUEST_EVENT ? request->event_id : 0,
    .channel_number = request->kind == REQUEST_MANUAL ? (int)request->event_id : -1,
    .minutes = request->minutes,
  };
  snprintf(live_clash.service, sizeof live_clash.service, "%s", request->text);
  live_clash_ready = 1;
  pthread_mutex_unlock(&guide_lock);
  printf("FREETVBOXD GUIDE LIVE_CLASH EVENT=%u CHANNEL=%d\n", live_clash.event_id,
    live_clash.channel_number);
}

static const char *record(uint32_t event_id, const struct ui_recording_rules *rules,
  const char *comment, struct created_entry *out) {
  if (!ensure_config()) return "The recorder is not ready yet";
  struct programme programme;
  if (load_programme(event_id, &programme)) return "That programme is no longer in the guide";
  const struct upcoming *booked = find_upcoming(event_id);
  if (booked) {
    if (out) *out = (struct created_entry){.start = programme.start};
    if (out) snprintf(out->uuid, sizeof out->uuid, "%s", booked->uuid);
    return "Recording scheduled";
  }
  remove_skipped_entry(event_id);
  char form[FORM_TEXT];
  char encoded[FORM_TEXT / 4];
  form_encode(comment ? comment : "", encoded, sizeof encoded);
  snprintf(form, sizeof form, "event_id=%u&config_uuid=%s%s%s", event_id, config_uuid,
    comment ? "&comment=" : "", comment ? encoded : "");
  cJSON *created = tvh_post_json("/api/dvr/entry/create_by_event", form);
  if (!created) return "The recording could not be scheduled";
  char uuid[UUID_TEXT];
  first_uuid(created, uuid, sizeof uuid);
  cJSON_Delete(created);
  if (!uuid[0]) return result_without_an_entry(event_id);
  const int start_early = recording_rules_start_early(programme.start, (int64_t)time(NULL),
    rules->start_early);
  const int failed = save_padding(uuid, start_early, rules->finish_late);
  printf("FREETVBOXD GUIDE PADDING UUID=%s BEFORE=%d AFTER=%d RC=%d\n", uuid, start_early,
    rules->finish_late, failed);
  if (out) {
    snprintf(out->uuid, sizeof out->uuid, "%s", uuid);
    out->start = programme.start;
  }
  return "Recording scheduled";
}

static const char *result_without_an_entry(uint32_t event_id) {
  read_upcoming();
  return find_upcoming(event_id) ? "Recording scheduled" : "The recording could not be scheduled";
}

static void remove_skipped_entry(uint32_t event_id) {
  cJSON *grid = tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  const char *uuid = live_record_skipped_entry(grid, event_id);
  if (uuid[0]) {
    const int failed = tvh_remove_recording(uuid);
    printf("FREETVBOXD GUIDE SKIPPED_ENTRY REMOVED UUID=%s RC=%d\n", uuid, failed);
  }
  cJSON_Delete(grid);
}

static void first_uuid(const cJSON *created, char *out, size_t size) {
  const cJSON *uuid = cJSON_GetObjectItem(created, "uuid");
  if (cJSON_IsArray(uuid)) uuid = cJSON_GetArrayItem(uuid, 0);
  snprintf(out, size, "%s", cJSON_IsString(uuid) ? uuid->valuestring : "");
}

static const char *save_entry_padding(const char *uuid, const struct ui_recording_rules *padding) {
  const int failed = save_padding(uuid, padding->start_early, padding->finish_late);
  printf("FREETVBOXD GUIDE ENTRY_PADDING UUID=%s BEFORE=%d AFTER=%d RC=%d\n", uuid,
    padding->start_early, padding->finish_late, failed);
  return failed ? "The extra time could not be changed" : "Extra time changed";
}

static int save_padding(const char *uuid, int start_early, int finish_late) {
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  cJSON_AddNumberToObject(node, "start_extra", recording_rules_padding(start_early, 0));
  cJSON_AddNumberToObject(node, "stop_extra", recording_rules_padding(finish_late, 0));
  return save_node(node);
}

static int save_node(cJSON *node) {
  char *json = cJSON_PrintUnformatted(node);
  cJSON_Delete(node);
  if (!json) return 1;
  const size_t form_size = strlen(json) * 3 + 8;
  char *form = malloc(form_size);
  int failed = 1;
  if (form) {
    memcpy(form, "node=", 5);
    form_encode(json, form + 5, form_size - 5);
    failed = tvh_post_form("/api/idnode/save", form);
  }
  free(form);
  free(json);
  return failed;
}

static int recorded(const char *result) {
  return !strcmp(result, "Recording scheduled") || !strcmp(result, "Series recording set up") ||
    !strcmp(result, "Series recording resumed");
}

static const char *record_series(uint32_t event_id, const struct ui_recording_rules *rules) {
  if (!ensure_config()) return "The recorder is not ready yet";
  struct programme programme;
  if (load_programme(event_id, &programme)) return "That programme is no longer in the guide";
  const struct tvh_series_rule *existing = NULL;
  if (find_series_rule(&programme, &existing) < 0) return "The series could not be set up";
  if (existing && existing->enabled) return "This series is already set up";
  if (existing) return enable_series_rule(existing, &programme, rules);
  char uuid[UUID_TEXT] = "";
  create_series_rule(&programme, rules, RECORDING_RULES_SERIES_COMMENT, uuid, sizeof uuid);
  const struct tvh_series_rule *created = NULL;
  if (uuid[0]) find_series_rule(&programme, &created);
  printf("FREETVBOXD GUIDE SERIES TITLE=%s CHANNEL=%s RULE=%s FOUND=%d\n", programme.title,
    programme.channel, uuid[0] ? uuid : "none", created != NULL);
  return created ? "Series recording set up" : "The series could not be set up";
}

static const char *enable_series_rule(const struct tvh_series_rule *rule,
  const struct programme *programme, const struct ui_recording_rules *rules) {
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", rule->uuid);
  cJSON_AddBoolToObject(node, "enabled", 1);
  cJSON_AddNumberToObject(node, "start_extra", recording_rules_padding(rules->start_early, 0));
  cJSON_AddNumberToObject(node, "stop_extra", recording_rules_padding(rules->finish_late, 0));
  if (save_node(node)) return "The series could not be set up";
  const struct tvh_series_rule *enabled = NULL;
  find_series_rule(programme, &enabled);
  return enabled && enabled->enabled ? "Series recording resumed" : "The series could not be set up";
}

static int load_programme(uint32_t event_id, struct programme *out) {
  cJSON *loaded = guide_event_load(tvh_get_json, event_id);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(loaded, "entries"), 0);
  out->event_id = (uint32_t)tvh_number(event, "eventId");
  snprintf(out->title, sizeof out->title, "%s", tvh_string(event, "title"));
  snprintf(out->channel, sizeof out->channel, "%s", tvh_string(event, "channelUuid"));
  out->start = (int64_t)tvh_number(event, "start");
  out->stop = (int64_t)tvh_number(event, "stop");
  cJSON_Delete(loaded);
  return !out->title[0] || !out->channel[0];
}

static int find_series_rule(const struct programme *programme,
  const struct tvh_series_rule **found) {
  const int count = tvh_read_series_rules(series_rules, SERIES_RULE_LIMIT);
  if (count < 0) return -1;
  for (int i = 0; i < count; i++) {
    const struct tvh_series_rule *rule = &series_rules[i];
    const int same_channel = !rule->channel[0] || !strcmp(rule->channel, programme->channel);
    const int same_title = !strcasecmp(rule->name, programme->title);
    if (same_channel && same_title && (!*found || rule->enabled)) *found = rule;
  }
  return count;
}

static void create_series_rule(const struct programme *programme,
  const struct ui_recording_rules *rules, const char *comment, char *uuid, size_t size) {
  post_conf("/api/dvr/autorec/create", series_rule_conf(programme, rules, comment), uuid, size);
}

static void post_conf(const char *path, cJSON *conf, char *uuid, size_t size) {
  char *json = cJSON_PrintUnformatted(conf);
  cJSON_Delete(conf);
  if (!json) return;
  const size_t form_size = strlen(json) * 3 + 8;
  char *form = malloc(form_size);
  if (form) {
    memcpy(form, "conf=", 5);
    form_encode(json, form + 5, form_size - 5);
    cJSON *created = tvh_post_json(path, form);
    first_uuid(created, uuid, size);
    cJSON_Delete(created);
  }
  free(form);
  free(json);
}

static cJSON *series_rule_conf(const struct programme *programme,
  const struct ui_recording_rules *rules, const char *comment) {
  static const int every_day[] = {1, 2, 3, 4, 5, 6, 7};
  char title[UI_LONG_TEXT * 2 + sizeof SAME_SHOW_SUFFIX];
  anchored_title(programme->title, title, sizeof title);
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "name", programme->title);
  cJSON_AddStringToObject(conf, "title", title);
  cJSON_AddBoolToObject(conf, "fulltext", 0);
  cJSON_AddStringToObject(conf, "channel", programme->channel);
  cJSON_AddStringToObject(conf, "start", "Any");
  cJSON_AddStringToObject(conf, "start_window", "Any");
  cJSON_AddItemToObject(conf, "weekdays", cJSON_CreateIntArray(every_day, 7));
  cJSON_AddNumberToObject(conf, "pri", 2);
  cJSON_AddNumberToObject(conf, "record", RECORDING_RULES_RECORD_ALL);
  cJSON_AddNumberToObject(conf, "start_extra", recording_rules_padding(rules->start_early, 0));
  cJSON_AddNumberToObject(conf, "stop_extra", recording_rules_padding(rules->finish_late, 0));
  cJSON_AddNumberToObject(conf, "maxcount", 0);
  cJSON_AddStringToObject(conf, "config_name", config_uuid);
  cJSON_AddStringToObject(conf, "comment", comment);
  return conf;
}

static const char *watch_words(const char *words, int descriptions) {
  if (!ensure_config()) return "The recorder is not ready yet";
  struct programme named = {0};
  watch_words_rule_name(words, descriptions, named.title, sizeof named.title);
  const struct tvh_series_rule *existing = NULL;
  if (find_series_rule(&named, &existing) < 0) return "The words could not be added";
  if (existing && existing->enabled) return "Already on the Watchlist";
  const struct ui_recording_rules rules = default_rules();
  const enum watch_words_verdict verdict = judge_words(words, descriptions, rules.channels);
  if (verdict == WATCH_WORDS_OVER_LIMIT) return WATCH_WORDS_OVER_LIMIT_TEXT;
  if (verdict == WATCH_WORDS_UNKNOWN) return WATCH_WORDS_UNKNOWN_TEXT;
  if (existing) {
    return recorded(enable_series_rule(existing, &named, &rules)) ? "Added to the Watchlist"
      : "The words could not be added";
  }
  char uuid[UUID_TEXT] = "";
  char comment[UI_LONG_TEXT];
  recording_rules_comment_with_channels(RECORDING_RULES_WATCH_WORDS_COMMENT, rules.channels,
    comment, sizeof comment);
  post_conf("/api/dvr/autorec/create", words_rule_conf(&named, &rules, comment, words, descriptions),
    uuid, sizeof uuid);
  printf("FREETVBOXD GUIDE WATCH_WORDS WORDS=%s DESCRIPTIONS=%d RULE=%s\n", words, descriptions,
    uuid[0] ? uuid : "none");
  return uuid[0] ? "Added to the Watchlist" : "The words could not be added";
}

static enum watch_words_verdict judge_words(const char *words, int descriptions, int channels) {
  const struct watch_words_channels from = {&channels, records_from,
    schedule_recording_channels(channels)};
  const int64_t now = (int64_t)time(NULL);
  char path[WATCH_WORDS_PATH_SIZE];
  watch_words_guide_path(now, path, sizeof path);
  cJSON *guide = tvh_get_json(path);
  const int known = watch_words_guide_known(guide, &from);
  cJSON_Delete(guide);
  if (!known) return WATCH_WORDS_UNKNOWN;
  watch_words_scope_path(words, descriptions, now, path, sizeof path);
  cJSON *matches = tvh_get_json(path);
  struct watch_words_matches found;
  const enum watch_words_verdict verdict = watch_words_find(words, matches, &from, &found)
    ? WATCH_WORDS_UNKNOWN : watch_words_judge(&found, descriptions);
  printf("FREETVBOXD GUIDE WORD_MATCHES WORDS=%s TITLES=%d DESCRIPTIONS=%d VERDICT=%d\n", words,
    found.titles, found.descriptions, (int)verdict);
  watch_words_matches_free(&found);
  cJSON_Delete(matches);
  return verdict;
}

static int records_from(const void *channels, const char *channel_uuid) {
  return schedule_channel_records(channel_uuid, *(const int *)channels);
}

static cJSON *words_rule_conf(const struct programme *named, const struct ui_recording_rules *rules,
  const char *comment, const char *words, int descriptions) {
  char pattern[WATCH_WORDS_PATTERN_SIZE];
  watch_words_pattern(words, pattern, sizeof pattern);
  cJSON *conf = series_rule_conf(named, rules, comment);
  cJSON_ReplaceItemInObject(conf, "title", cJSON_CreateString(pattern));
  cJSON_ReplaceItemInObject(conf, "fulltext", cJSON_CreateBool(descriptions));
  return conf;
}

static const char *save_series_rules(const char *uuid, const struct ui_recording_rules *rules) {
  cJSON *grid = tvh_get_json("/api/dvr/autorec/grid?limit=1000");
  const cJSON *rule = find_rule_json(grid, uuid);
  if (!rule) {
    cJSON_Delete(grid);
    return grid ? "That series is no longer scheduled" : "The series could not be changed";
  }
  char kept[UI_LONG_TEXT * 2];
  char comment[UI_LONG_TEXT * 2];
  recording_rules_comment_with_keep(tvh_string(rule, "comment"), rules->keep, kept, sizeof kept);
  recording_rules_comment_with_skip(kept, !rules->record_repeats, comment, sizeof comment);
  if (recording_rules_is_watch(comment)) {
    char with_channels[UI_LONG_TEXT * 2];
    recording_rules_comment_with_channels(comment, rules->channels, with_channels,
      sizeof with_channels);
    snprintf(comment, sizeof comment, "%s", with_channels);
  }
  cJSON_Delete(grid);
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  cJSON_AddNumberToObject(node, "start_extra", recording_rules_padding(rules->start_early, 0));
  cJSON_AddNumberToObject(node, "stop_extra", recording_rules_padding(rules->finish_late, 0));
  cJSON_AddStringToObject(node, "comment", comment);
  return save_node(node) ? "The series could not be changed" : "Series recording changed";
}

static cJSON *find_rule_json(const cJSON *grid, const char *uuid) {
  cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (!strcmp(tvh_string(entry, "uuid"), uuid)) return entry;
  }
  return NULL;
}

static void anchored_title(const char *title, char *out, size_t size) {
  size_t used = 0;
  out[used++] = '^';
  for (const char *at = title; *at && used + 2 < size - sizeof SAME_SHOW_SUFFIX; at++) {
    if (strchr(REGEX_SYNTAX, *at)) out[used++] = '\\';
    out[used++] = *at;
  }
  snprintf(out + used, size - used, "%s", SAME_SHOW_SUFFIX);
}

static const char *cancel(uint32_t event_id) {
  const struct upcoming *entry = find_upcoming(event_id);
  if (!entry) return "That recording is no longer scheduled";
  const int running = entry_running_now(entry->uuid);
  if (running > 0 || (running < 0 && entry->recording)) {
    return stop_entry(entry->uuid, "Recording stopped");
  }
  if (!entry->autorec[0]) {
    return cancel_entry(entry->uuid, "Recording cancelled", "Recording stopped");
  }
  stopped_episodes_note(entry->uuid);
  char node[FORM_TEXT / 2];
  char encoded[FORM_TEXT / 2 * 3 / 2];
  char form[FORM_TEXT];
  snprintf(node, sizeof node, "{\"uuid\":\"%s\",\"enabled\":false}", entry->uuid);
  form_encode(node, encoded, sizeof encoded);
  snprintf(form, sizeof form, "node=%s", encoded);
  return tvh_post_form("/api/idnode/save", form) ? "The recording could not be cancelled"
    : "Recording cancelled";
}

static const char *cancel_series(uint32_t event_id) {
  const struct upcoming *entry = find_upcoming(event_id);
  struct tvh_series_rule rule = {0};
  if (entry) series_rule_of(entry, &rule);
  else rule_of_ended_episode(event_id, &rule);
  if (!rule.uuid[0]) return "That series is no longer scheduled";
  return post_uuid(LIVE_RECORD_DELETE_PATH, rule.uuid, "Series recording cancelled");
}

static const char *stop_and_cancel_series(uint32_t event_id) {
  const struct upcoming *entry = find_upcoming(event_id);
  struct tvh_series_rule rule = {0};
  if (!entry) {
    rule_of_ended_episode(event_id, &rule);
    if (!rule.uuid[0]) return "That recording is no longer scheduled";
    const char *failed = post_uuid(LIVE_RECORD_DELETE_PATH, rule.uuid, "");
    return failed[0] ? failed : stop_other_episodes(&rule, "");
  }
  series_rule_of(entry, &rule);
  struct live_record_step steps[LIVE_RECORD_STEP_LIMIT];
  const int running = entry_running_now(entry->uuid);
  const int recording = running > 0 || (running < 0 && entry->recording);
  const int count = live_record_stop_and_cancel_steps(entry->uuid, recording, rule.uuid, steps);
  for (int i = 0; i < count; i++) {
    const char *failed = run_step(&steps[i]);
    printf("FREETVBOXD GUIDE STOP_AND_CANCEL STEP=%d UUID=%s RC=%d\n", (int)steps[i].kind,
      steps[i].uuid, failed[0] != 0);
    if (failed[0]) return failed;
  }
  if (!rule.uuid[0]) return "Recording stopped. The series was not found";
  return stop_other_episodes(&rule, entry->uuid);
}

static void rule_of_ended_episode(uint32_t event_id, struct tvh_series_rule *out) {
  const struct held_guide *guide = guide_that_shows(event_id);
  const struct held_event *shown = guide ? event_in(guide, event_id) : NULL;
  const struct tvh_guide_channel *channel = shown
    ? guide_channel_numbered(shown->channel_number) : NULL;
  const int count = channel ? tvh_read_series_rules(series_rules, SERIES_RULE_LIMIT) : 0;
  for (int i = 0; i < count; i++) {
    const struct tvh_series_rule *rule = &series_rules[i];
    if (!rule->enabled || recording_rules_is_watch(rule->comment)) continue;
    if (strcmp(rule->channel, channel->uuid)) continue;
    if (live_record_title_key(rule->name) != shown->title_key) continue;
    *out = *rule;
    return;
  }
}

static const char *stop_other_episodes(const struct tvh_series_rule *rule,
  const char *stopped_uuid) {
  const char *result = "";
  for (int i = 0; i < upcoming_count; i++) {
    const struct upcoming *episode = &upcoming[i];
    if (!episode->recording || !strcmp(episode->uuid, stopped_uuid)) continue;
    if (!records_series(episode, rule)) continue;
    const char *failed = stop_entry(episode->uuid, "");
    printf("FREETVBOXD GUIDE STOP_AND_CANCEL OTHER_EPISODE=%s RC=%d\n", episode->uuid,
      failed[0] != 0);
    if (failed[0]) result = failed;
  }
  return result;
}

static int records_series(const struct upcoming *entry, const struct tvh_series_rule *rule) {
  if (entry->autorec[0]) return !strcmp(entry->autorec, rule->uuid);
  const struct live_record_target target = {entry->title, entry->channel, ""};
  return live_record_find_rule(rule, 1, &target) != NULL;
}

static void series_rule_of(const struct upcoming *entry, struct tvh_series_rule *out) {
  const int count = tvh_read_series_rules(series_rules, SERIES_RULE_LIMIT);
  const struct live_record_target target = {entry->title, entry->channel, entry->autorec};
  const struct tvh_series_rule *rule = count > 0
    ? live_record_find_rule(series_rules, count, &target) : NULL;
  if (rule) *out = *rule;
  else snprintf(out->uuid, sizeof out->uuid, "%s", entry->autorec);
}

static int has_series_rule(const struct upcoming *entry, int rule_count) {
  if (entry->autorec[0]) return 1;
  const struct live_record_target target = {entry->title, entry->channel, ""};
  return rule_count > 0 && live_record_find_rule(series_rules, rule_count, &target) != NULL;
}

static const char *post_uuid(const char *path, const char *uuid, const char *success) {
  char form[FORM_TEXT];
  snprintf(form, sizeof form, "uuid=%s", uuid);
  return tvh_post_form(path, form) ? "The recording could not be changed" : success;
}

static const struct upcoming *find_upcoming(uint32_t event_id) {
  const struct held_guide *guide = guide_that_shows(event_id);
  for (int i = 0; event_id && i < upcoming_count; i++) {
    const uint32_t shown = guide ? shown_event_in(guide, &upcoming[i]) : upcoming[i].event_id;
    if (shown == event_id) return &upcoming[i];
  }
  return NULL;
}

static int ensure_config(void) {
  if (config_uuid[0]) return 1;
  cJSON *grid = tvh_get_json("/api/dvr/config/grid?limit=100");
  if (!grid) return 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    const int is_default = !tvh_string(entry, "name")[0];
    if (!config_uuid[0] || is_default) {
      snprintf(config_uuid, sizeof config_uuid, "%s", tvh_string(entry, "uuid"));
    }
    if (is_default) break;
  }
  cJSON_Delete(grid);
  return config_uuid[0] != 0;
}

static void refresh_marks(unsigned finished) {
  int rule_count = 0;
  const int fresh = read_recordings(&rule_count);
  pthread_mutex_lock(&guide_lock);
  if (fresh) put_marks(rule_count);
  handled += finished;
  marks_generation++;
  pthread_mutex_unlock(&guide_lock);
}

static int read_recordings(int *rule_count) {
  const int fresh = read_upcoming();
  *rule_count = fresh ? tvh_read_series_rules(series_rules, SERIES_RULE_LIMIT) : 0;
  return fresh;
}

static void put_marks(int rule_count) {
  mark_count = 0;
  for (int i = 0; i < upcoming_count; i++) {
    const uint32_t shown = shown_event_of(&upcoming[i]);
    if (!shown) continue;
    struct ui_guide_mark *mark = &marks[mark_count++];
    mark->event_id = shown;
    mark->state = upcoming[i].recording ? UI_GUIDE_RECORDING : UI_GUIDE_SCHEDULED;
    mark->series = has_series_rule(&upcoming[i], rule_count);
  }
  published_manual = read_manual;
}

static int read_upcoming(void) {
  cJSON *grid = tvh_get_json("/api/dvr/entry/grid_upcoming?limit=1000");
  if (!grid) return 0;
  const int64_t now = (int64_t)time(NULL);
  upcoming_count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (upcoming_count == GUIDE_MARK_LIMIT) break;
    const cJSON *enabled = cJSON_GetObjectItem(entry, "enabled");
    const uint32_t event_id = (uint32_t)tvh_number(entry, "broadcast");
    if (cJSON_IsFalse(enabled)) continue;
    struct upcoming *out = &upcoming[upcoming_count];
    out->event_id = event_id;
    out->start = (int64_t)tvh_number(entry, "start");
    out->stop = (int64_t)tvh_number(entry, "stop");
    snprintf(out->uuid, sizeof out->uuid, "%s", tvh_string(entry, "uuid"));
    snprintf(out->autorec, sizeof out->autorec, "%s", tvh_string(entry, "autorec"));
    snprintf(out->title, sizeof out->title, "%s", tvh_string(entry, "disp_title"));
    snprintf(out->channel, sizeof out->channel, "%s", tvh_string(entry, "channel"));
    const char *status = tvh_string(entry, "sched_status");
    const int airing = tvh_number(entry, "start") <= now && now < tvh_number(entry, "stop");
    out->recording = status[0] ? !strcmp(status, "recording") : airing;
    if (event_id || shown_event_of(out)) upcoming_count++;
  }
  next_look_seconds = live_record_next_look(grid, now, MARKS_REFRESH_SECONDS);
  note_manual_recording(grid);
  cJSON_Delete(grid);
  return 1;
}

static void note_manual_recording(const cJSON *grid) {
  const cJSON *entry = live_record_manual_entry(grid, NULL);
  const int number = entry ? channel_number_with_uuid(tvh_string(entry, "channel")) : -1;
  read_manual = (struct guide_manual_recording){number, (int64_t)tvh_number(entry, "stop")};
}

static int channel_number_with_uuid(const char *uuid) {
  ensure_guide_channels();
  for (int i = 0; i < guide_channel_count; i++) {
    if (!strcmp(guide_channels[i].uuid, uuid)) return guide_channels[i].number;
  }
  return -1;
}

static void ensure_guide_channels(void) {
  if (guide_channel_count) return;
  const int count = tvh_read_guide_channels(guide_channels, UI_GUIDE_CHANNELS);
  guide_channel_count = count > 0 ? count : 0;
}

static int refresh_guide(void) {
  const int count = tvh_read_guide_channels(guide_channels, UI_GUIDE_CHANNELS);
  if (count < 0) return 0;
  guide_channel_count = count;
  guide_icons_update(guide_channels, count);
  struct guide_builder builder;
  if (guide_builder_init(&builder)) return 0;
  int events = 0;
  int with_programmes = 0;
  static unsigned char has_programmes[UI_GUIDE_CHANNELS];
  for (int i = 0; i < count; i++) {
    const int channel = guide_builder_add_channel(&builder, guide_channels[i].number,
      guide_channels[i].name);
    const int fetched = channel < 0 ? -1
      : fetch_channel_events(&builder, channel, guide_channels[i].uuid);
    if (fetched < 0) {
      guide_builder_discard(&builder);
      return 0;
    }
    events += fetched;
    has_programmes[i] = fetched > 0;
    with_programmes += has_programmes[i];
    run_requests();
    usleep(CHANNEL_PAUSE_US);
  }
  printf("FREETVBOXD GUIDE CHANNELS=%d EVENTS=%d\n", count, events);
  if (!events && guide_shown) {
    guide_builder_discard(&builder);
    return 0;
  }
  guide_read_at = monotonic_seconds();
  if (events) {
    note_guide_read(count, with_programmes);
    note_guide_gaps(has_programmes, count);
  }
  struct ui_guide *guide = with_history(guide_builder_finish(&builder, 1));
  if (events && guide_store_save(guide, cache_file)) printf("FREETVBOXD GUIDE CACHE SAVE FAILED\n");
  publish_guide_with_marks(guide);
  return events > 0;
}

static int fetch_channel_events(struct guide_builder *builder, int channel, const char *uuid) {
  int fetched = 0;
  for (;;) {
    char path[256];
    snprintf(path, sizeof path,
      "/api/epg/events/grid?channel=%s&sort=start&dir=ASC&limit=%d&start=%d", uuid, PAGE_LIMIT,
      fetched);
    cJSON *page = tvh_get_json(path);
    if (!page) return -1;
    const cJSON *entries = cJSON_GetObjectItem(page, "entries");
    const int received = cJSON_GetArraySize(entries);
    const int total = (int)tvh_number(page, "totalCount");
    guide_builder_add_events(builder, channel, entries);
    cJSON_Delete(page);
    fetched += received;
    if (!received || fetched >= total) return fetched;
  }
}

static struct ui_guide *with_history(struct ui_guide *fresh) {
  const int64_t now = (int64_t)time(NULL);
  struct ui_guide *previous = guide_store_load(cache_file, guide_history_start(now));
  int carried = 0;
  struct ui_guide *merged = guide_store_with_history(fresh, previous, now, &carried);
  guide_store_free(previous);
  printf("FREETVBOXD GUIDE CARRIED EVENTS=%d\n", carried);
  if (!merged) return fresh;
  guide_store_free(fresh);
  return merged;
}

static void publish_guide_with_marks(struct ui_guide *guide) {
  hold_guide(guide);
  int rule_count = 0;
  const int fresh = read_recordings(&rule_count);
  pthread_mutex_lock(&guide_lock);
  struct ui_guide *stale = put_guide(guide);
  if (fresh) put_marks(rule_count);
  marks_generation += fresh != 0;
  pthread_mutex_unlock(&guide_lock);
  guide_store_free(stale);
}

static void publish_guide(struct ui_guide *guide) {
  hold_guide(guide);
  pthread_mutex_lock(&guide_lock);
  struct ui_guide *stale = put_guide(guide);
  pthread_mutex_unlock(&guide_lock);
  guide_store_free(stale);
}

static struct ui_guide *put_guide(struct ui_guide *guide) {
  guide_shown = 1;
  struct ui_guide *stale = published;
  published = guide;
  return stale;
}

static void set_message(const char *text) {
  pthread_mutex_lock(&guide_lock);
  snprintf(message, sizeof message, "%s", text);
  pthread_mutex_unlock(&guide_lock);
}

static void form_encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 < size; at++) {
    const int plain = isalnum(*at) || *at == '-' || *at == '_' || *at == '.' || *at == '~';
    if (plain) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*at >> 4];
    out[used++] = hex[*at & 15];
  }
  out[used] = 0;
}

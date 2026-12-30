#include <stdio.h>
#include <string.h>
#include "own_stream_player.h"
#include "own_stream_reasons.h"
#include "own_stream_session.h"
#include "own_streams.h"

#define URL_BYTES 96
#define START_AS_TV_MS 2000

static const struct own_stream_player *hands;
static struct own_stream playing;
static struct own_stream_retry retry;
static struct own_stream_session_view session;
static unsigned run;
static int noted_plays;
static char refusal[OWN_STREAM_WORD_SIZE];

static void connect_now(void);
static void disconnect_now(void);
static void note_video(void);
static void note_health(void);
static const char *silent_refusal(void);

int own_stream_player_begin(const struct own_stream_player *player, const char *id) {
  own_stream_player_end();
  if (!own_streams_find(id, &playing)) return -1;
  hands = player;
  memset(&retry, 0, sizeof retry);
  memset(&session, 0, sizeof session);
  noted_plays = 0;
  refusal[0] = 0;
  own_stream_player_follow(NULL);
  return 0;
}

void own_stream_player_follow(struct ui_stream_now *shown) {
  if (!hands) return;
  own_stream_session_read(run, &session);
  if (session.refusal[0]) snprintf(refusal, sizeof refusal, "%s", session.refusal);
  if (session.link == OWN_STREAM_LINK_PLAYING) refusal[0] = 0;
  if (session.video && playing.radio) note_video();
  const enum own_stream_step step = own_stream_retry_step(&retry, session.link, hands->now_ms());
  if (step == OWN_STREAM_CONNECT) connect_now();
  if (step == OWN_STREAM_DISCONNECT) disconnect_now();
  note_health();
  if (!shown) return;
  memset(shown, 0, sizeof *shown);
  snprintf(shown->id, sizeof shown->id, "%s", playing.id);
  shown->state = retry.silent ? UI_STREAM_SILENT
    : retry.playing ? UI_STREAM_PLAYING : UI_STREAM_CONNECTING;
  if (retry.playing) snprintf(shown->title, sizeof shown->title, "%s", session.title);
  if (retry.silent) {
    snprintf(shown->reason, sizeof shown->reason, "%s",
      own_stream_reason_of(silent_refusal())->text);
  }
}

void own_stream_player_end(void) {
  if (!hands) return;
  own_stream_session_close();
  if (run) hands->stop();
  run = 0;
  hands = NULL;
}

static void connect_now(void) {
  struct own_stream fresh;
  if (own_streams_find(playing.id, &fresh)) playing = fresh;
  char url[URL_BYTES];
  run = own_stream_session_open(playing.address, playing.radio);
  snprintf(url, sizeof url, OWN_STREAM_URL, run);
  if (hands->start(url)) own_stream_session_fail();
}

static void disconnect_now(void) {
  own_stream_session_close();
  hands->stop();
  run = 0;
}

static void note_video(void) {
  own_streams_note_plays(playing.id, OWN_STREAM_TV, hands->now());
  playing.radio = 0;
  hands->list_changed();
  disconnect_now();
  memset(&session, 0, sizeof session);
  memset(&retry, 0, sizeof retry);
  retry.next_ms = hands->now_ms() + START_AS_TV_MS;
}

static const char *silent_refusal(void) {
  if (refusal[0]) return refusal;
  return retry.has_played ? "stopped" : "timeout";
}

static void note_health(void) {
  if (retry.playing && !noted_plays) {
    own_streams_note_plays(playing.id, OWN_STREAM_KIND_UNKNOWN, hands->now());
    noted_plays = 1;
  }
  if (retry.silent && noted_plays >= 0) {
    own_streams_note_silent(playing.id, silent_refusal(), "", hands->now());
    noted_plays = -1;
  }
  if (retry.playing && noted_plays < 0) noted_plays = 0;
}

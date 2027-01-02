#ifndef FREETVBOX_VOICE_INTENT_H
#define FREETVBOX_VOICE_INTENT_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"
#include "voice_store.h"

#define VOICE_INTENT_TEXT 160
#define VOICE_CHANNEL_NAMES 3
#define VOICE_SCORE_EXACT 100
#define VOICE_SCORE_PREFIX 90
#define VOICE_SCORE_ACT 85
#define VOICE_SCORE_CONFIRM 70
#define VOICE_SCORE_SEARCH 60
#define VOICE_SCORE_LEAD 10

struct voice_channel {
  int number;
  const char *name;
};

struct voice_programme {
  const char *title;
  int channel_number;
  int64_t start;
  int64_t stop;
  uint32_t event_id;
};

struct voice_catalogue {
  const struct voice_channel *channels;
  int channel_count;
  const struct voice_programme *programmes;
  int programme_count;
  const char *const *recordings;
  int recording_count;
  int64_t now;
  const char *const *other_titles;
  int other_title_count;
};

enum voice_intent_kind {
  VOICE_INTENT_NOTHING,
  VOICE_INTENT_TUNE,
  VOICE_INTENT_RECORD,
  VOICE_INTENT_SEARCH,
  VOICE_INTENT_OPEN,
  VOICE_INTENT_WHATS_ON,
  VOICE_INTENT_SUBTITLES_ON,
  VOICE_INTENT_SUBTITLES_OFF,
  VOICE_INTENT_VOLUME_UP,
  VOICE_INTENT_VOLUME_DOWN,
  VOICE_INTENT_MUTE,
  VOICE_INTENT_PAUSE,
  VOICE_INTENT_PLAY,
  VOICE_INTENT_STOP,
  VOICE_INTENT_BACK,
  VOICE_INTENT_LIVE,
  VOICE_INTENT_CHANNEL_UP,
  VOICE_INTENT_CHANNEL_DOWN,
  VOICE_INTENT_RECORD_THIS,
  VOICE_INTENT_UNCLEAR,
  VOICE_INTENT_SLEEP,
  VOICE_INTENT_REMIND,
  VOICE_INTENT_SUGGEST,
  VOICE_INTENT_NO_CHANNEL,
  VOICE_INTENT_FAVOURITES_ONLY,
  VOICE_INTENT_ALL_CHANNELS,
  VOICE_INTENT_UNMUTE,
};

#define VOICE_SLEEP_CHOOSE -1

struct voice_intent {
  enum voice_intent_kind kind;
  int channel_number;
  int programme;
  enum ui_place place;
  int score;
  int minutes;
  int open_best;
  char query[VOICE_INTENT_TEXT];
};

enum voice_match_source {
  VOICE_MATCH_GUIDE,
  VOICE_MATCH_RECORDING,
  VOICE_MATCH_OTHER,
};

struct voice_match {
  enum voice_match_source source;
  int index;
  int score;
};

struct voice_letters {
  const char *spaced;
  const char *key;
  const char *compact;
  const unsigned char *part_lengths;
  const char *const *part_sounds;
  int parts;
  int key_length;
  int compact_length;
};

void voice_intent_match(const char *heard, const struct voice_catalogue *catalogue,
  struct voice_intent *out);
int voice_intent_search(const char *query, const struct voice_catalogue *catalogue,
  struct voice_match *matches, int limit);
void voice_intent_normalise(const char *text, char *out, size_t size);
int voice_intent_score(const char *query, const char *name);
void voice_intent_title_key(const char *title, char *out, size_t size);
const char *voice_intent_place_phrase(int index, enum ui_place *place);
void voice_intent_page_words(const char *wanted, char *out, size_t size);
void voice_intent_wanted(const char *heard, char *out, size_t size);
void voice_intent_wanted_aloud(const char *heard, char *out, size_t size);
void voice_intent_aloud(const char *text, char *out, size_t size);
int voice_intent_channel_names(const char *name, char names[][VOICE_INTENT_TEXT]);
int voice_intent_number(const char *text, int *value);
int voice_intent_sleep(const char *text, int *minutes);
int voice_letters_prepare(const char *key, struct voice_store *store, struct voice_letters *out);
int voice_letters_score(const struct voice_letters *query, const struct voice_letters *name);

#endif

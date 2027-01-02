#ifndef FREETVBOX_VOICE_CATALOGUE_H
#define FREETVBOX_VOICE_CATALOGUE_H

#include <stdint.h>
#include "ui.h"
#include "voice_intent.h"
#include "voice_sounds.h"
#include "voice_store.h"

enum voice_kind {
  VOICE_KIND_ACTION,
  VOICE_KIND_PAGE,
  VOICE_KIND_SETTING,
  VOICE_KIND_CHANNEL,
  VOICE_KIND_PROGRAMME,
  VOICE_KIND_RECORDING,
  VOICE_KIND_SCHEDULED,
  VOICE_KIND_GAME_FILE,
};

enum voice_action {
  VOICE_ACTION_NONE,
  VOICE_ACTION_VOLUME_UP,
  VOICE_ACTION_VOLUME_DOWN,
  VOICE_ACTION_MUTE,
  VOICE_ACTION_PAUSE,
  VOICE_ACTION_PLAY,
  VOICE_ACTION_STOP,
  VOICE_ACTION_BACK,
  VOICE_ACTION_LIVE,
  VOICE_ACTION_CHANNEL_UP,
  VOICE_ACTION_CHANNEL_DOWN,
  VOICE_ACTION_SUBTITLES_ON,
  VOICE_ACTION_SUBTITLES_OFF,
  VOICE_ACTION_FAVOURITES_ONLY,
  VOICE_ACTION_ALL_CHANNELS,
  VOICE_ACTION_WHATS_ON,
  VOICE_ACTION_RECORD,
  VOICE_ACTION_SLEEP,
  VOICE_ACTION_STANDBY,
  VOICE_ACTION_COUNT,
};

enum voice_undo {
  VOICE_UNDO_MISSING,
  VOICE_UNDO_ASKS_FIRST,
  VOICE_UNDO_NO_PANEL,
  VOICE_UNDO_OTHER_WAY,
  VOICE_UNDO_VALUE_BEFORE,
  VOICE_UNDO_CHANNEL_BEFORE,
  VOICE_UNDO_PICTURE_AGAIN,
  VOICE_UNDO_LEAVE_GAME,
};

enum voice_entry_flag {
  VOICE_ENTRY_KEEPS_PICTURE = 1,
  VOICE_ENTRY_BLOCKED = 2,
  VOICE_ENTRY_NOT_BESIDE_A_PICTURE = 4,
};

struct voice_name {
  int entry;
  int channel_number;
  int unmute;
  struct voice_letters letters;
  struct voice_sounds sounds;
};

struct voice_entry {
  enum voice_kind kind;
  uint32_t key;
  const char *title;
  const char *path;
  const char *channel;
  enum voice_undo undo;
  unsigned flags;
  enum voice_action action;
  enum ui_place place;
  int channel_number;
  int64_t last_start;
  int64_t last_stop;
};

struct voice_word {
  const char *text;
  float weight;
  int first;
  int count;
};

struct voice_title {
  enum voice_kind kind;
  const char *text;
  int64_t last_start;
  int64_t last_stop;
};

struct voice_station {
  int number;
  const char *name;
  int radio;
  int own_stream;
  int blocked;
};

struct voice_catalogue_sources {
  const struct voice_station *stations;
  int station_count;
  const struct voice_programme *programmes;
  int programme_count;
  const char *const *recordings;
  int recording_count;
  const char *const *scheduled;
  int scheduled_count;
  const char *const *game_files;
  int game_file_count;
};

struct voice_names {
  struct voice_store store;
  struct voice_sounds_costs costs;
  struct voice_station *stations;
  int station_count;
  struct voice_title *titles;
  int title_count;
  struct voice_entry *entries;
  int entry_count;
  int entry_room;
  struct voice_name *names;
  int name_count;
  int name_room;
  struct voice_word *words;
  int word_count;
  int *word_entries;
  float unknown_word_weight;
  int failed;
};

struct voice_names *voice_names_new(void);
struct voice_names *voice_names_collect(const struct voice_catalogue_sources *sources);
int voice_names_prepare(struct voice_names *names);
int voice_names_count_words(struct voice_names *names);
void voice_names_free(struct voice_names *names);
struct voice_entry *voice_names_add(struct voice_names *names, enum voice_kind kind,
  const char *title, const char *path);
struct voice_name *voice_names_say(struct voice_names *names, const char *text);
uint64_t voice_sources_mark(const struct voice_catalogue_sources *sources);
uint32_t voice_entry_key(enum voice_kind kind, const char *title, const char *path);

#endif

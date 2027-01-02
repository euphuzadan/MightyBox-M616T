#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "voice_catalogue.h"

#define ACTION_PHRASES 24
#define FIRST_ROOM 512
#define HASH_START 2166136261u
#define HASH_STEP 16777619u
#define MARK_START 14695981039346656037ull
#define MARK_STEP 1099511628211ull
#define ALONE_NUMBER_MOST 10
#define SPARE_SLOTS 2
#define PATH_MARK "\xe2\x80\xba "
#define SETTINGS_PATH "Settings"
#define GAMES_PATH "Games"

struct action_row {
  enum voice_action action;
  const char *title;
  enum voice_undo undo;
  unsigned flags;
  const char *phrases[ACTION_PHRASES];
};

struct page_phrase {
  const char *phrase;
  enum ui_place place;
};

struct spoken_word {
  const char *text;
  int length;
  int entry;
};

struct slots {
  int *taken;
  unsigned mask;
};

static const struct action_row actions[] = {
  {VOICE_ACTION_VOLUME_UP, "Volume up", VOICE_UNDO_OTHER_WAY, VOICE_ENTRY_KEEPS_PICTURE, {
    "volume up", "turn it up", "turn up the volume", "turn the volume up", "louder", "turn up",
    "volume louder", "turn the sound up", "turn up the sound", "sound up", "turn the tv up",
    "make it louder", "increase the volume", "raise the volume", "volume higher",
  }},
  {VOICE_ACTION_VOLUME_DOWN, "Volume down", VOICE_UNDO_OTHER_WAY, VOICE_ENTRY_KEEPS_PICTURE, {
    "volume down", "turn it down", "turn down the volume", "turn the volume down", "quieter",
    "softer", "turn down", "volume quieter", "turn the sound down", "turn down the sound",
    "sound down", "turn the tv down", "make it quieter", "lower the volume", "reduce the volume",
    "volume lower",
  }},
  {VOICE_ACTION_MUTE, "Mute", VOICE_UNDO_OTHER_WAY, VOICE_ENTRY_KEEPS_PICTURE, {
    "mute", "volume off", "mute the sound", "sound off", "turn the sound off",
    "turn off the sound", "mute the tv", "put it on mute",
  }},
  {VOICE_ACTION_PAUSE, "Pause", VOICE_UNDO_OTHER_WAY, VOICE_ENTRY_KEEPS_PICTURE, {
    "pause", "pause it", "pause this", "pause tv", "hold on",
  }},
  {VOICE_ACTION_PLAY, "Play", VOICE_UNDO_OTHER_WAY, VOICE_ENTRY_KEEPS_PICTURE, {
    "play", "play it", "resume", "keep playing", "continue", "unpause", "play again",
  }},
  {VOICE_ACTION_STOP, "Stop", VOICE_UNDO_ASKS_FIRST, 0, {
    "stop", "stop it", "stop watching", "stop playing", "stop tv", "stop this",
  }},
  {VOICE_ACTION_BACK, "Go back", VOICE_UNDO_NO_PANEL, VOICE_ENTRY_KEEPS_PICTURE, {
    "go back", "back",
  }},
  {VOICE_ACTION_LIVE, "Go to live", VOICE_UNDO_NO_PANEL, VOICE_ENTRY_KEEPS_PICTURE, {
    "go to live", "live", "go live", "goto live", "jump to live", "skip to live", "back to live",
    "go back to live", "return to live",
  }},
  {VOICE_ACTION_CHANNEL_UP, "Channel up", VOICE_UNDO_CHANNEL_BEFORE, 0, {
    "channel up", "next channel", "up a channel", "channel plus",
  }},
  {VOICE_ACTION_CHANNEL_DOWN, "Channel down", VOICE_UNDO_CHANNEL_BEFORE, 0, {
    "channel down", "previous channel", "down a channel", "last channel", "channel minus",
  }},
  {VOICE_ACTION_SUBTITLES_ON, "Subtitles on", VOICE_UNDO_VALUE_BEFORE, VOICE_ENTRY_KEEPS_PICTURE, {
    "subtitles on", "turn subtitles on", "turn on subtitles", "captions on", "turn captions on",
    "turn on captions",
  }},
  {VOICE_ACTION_SUBTITLES_OFF, "Subtitles off", VOICE_UNDO_VALUE_BEFORE,
    VOICE_ENTRY_KEEPS_PICTURE, {
    "subtitles off", "turn subtitles off", "turn off subtitles", "captions off",
    "turn captions off", "turn off captions",
  }},
  {VOICE_ACTION_FAVOURITES_ONLY, "Favourites only", VOICE_UNDO_VALUE_BEFORE, 0, {
    "favourites only", "show favourites", "show my favourites", "show favourite channels",
    "show my favourite channels", "show only favourites", "show favourites only",
    "show just favourites", "only favourites", "just favourites",
  }},
  {VOICE_ACTION_ALL_CHANNELS, "All channels", VOICE_UNDO_VALUE_BEFORE, 0, {
    "all channels", "show all channels", "show all the channels", "show every channel",
    "every channel",
  }},
  {VOICE_ACTION_WHATS_ON, "What's on", VOICE_UNDO_NO_PANEL, VOICE_ENTRY_KEEPS_PICTURE, {
    "whats on", "what is on", "whats playing", "whats on here", "whats on this channel",
    "whats on now", "what is on now", "whats on at the moment",
  }},
  {VOICE_ACTION_RECORD, "Record", VOICE_UNDO_ASKS_FIRST, 0, {
    "record", "record this", "record it", "record this show", "record this programme",
    "record now",
  }},
  {VOICE_ACTION_SLEEP, "Sleep timer", VOICE_UNDO_ASKS_FIRST, 0, {
    "sleep timer", "set the sleep timer", "go to sleep", "sleep in an hour", "sleep in 2 hours",
    "cancel the sleep timer",
  }},
  {VOICE_ACTION_STANDBY, "Standby", VOICE_UNDO_ASKS_FIRST, 0, {
    "standby", "go to standby", "turn off the box", "switch off the box",
  }},
};
static const char *const unmute_phrases[] = {
  "unmute", "unmute the tv", "unmute the sound", "turn the sound on", "turn the sound back on",
  "sound on", "volume on",
};
static const struct page_phrase more_page_phrases[] = {
  {"whats on tonight", UI_PLACE_GUIDE_TONIGHT}, {"what is on tonight", UI_PLACE_GUIDE_TONIGHT},
};

static int collect_titles(struct voice_names *names, enum voice_kind kind,
  const struct voice_programme *programmes, const char *const *titles, int count);
static int copy_stations(struct voice_names *names, const struct voice_catalogue_sources *sources);
static void add_actions(struct voice_names *names);
static void say_sleep_choices(struct voice_names *names);
static void add_places(struct voice_names *names);
static enum voice_undo undo_of_place(enum ui_place place, const char *path);
static void add_rows_with_no_place(struct voice_names *names);
static int place_with_name(const char *title, const char *path);
static void say_phrases(struct voice_names *names, const int *entry_of_place);
static void say_titles(struct voice_names *names, int first);
static int say_if_free(struct voice_names *names, int entry, const char *text);
static void add_stations(struct voice_names *names);
static int station_entry(const struct voice_names *names, const char *channel);
static void say_station(struct voice_names *names, int entry, const struct voice_station *station);
static void add_titles(struct voice_names *names);
static void say_play(struct voice_names *names, const char *game);
static struct voice_name *say_for(struct voice_names *names, int entry, const char *text);
static int prepare_name(struct voice_names *names, struct voice_name *name, const char *text);
static int split_words(const struct voice_names *names, struct spoken_word *into);
static int by_word(const void *left, const void *right);
static int same_word(const struct spoken_word *a, const struct spoken_word *b);
static int slots_start(struct slots *slots, int count);
static uint32_t hash_more(uint32_t hash, const char *text);
static uint64_t mark_titles(uint64_t mark, const char *const *titles, int count);
static uint64_t mark_more(uint64_t mark, const void *bytes, size_t size);
static void *room_for_one(struct voice_names *names, void *array, int count, int *room,
  size_t size);

struct voice_names *voice_names_new(void) {
  return calloc(1, sizeof (struct voice_names));
}

struct voice_names *voice_names_collect(const struct voice_catalogue_sources *sources) {
  struct voice_names *names = voice_names_new();
  if (!names) return NULL;
  const int most = sources->programme_count + sources->recording_count +
    sources->scheduled_count + sources->game_file_count;
  names->titles = calloc((size_t)most + 1, sizeof *names->titles);
  const int failed = !names->titles || copy_stations(names, sources) ||
    collect_titles(names, VOICE_KIND_PROGRAMME, sources->programmes, NULL,
      sources->programme_count) ||
    collect_titles(names, VOICE_KIND_RECORDING, NULL, sources->recordings,
      sources->recording_count) ||
    collect_titles(names, VOICE_KIND_SCHEDULED, NULL, sources->scheduled,
      sources->scheduled_count) ||
    collect_titles(names, VOICE_KIND_GAME_FILE, NULL, sources->game_files,
      sources->game_file_count);
  if (!failed && !names->store.full) return names;
  voice_names_free(names);
  return NULL;
}

int voice_names_prepare(struct voice_names *names) {
  add_actions(names);
  add_places(names);
  add_stations(names);
  add_titles(names);
  return voice_names_count_words(names);
}

int voice_names_count_words(struct voice_names *names) {
  voice_sounds_costs(&names->costs);
  const int spoken_count = split_words(names, NULL);
  struct spoken_word *spoken = calloc((size_t)spoken_count + 1, sizeof *spoken);
  names->words = calloc((size_t)spoken_count + 1, sizeof *names->words);
  names->word_entries = calloc((size_t)spoken_count + 1, sizeof *names->word_entries);
  if (!spoken || !names->words || !names->word_entries) names->failed = 1;
  if (names->failed || names->store.full) {
    free(spoken);
    return -1;
  }
  split_words(names, spoken);
  qsort(spoken, (size_t)spoken_count, sizeof *spoken, by_word);
  int used = 0;
  for (int i = 0; i < spoken_count; i++) {
    const int repeated = i && same_word(&spoken[i], &spoken[i - 1]);
    if (repeated && spoken[i].entry == spoken[i - 1].entry) continue;
    if (!repeated) {
      char text[VOICE_INTENT_TEXT];
      snprintf(text, sizeof text, "%.*s", spoken[i].length, spoken[i].text);
      names->words[names->word_count++] = (struct voice_word){
        .text = voice_store_text(&names->store, text), .first = used};
    }
    names->words[names->word_count - 1].count++;
    names->word_entries[used++] = spoken[i].entry;
  }
  free(spoken);
  for (int i = 0; i < names->word_count; i++) {
    struct voice_word *word = &names->words[i];
    word->weight = logf(1 + (float)names->entry_count / (float)word->count);
  }
  names->unknown_word_weight = logf(1 + (float)names->entry_count);
  return names->store.full ? -1 : 0;
}

void voice_names_free(struct voice_names *names) {
  if (!names) return;
  free(names->stations);
  free(names->titles);
  free(names->entries);
  free(names->names);
  free(names->words);
  free(names->word_entries);
  voice_store_free(&names->store);
  free(names);
}

struct voice_entry *voice_names_add(struct voice_names *names, enum voice_kind kind,
  const char *title, const char *path) {
  struct voice_entry *entries = room_for_one(names, names->entries, names->entry_count,
    &names->entry_room, sizeof *entries);
  if (!entries) return NULL;
  names->entries = entries;
  struct voice_entry *entry = &entries[names->entry_count++];
  *entry = (struct voice_entry){.kind = kind, .key = voice_entry_key(kind, title, path),
    .title = voice_store_text(&names->store, title), .path = voice_store_text(&names->store, path),
    .channel = "", .undo = VOICE_UNDO_ASKS_FIRST};
  return entry;
}

struct voice_name *voice_names_say(struct voice_names *names, const char *text) {
  return say_for(names, names->entry_count - 1, text);
}

uint64_t voice_sources_mark(const struct voice_catalogue_sources *sources) {
  uint64_t mark = MARK_START;
  const int counts[] = {sources->station_count, sources->programme_count,
    sources->recording_count, sources->scheduled_count, sources->game_file_count};
  mark = mark_more(mark, counts, sizeof counts);
  for (int i = 0; i < sources->station_count; i++) {
    const struct voice_station *station = &sources->stations[i];
    const int facts[] = {station->number, station->radio, station->own_stream, station->blocked};
    mark = mark_more(mark, station->name, strlen(station->name) + 1);
    mark = mark_more(mark, facts, sizeof facts);
  }
  for (int i = 0; i < sources->programme_count; i++) {
    const struct voice_programme *programme = &sources->programmes[i];
    mark = mark_more(mark, programme->title, strlen(programme->title) + 1);
    mark = mark_more(mark, &programme->start, sizeof programme->start);
    mark = mark_more(mark, &programme->stop, sizeof programme->stop);
  }
  mark = mark_titles(mark, sources->recordings, sources->recording_count);
  mark = mark_titles(mark, sources->scheduled, sources->scheduled_count);
  return mark_titles(mark, sources->game_files, sources->game_file_count);
}

uint32_t voice_entry_key(enum voice_kind kind, const char *title, const char *path) {
  const char first[] = {(char)('a' + kind), 0};
  return hash_more(hash_more(hash_more(hash_more(HASH_START, first), path), "|"), title);
}

static int collect_titles(struct voice_names *names, enum voice_kind kind,
  const struct voice_programme *programmes, const char *const *titles, int count) {
  struct slots slots;
  if (slots_start(&slots, count)) return -1;
  for (int i = 0; i < count; i++) {
    const char *text = programmes ? programmes[i].title : titles[i];
    unsigned at = hash_more(HASH_START, text) & slots.mask;
    while (slots.taken[at] && strcmp(names->titles[slots.taken[at] - 1].text, text)) {
      at = (at + 1) & slots.mask;
    }
    if (!slots.taken[at]) {
      names->titles[names->title_count++] = (struct voice_title){.kind = kind,
        .text = voice_store_text(&names->store, text)};
      slots.taken[at] = names->title_count;
    }
    if (names->store.full) break;
    if (!programmes) continue;
    struct voice_title *title = &names->titles[slots.taken[at] - 1];
    if (programmes[i].start > title->last_start) title->last_start = programmes[i].start;
    if (programmes[i].stop > title->last_stop) title->last_stop = programmes[i].stop;
  }
  free(slots.taken);
  return names->store.full ? -1 : 0;
}

static int copy_stations(struct voice_names *names,
  const struct voice_catalogue_sources *sources) {
  names->stations = calloc((size_t)sources->station_count + 1, sizeof *names->stations);
  if (!names->stations) return -1;
  for (int i = 0; i < sources->station_count; i++) {
    names->stations[i] = sources->stations[i];
    names->stations[i].name = voice_store_text(&names->store, sources->stations[i].name);
  }
  names->station_count = sources->station_count;
  return 0;
}

static void add_actions(struct voice_names *names) {
  for (size_t i = 0; i < sizeof actions / sizeof *actions; i++) {
    const struct action_row *row = &actions[i];
    struct voice_entry *entry = voice_names_add(names, VOICE_KIND_ACTION, row->title, "");
    if (!entry) return;
    entry->action = row->action;
    entry->undo = row->undo;
    entry->flags = row->flags;
    for (int p = 0; p < ACTION_PHRASES && row->phrases[p]; p++) {
      voice_names_say(names, row->phrases[p]);
    }
    if (row->action == VOICE_ACTION_SLEEP) say_sleep_choices(names);
    if (row->action != VOICE_ACTION_MUTE) continue;
    for (size_t p = 0; p < sizeof unmute_phrases / sizeof *unmute_phrases; p++) {
      struct voice_name *name = voice_names_say(names, unmute_phrases[p]);
      if (name) name->unmute = 1;
    }
  }
}

static void say_sleep_choices(struct voice_names *names) {
  for (int choice = 1; choice < UI_SLEEP_CHOICE_COUNT; choice++) {
    char said[VOICE_INTENT_TEXT];
    snprintf(said, sizeof said, "sleep in %d minutes", choice * UI_SLEEP_STEP_MINUTES);
    voice_names_say(names, said);
  }
}

static void add_places(struct voice_names *names) {
  int entry_of_place[UI_PLACE_COUNT];
  const int first = names->entry_count;
  for (int place = UI_PLACE_NONE; place < UI_PLACE_COUNT; place++) {
    const char *title;
    const char *path;
    ui_place_name((enum ui_place)place, &title, &path);
    entry_of_place[place] = -1;
    if (!title[0]) continue;
    const int setting = place == UI_PLACE_SETTINGS ||
      !strncmp(path, SETTINGS_PATH, strlen(SETTINGS_PATH));
    struct voice_entry *entry = voice_names_add(names,
      setting ? VOICE_KIND_SETTING : VOICE_KIND_PAGE, title, path);
    if (!entry) return;
    entry->place = (enum ui_place)place;
    entry->undo = undo_of_place((enum ui_place)place, path);
    entry_of_place[place] = names->entry_count - 1;
  }
  add_rows_with_no_place(names);
  say_phrases(names, entry_of_place);
  say_titles(names, first);
}

static enum voice_undo undo_of_place(enum ui_place place, const char *path) {
  if (!strcmp(path, GAMES_PATH)) return VOICE_UNDO_LEAVE_GAME;
  if (place == UI_PLACE_SCREENSAVER_PREVIEW) return VOICE_UNDO_NO_PANEL;
  return place == UI_PLACE_KIDS ? VOICE_UNDO_ASKS_FIRST : VOICE_UNDO_PICTURE_AGAIN;
}

static void add_rows_with_no_place(struct voice_names *names) {
  struct ui_settings_row_name row;
  for (int i = 0; ui_settings_row_name(i, &row); i++) {
    if (!place_with_name(row.title, row.path)) {
      voice_names_add(names, VOICE_KIND_SETTING, row.title, row.path);
    }
  }
}

static int place_with_name(const char *title, const char *path) {
  for (int place = UI_PLACE_NONE + 1; place < UI_PLACE_COUNT; place++) {
    const char *place_title;
    const char *place_path;
    ui_place_name((enum ui_place)place, &place_title, &place_path);
    if (!strcmp(title, place_title) && !strcmp(path, place_path)) return 1;
  }
  return 0;
}

static void say_phrases(struct voice_names *names, const int *entry_of_place) {
  enum ui_place place;
  const char *phrase;
  for (int i = 0; (phrase = voice_intent_place_phrase(i, &place)); i++) {
    const int entry = entry_of_place[place];
    if (entry >= 0) say_if_free(names, entry, phrase);
  }
  for (size_t i = 0; i < sizeof more_page_phrases / sizeof *more_page_phrases; i++) {
    const int entry = entry_of_place[more_page_phrases[i].place];
    if (entry >= 0) say_if_free(names, entry, more_page_phrases[i].phrase);
  }
}

static void say_titles(struct voice_names *names, int first) {
  for (int i = first; i < names->entry_count; i++) {
    const struct voice_entry *entry = &names->entries[i];
    if (say_if_free(names, i, entry->title)) continue;
    const char *page = entry->path;
    for (const char *next = strstr(page, PATH_MARK); next; next = strstr(page, PATH_MARK)) {
      page = next + strlen(PATH_MARK);
    }
    char longer[VOICE_INTENT_TEXT];
    snprintf(longer, sizeof longer, "%s %s", page, entry->title);
    say_if_free(names, i, longer);
  }
}

static int say_if_free(struct voice_names *names, int entry, const char *text) {
  char wanted[VOICE_INTENT_TEXT];
  voice_intent_title_key(text, wanted, sizeof wanted);
  for (int i = 0; i < names->name_count; i++) {
    if (!strcmp(names->names[i].letters.key, wanted)) return names->names[i].entry == entry;
  }
  say_for(names, entry, text);
  return 1;
}

static void add_stations(struct voice_names *names) {
  for (int i = 0; i < names->station_count; i++) {
    const struct voice_station *station = &names->stations[i];
    char said[VOICE_CHANNEL_NAMES][VOICE_INTENT_TEXT];
    const char *channel = voice_intent_channel_names(station->name, said) ? said[0] : "";
    const int known = station_entry(names, channel);
    if (known >= 0) {
      if (station->blocked) names->entries[known].flags |= VOICE_ENTRY_BLOCKED;
      say_station(names, known, station);
      continue;
    }
    struct voice_entry *entry = voice_names_add(names, VOICE_KIND_CHANNEL, station->name, "");
    if (!entry) return;
    entry->channel = voice_store_text(&names->store, channel);
    entry->channel_number = station->number;
    entry->undo = VOICE_UNDO_CHANNEL_BEFORE;
    if (station->blocked) entry->flags |= VOICE_ENTRY_BLOCKED;
    if (station->radio || station->own_stream) entry->flags |= VOICE_ENTRY_NOT_BESIDE_A_PICTURE;
    say_station(names, names->entry_count - 1, station);
  }
}

static int station_entry(const struct voice_names *names, const char *channel) {
  for (int i = 0; channel[0] && i < names->entry_count; i++) {
    if (!strcmp(names->entries[i].channel, channel)) return i;
  }
  return -1;
}

static void say_station(struct voice_names *names, int entry, const struct voice_station *station) {
  char said[VOICE_CHANNEL_NAMES + 2][VOICE_INTENT_TEXT];
  snprintf(said[0], sizeof said[0], "channel %d", station->number);
  snprintf(said[1], sizeof said[1], "%d", station->number);
  const int aliases = voice_intent_channel_names(station->name, said + 2);
  for (int i = 0; i < aliases + 2; i++) {
    if (i == 1 && station->number > ALONE_NUMBER_MOST) continue;
    struct voice_name *name = say_for(names, entry, said[i]);
    if (name) name->channel_number = i < 2 ? station->number : names->entries[entry].channel_number;
    if (i < 2) continue;
    char watch[VOICE_INTENT_TEXT + sizeof "watch "];
    snprintf(watch, sizeof watch, "watch %s", said[i]);
    name = say_for(names, entry, watch);
    if (name) name->channel_number = names->entries[entry].channel_number;
  }
}

static void add_titles(struct voice_names *names) {
  struct slots slots;
  if (slots_start(&slots, names->title_count)) {
    names->failed = 1;
    return;
  }
  for (int i = 0; i < names->title_count && !names->failed; i++) {
    const struct voice_title *title = &names->titles[i];
    char key[VOICE_INTENT_TEXT];
    voice_intent_title_key(title->text, key, sizeof key);
    if (!key[0]) continue;
    unsigned at = voice_entry_key(title->kind, key, "") & slots.mask;
    for (; slots.taken[at]; at = (at + 1) & slots.mask) {
      const struct voice_name *name = &names->names[slots.taken[at] - 1];
      if (names->entries[name->entry].kind == title->kind && !strcmp(name->letters.key, key)) break;
    }
    if (!slots.taken[at]) {
      voice_names_add(names, title->kind, title->text, "");
      voice_names_say(names, title->text);
      slots.taken[at] = names->name_count;
      if (title->kind == VOICE_KIND_GAME_FILE) say_play(names, title->text);
    }
    if (names->failed) break;
    struct voice_entry *entry = &names->entries[names->names[slots.taken[at] - 1].entry];
    if (title->last_start > entry->last_start) entry->last_start = title->last_start;
    if (title->last_stop > entry->last_stop) entry->last_stop = title->last_stop;
  }
  free(slots.taken);
}

static void say_play(struct voice_names *names, const char *game) {
  if (names->failed) return;
  char said[VOICE_INTENT_TEXT];
  snprintf(said, sizeof said, "play %s", game);
  voice_names_say(names, said);
  names->entries[names->entry_count - 1].undo = VOICE_UNDO_LEAVE_GAME;
}

static struct voice_name *say_for(struct voice_names *names, int entry, const char *text) {
  struct voice_name *all = room_for_one(names, names->names, names->name_count,
    &names->name_room, sizeof *all);
  if (!all) return NULL;
  names->names = all;
  struct voice_name *name = &all[names->name_count];
  *name = (struct voice_name){.entry = entry};
  if (prepare_name(names, name, text)) {
    names->failed = 1;
    return NULL;
  }
  names->name_count++;
  return name;
}

static int prepare_name(struct voice_names *names, struct voice_name *name, const char *text) {
  char said[VOICE_INTENT_TEXT];
  char sounds[VOICE_SOUNDS_ROOM];
  voice_intent_title_key(text, said, sizeof said);
  if (voice_letters_prepare(said, &names->store, &name->letters)) return -1;
  voice_intent_aloud(text, said, sizeof said);
  voice_sounds_spell(said, sounds, sizeof sounds);
  name->sounds = (struct voice_sounds){voice_store_text(&names->store, sounds),
    (int)strlen(sounds)};
  return names->store.full ? -1 : 0;
}

static int split_words(const struct voice_names *names, struct spoken_word *into) {
  int count = 0;
  for (int i = 0; i < names->name_count; i++) {
    for (const char *at = names->names[i].letters.key; *at;) {
      const int length = (int)strcspn(at, " ");
      if (into) into[count] = (struct spoken_word){at, length, names->names[i].entry};
      count++;
      at += length + (at[length] == ' ');
    }
  }
  return count;
}

static int by_word(const void *left, const void *right) {
  const struct spoken_word *a = left;
  const struct spoken_word *b = right;
  const int shorter = a->length < b->length ? a->length : b->length;
  const int order = strncmp(a->text, b->text, (size_t)shorter);
  if (order) return order;
  return a->length != b->length ? a->length - b->length : a->entry - b->entry;
}

static int same_word(const struct spoken_word *a, const struct spoken_word *b) {
  return a->length == b->length && !strncmp(a->text, b->text, (size_t)a->length);
}

static int slots_start(struct slots *slots, int count) {
  unsigned size = 1;
  while (size < (unsigned)count * SPARE_SLOTS + SPARE_SLOTS) size <<= 1;
  slots->mask = size - 1;
  slots->taken = calloc(size, sizeof *slots->taken);
  return slots->taken ? 0 : -1;
}

static uint32_t hash_more(uint32_t hash, const char *text) {
  for (const unsigned char *at = (const unsigned char *)text; *at; at++) {
    hash = (hash ^ *at) * HASH_STEP;
  }
  return hash;
}

static uint64_t mark_titles(uint64_t mark, const char *const *titles, int count) {
  for (int i = 0; i < count; i++) mark = mark_more(mark, titles[i], strlen(titles[i]) + 1);
  return mark;
}

static uint64_t mark_more(uint64_t mark, const void *bytes, size_t size) {
  const unsigned char *at = bytes;
  for (size_t i = 0; i < size; i++) mark = (mark ^ at[i]) * MARK_STEP;
  return mark;
}

static void *room_for_one(struct voice_names *names, void *array, int count, int *room,
  size_t size) {
  if (count < *room) return array;
  const int wanted = *room ? *room * 2 : FIRST_ROOM;
  void *grown = realloc(array, (size_t)wanted * size);
  if (grown) *room = wanted;
  else names->failed = 1;
  return grown;
}

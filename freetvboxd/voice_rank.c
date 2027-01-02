#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "voice_rank.h"

#define SOUND_PENALTY 5
#define WORDS_LEAST 60.0f
#define WORDS_SPAN 25.0f
#define WORD_START_SHARE 0.8f
#define WORD_START_SHORTEST 4
#define QUERY_WORDS 24
#define TITLES (1u << VOICE_KIND_PROGRAMME | 1u << VOICE_KIND_RECORDING | \
  1u << VOICE_KIND_SCHEDULED | 1u << VOICE_KIND_GAME_FILE)
#define CHANNELS (1u << VOICE_KIND_CHANNEL)
#define PAGES (1u << VOICE_KIND_PAGE | 1u << VOICE_KIND_SETTING)
#define GAMES (1u << 31)
#define EVERYTHING ~0u
#define PLAY "play "
#define LINE_ROWS 5

struct first_words {
  const char *phrase;
  enum voice_row_does does;
  unsigned kinds;
  int only_lists;
};

struct scored {
  float score;
  int alike;
  float words;
  float word_share;
  int word_turn;
  const struct voice_name *name;
};

struct placed {
  int entry;
  float score;
  int alike;
  int points;
};

struct question {
  const struct voice_names *names;
  const struct voice_situation *situation;
  const struct first_words *first;
  const char *wanted;
  int other_verb;
  struct scored *scored;
  int minutes;
  int minutes_heard;
  int mute_scores[2];
};

static const struct first_words first_words[] = {
  {"record the series", VOICE_ROW_RECORDS_SERIES, TITLES | CHANNELS, 1},
  {"record series", VOICE_ROW_RECORDS_SERIES, TITLES | CHANNELS, 1},
  {"record", VOICE_ROW_RECORDS, TITLES | CHANNELS, 1},
  {"remind me about", VOICE_ROW_REMINDS, TITLES | CHANNELS, 1},
  {"remind me to watch", VOICE_ROW_REMINDS, TITLES | CHANNELS, 1},
  {"remind me when", VOICE_ROW_REMINDS, TITLES | CHANNELS, 1},
  {"remind me of", VOICE_ROW_REMINDS, TITLES | CHANNELS, 1},
  {"remind me", VOICE_ROW_REMINDS, TITLES | CHANNELS, 1},
  {"search for", VOICE_ROW_OPENS, TITLES | CHANNELS, 1},
  {"search", VOICE_ROW_OPENS, TITLES | CHANNELS, 1},
  {"look for", VOICE_ROW_OPENS, TITLES | CHANNELS, 1},
  {"look up", VOICE_ROW_OPENS, TITLES | CHANNELS, 1},
  {"find", VOICE_ROW_OPENS, TITLES | CHANNELS, 1},
  {"watch", VOICE_ROW_OPENS, TITLES | CHANNELS, 0},
  {"put on", VOICE_ROW_OPENS, TITLES | CHANNELS, 0},
  {"switch to", VOICE_ROW_OPENS, TITLES | CHANNELS, 0},
  {"change to", VOICE_ROW_OPENS, TITLES | CHANNELS, 0},
  {"tune to", VOICE_ROW_OPENS, TITLES | CHANNELS, 0},
  {"turn to", VOICE_ROW_OPENS, TITLES | CHANNELS, 0},
  {"play", VOICE_ROW_OPENS, TITLES | CHANNELS | PAGES, 0},
  {"open", VOICE_ROW_OPENS, TITLES | CHANNELS | PAGES, 0},
  {"show me", VOICE_ROW_OPENS, TITLES | CHANNELS | PAGES, 0},
  {"show", VOICE_ROW_OPENS, TITLES | CHANNELS | PAGES, 0},
  {"go to", VOICE_ROW_OPENS, TITLES | CHANNELS | PAGES, 0},
  {"take me to", VOICE_ROW_OPENS, TITLES | CHANNELS | PAGES, 0},
};
static const char *const game_verbs[] = {"play ", "open up ", "open ", "start ", "launch "};
static const char *const small_words[] = {
  "the", "a", "an", "to", "of", "and", "in", "on", "it", "is", "my", "me", "i", "for", "with",
  "this", "that", "at",
};

static void score_texts(struct question *question, const char *heard, const char *wanted);
static void score_names(struct question *question, const char *text, const char *aloud,
  unsigned kinds, struct voice_store *store);
static unsigned kinds_of(const struct voice_entry *entry);
static int is_game(const struct voice_entry *entry);
static int shares_only_play(const char *key, const char *name);
static const char *after_game_verb(const char *text);
static int is_a_name(const struct question *question);
static void score_words(struct question *question, const char *text);
static void score_word(struct question *question, const char *word, float weight, int turn);
static float word_weight(const struct voice_names *names, const char *word);
static int first_word_at_or_after(const struct voice_names *names, const char *text);
static void raise_score(struct scored *scored, float score, const struct voice_name *name);
static const struct first_words *first_words_of(const char *text, const char **rest);
static int is_small_word(const char *word);
static int missing_channel(struct question *question, const char *wanted, int *number);
static int spoken_number(const char *text, int *named_channel, int *number);
static const struct voice_name *name_of_number(const struct voice_names *names, int number);
static void score_sleep(struct question *question, const char *wanted);
static int place_entries(const struct question *question, struct placed *placed);
static int by_score(const void *left, const void *right);
static int by_order(const void *left, const void *right);
static int order_of(const struct placed *a, const struct placed *b, float a_score, float b_score);
static int can_happen(const struct question *question, int entry);
static int has_programme(const struct question *question);
static int refused(const struct question *question, int entry);
static int context_points(const struct voice_entry *entry,
  const struct voice_situation *situation);
static int use_points(uint32_t key, const struct voice_situation *situation);
static void decide(const struct question *question, struct placed *placed, int count,
  struct voice_answer *out);
static int clear_winner(const struct question *question, const struct placed *placed, int count);
static int title_has_words(const struct voice_entry *entry, const char *words);
static void add_rows(const struct question *question, const struct placed *placed,
  struct voice_answer *out);
static void add_row(const struct question *question, const struct placed *placed,
  enum voice_row_does does, struct voice_answer *out);
static enum voice_mute_name mute_name(const struct question *question);
static int sleep_minutes(const struct question *question, const struct voice_name *name);
static int needs_ok(const struct question *question, int index, enum voice_row_does does);

void voice_rank(const char *heard, const struct voice_names *names,
  const struct voice_situation *situation, struct voice_answer *out) {
  memset(out, 0, sizeof *out);
  char wanted[VOICE_INTENT_TEXT];
  voice_intent_wanted(heard, wanted, sizeof wanted);
  if (!wanted[0]) return;
  struct question question = {.names = names, .situation = situation, .wanted = wanted,
    .scored = calloc((size_t)names->entry_count + 1, sizeof (struct scored))};
  struct placed *placed = calloc((size_t)names->entry_count + 1, sizeof *placed);
  if (question.scored && placed) {
    score_texts(&question, heard, wanted);
    score_sleep(&question, wanted);
    if (missing_channel(&question, wanted, &out->channel_number)) out->decision = VOICE_NO_CHANNEL;
    else decide(&question, placed, place_entries(&question, placed), out);
  }
  free(question.scored);
  free(placed);
}

void voice_answer_line(const char *heard, const struct voice_answer *answer, char *out,
  size_t size) {
  static const char *const decisions[] = {"none", "act", "list", "not-now", "no-channel"};
  size_t used = 0;
  snprintf(out, size, "VOICE RANK HEARD=\"%s\" WOULD=%s COPY_US=%d PREPARE_US=%d TEXT_US=%d ROWS=",
    heard, decisions[answer->decision], answer->times.copy_us, answer->times.prepare_us,
    answer->times.text_us);
  for (int i = 0; i < answer->row_count && i < LINE_ROWS; i++) {
    used = strlen(out);
    snprintf(out + used, size - used, "%s%s %d", i ? "; " : "", answer->rows[i].title,
      answer->rows[i].score);
  }
}

static void score_texts(struct question *question, const char *heard, const char *wanted) {
  struct voice_store store = {0};
  char aloud[VOICE_INTENT_TEXT];
  voice_intent_wanted_aloud(heard, aloud, sizeof aloud);
  score_names(question, wanted, aloud, EVERYTHING, &store);
  const char *rest = wanted;
  const char *const game = after_game_verb(wanted);
  if (!is_a_name(question)) {
    char page[VOICE_INTENT_TEXT];
    question->first = first_words_of(wanted, &rest);
    voice_intent_page_words(wanted, page, sizeof page);
    voice_intent_aloud(page, aloud, sizeof aloud);
    question->other_verb = !game && (question->first || strcmp(page, wanted));
    if (strcmp(page, wanted)) score_names(question, page, aloud, PAGES, &store);
  }
  if (question->first) {
    voice_intent_aloud(rest, aloud, sizeof aloud);
    score_names(question, rest, aloud, question->first->kinds, &store);
  }
  if (game) {
    voice_intent_aloud(game, aloud, sizeof aloud);
    score_names(question, game, aloud, GAMES, &store);
  }
  score_words(question, rest);
  voice_store_free(&store);
}

static void score_names(struct question *question, const char *text, const char *aloud,
  unsigned kinds, struct voice_store *store) {
  const struct voice_names *names = question->names;
  char key[VOICE_INTENT_TEXT];
  char spelt[VOICE_SOUNDS_ROOM];
  struct voice_letters letters;
  voice_intent_title_key(text, key, sizeof key);
  if (voice_letters_prepare(key, store, &letters)) return;
  voice_sounds_spell(aloud, spelt, sizeof spelt);
  const struct voice_sounds sounds = {spelt, (int)strlen(spelt)};
  for (int i = 0; i < names->name_count; i++) {
    const struct voice_name *name = &names->names[i];
    const struct voice_entry *entry = &names->entries[name->entry];
    if (!(kinds & kinds_of(entry))) continue;
    if (is_game(entry) && shares_only_play(key, name->letters.key)) continue;
    const int alike = voice_sounds_likeness(&names->costs, &sounds, &name->sounds,
      VOICE_RANK_LISTED + SOUND_PENALTY) - SOUND_PENALTY;
    const int spelled = strcmp(key, name->letters.key)
      ? voice_letters_score(&letters, &name->letters)
      : VOICE_SCORE_EXACT;
    struct scored *scored = &question->scored[name->entry];
    const int nearest = alike > spelled ? alike : spelled;
    if (nearest > scored->alike) scored->alike = nearest;
    raise_score(scored, (float)nearest, name);
    if (names->entries[name->entry].action != VOICE_ACTION_MUTE) continue;
    int *mute_score = &question->mute_scores[name->unmute];
    if (nearest > *mute_score) *mute_score = nearest;
  }
}

static unsigned kinds_of(const struct voice_entry *entry) {
  return 1u << entry->kind | (is_game(entry) ? GAMES : 0);
}

static int is_game(const struct voice_entry *entry) {
  return entry->undo == VOICE_UNDO_LEAVE_GAME;
}

static int shares_only_play(const char *key, const char *name) {
  const size_t length = strlen(PLAY);
  return !strncmp(key, PLAY, length) && !strncmp(name, PLAY, length) && strcmp(key, name);
}

static const char *after_game_verb(const char *text) {
  for (size_t i = 0; i < sizeof game_verbs / sizeof *game_verbs; i++) {
    const size_t length = strlen(game_verbs[i]);
    if (!strncmp(text, game_verbs[i], length)) return text + length;
  }
  return NULL;
}

static int is_a_name(const struct question *question) {
  for (int i = 0; i < question->names->entry_count; i++) {
    if (question->scored[i].score >= VOICE_SCORE_EXACT) return 1;
  }
  return 0;
}

static void score_words(struct question *question, const char *text) {
  char copy[VOICE_INTENT_TEXT];
  const char *words[QUERY_WORDS];
  int count = 0;
  float total = 0;
  snprintf(copy, sizeof copy, "%s", text);
  char *rest = NULL;
  for (char *word = strtok_r(copy, " ", &rest); word && count < QUERY_WORDS;
    word = strtok_r(NULL, " ", &rest)) {
    int known = is_small_word(word);
    for (int i = 0; i < count && !known; i++) known = !strcmp(words[i], word);
    if (known) continue;
    words[count++] = word;
    total += word_weight(question->names, word);
  }
  for (int i = 0; i < count; i++) {
    score_word(question, words[i], word_weight(question->names, words[i]), i + 1);
  }
  for (int i = 0; i < question->names->entry_count; i++) {
    struct scored *scored = &question->scored[i];
    if (!scored->word_turn) continue;
    raise_score(scored, WORDS_LEAST + WORDS_SPAN * (scored->words + scored->word_share) / total,
      NULL);
  }
}

static void score_word(struct question *question, const char *word, float weight, int turn) {
  const struct voice_names *names = question->names;
  const size_t length = strlen(word);
  for (int i = first_word_at_or_after(names, word); i < names->word_count; i++) {
    const struct voice_word *known = &names->words[i];
    if (strncmp(known->text, word, length)) return;
    const int whole = !known->text[length];
    if (!whole && length < WORD_START_SHORTEST) return;
    const float share = whole ? weight : weight * WORD_START_SHARE;
    for (int e = 0; e < known->count; e++) {
      struct scored *scored = &question->scored[names->word_entries[known->first + e]];
      if (scored->word_turn != turn) {
        scored->words += scored->word_share;
        scored->word_share = 0;
        scored->word_turn = turn;
      }
      if (share > scored->word_share) scored->word_share = share;
    }
  }
}

static float word_weight(const struct voice_names *names, const char *word) {
  const int at = first_word_at_or_after(names, word);
  const int known = at < names->word_count && !strcmp(names->words[at].text, word);
  return known ? names->words[at].weight : names->unknown_word_weight;
}

static int first_word_at_or_after(const struct voice_names *names, const char *text) {
  int low = 0;
  int high = names->word_count;
  while (low < high) {
    const int middle = (low + high) / 2;
    if (strcmp(names->words[middle].text, text) < 0) low = middle + 1;
    else high = middle;
  }
  return low;
}

static void raise_score(struct scored *scored, float score, const struct voice_name *name) {
  if (score <= scored->score) return;
  scored->score = score;
  if (name) scored->name = name;
}

static const struct first_words *first_words_of(const char *text, const char **rest) {
  for (size_t i = 0; i < sizeof first_words / sizeof *first_words; i++) {
    const size_t length = strlen(first_words[i].phrase);
    if (strncmp(text, first_words[i].phrase, length) || text[length] != ' ') continue;
    *rest = text + length + 1;
    return &first_words[i];
  }
  return NULL;
}

static int is_small_word(const char *word) {
  for (size_t i = 0; i < sizeof small_words / sizeof *small_words; i++) {
    if (!strcmp(word, small_words[i])) return 1;
  }
  return 0;
}

static int missing_channel(struct question *question, const char *wanted, int *number) {
  const char *rest = wanted;
  first_words_of(wanted, &rest);
  int named_channel = 0;
  if (!spoken_number(rest, &named_channel, number)) return 0;
  const struct voice_name *name = name_of_number(question->names, *number);
  if (name) {
    struct scored *scored = &question->scored[name->entry];
    scored->score = VOICE_SCORE_EXACT;
    scored->name = name;
    *number = 0;
    return 0;
  }
  if (named_channel) return 1;
  for (int i = 0; i < question->names->entry_count; i++) {
    if (question->scored[i].score >= VOICE_RANK_ACT && can_happen(question, i)) {
      *number = 0;
      return 0;
    }
  }
  return 1;
}

static int spoken_number(const char *text, int *named_channel, int *number) {
  static const char *const openers[] = {"channel number ", "channel "};
  for (size_t i = 0; i < sizeof openers / sizeof *openers; i++) {
    if (strncmp(text, openers[i], strlen(openers[i]))) continue;
    text += strlen(openers[i]);
    *named_channel = 1;
    break;
  }
  return voice_intent_number(text, number);
}

static const struct voice_name *name_of_number(const struct voice_names *names, int number) {
  char wanted[VOICE_INTENT_TEXT];
  snprintf(wanted, sizeof wanted, "channel %d", number);
  const char *const number_alone = wanted + strlen("channel ");
  const struct voice_name *named_alone = NULL;
  for (int i = 0; i < names->name_count; i++) {
    const struct voice_name *name = &names->names[i];
    if (names->entries[name->entry].kind != VOICE_KIND_CHANNEL) continue;
    if (!strcmp(name->letters.key, wanted)) return name;
    if (!named_alone && !strcmp(name->letters.key, number_alone)) named_alone = name;
  }
  return named_alone;
}

static void score_sleep(struct question *question, const char *wanted) {
  question->minutes_heard = voice_intent_sleep(wanted, &question->minutes);
  if (!question->minutes_heard) return;
  for (int i = 0; i < question->names->entry_count; i++) {
    if (question->names->entries[i].action != VOICE_ACTION_SLEEP) continue;
    raise_score(&question->scored[i], VOICE_SCORE_EXACT, NULL);
  }
}

static int place_entries(const struct question *question, struct placed *placed) {
  int count = 0;
  for (int i = 0; i < question->names->entry_count; i++) {
    if (question->scored[i].score < VOICE_RANK_LISTED) continue;
    const struct voice_entry *entry = &question->names->entries[i];
    if (entry->action == VOICE_ACTION_NONE && !can_happen(question, i)) continue;
    placed[count++] = (struct placed){i, question->scored[i].score, question->scored[i].alike,
      context_points(entry, question->situation) + use_points(entry->key, question->situation)};
  }
  qsort(placed, (size_t)count, sizeof *placed, by_score);
  return count;
}

static int by_score(const void *left, const void *right) {
  const struct placed *a = left;
  const struct placed *b = right;
  return order_of(a, b, a->score, b->score);
}

static int by_order(const void *left, const void *right) {
  const struct placed *a = left;
  const struct placed *b = right;
  return order_of(a, b, a->score + (float)a->points, b->score + (float)b->points);
}

static int order_of(const struct placed *a, const struct placed *b, float a_score, float b_score) {
  if (a_score != b_score) return a_score > b_score ? -1 : 1;
  return a->alike != b->alike ? b->alike - a->alike : a->entry - b->entry;
}

static int can_happen(const struct question *question, int index) {
  const struct voice_entry *entry = &question->names->entries[index];
  const struct voice_situation *situation = question->situation;
  if (entry->kind == VOICE_KIND_PROGRAMME) {
    const int reminds = question->first && question->first->does == VOICE_ROW_REMINDS;
    return (reminds ? entry->last_start : entry->last_stop) > situation->now;
  }
  switch (entry->action) {
    case VOICE_ACTION_PAUSE:
    case VOICE_ACTION_PLAY:
      return situation->playing && !situation->picture_in_picture;
    case VOICE_ACTION_STOP:
      return situation->playing;
    case VOICE_ACTION_RECORD:
      return situation->on_now[0] != 0;
    default:
      return 1;
  }
}

static int refused(const struct question *question, int index) {
  const enum voice_action action = question->names->entries[index].action;
  if (action == VOICE_ACTION_NONE || can_happen(question, index)) return 0;
  return action != VOICE_ACTION_RECORD || !has_programme(question);
}

static int has_programme(const struct question *question) {
  for (int i = 0; i < question->names->entry_count; i++) {
    const struct voice_entry *entry = &question->names->entries[i];
    if (entry->kind != VOICE_KIND_PROGRAMME) continue;
    if (entry->last_stop > question->situation->now) return 1;
  }
  return 0;
}

static int context_points(const struct voice_entry *entry,
  const struct voice_situation *situation) {
  const int steers = entry->action == VOICE_ACTION_PAUSE || entry->action == VOICE_ACTION_PLAY ||
    entry->action == VOICE_ACTION_STOP || entry->action == VOICE_ACTION_LIVE;
  const int belongs = (situation->place_can_be_lost && steers) ||
    (situation->spot == VOICE_SPOT_GUIDE && entry->kind == VOICE_KIND_PROGRAMME) ||
    (situation->spot == VOICE_SPOT_SETTINGS && entry->kind == VOICE_KIND_SETTING) ||
    (situation->spot == VOICE_SPOT_RECORDINGS &&
      (entry->kind == VOICE_KIND_RECORDING || entry->kind == VOICE_KIND_SCHEDULED));
  return belongs ? VOICE_RANK_POINTS : 0;
}

static int use_points(uint32_t key, const struct voice_situation *situation) {
  for (int i = 0; i < situation->use_count && i < VOICE_USE_LIMIT; i++) {
    if (situation->use[i].key != key) continue;
    const int points = situation->use[i].points;
    return points < VOICE_RANK_POINTS ? points : VOICE_RANK_POINTS;
  }
  return 0;
}

static void decide(const struct question *question, struct placed *placed, int count,
  struct voice_answer *out) {
  const int clear = count && clear_winner(question, placed, count);
  if (clear && refused(question, placed[0].entry)) {
    out->decision = VOICE_NOT_NOW;
    add_row(question, &placed[0], VOICE_ROW_OPENS, out);
    return;
  }
  const int first = count ? placed[0].entry : 0;
  int kept = 0;
  for (int i = 0; i < count; i++) {
    if (can_happen(question, placed[i].entry)) placed[kept++] = placed[i];
  }
  if (!kept || placed[0].score < VOICE_RANK_MATCH) return;
  const struct placed best = placed[0];
  const int wins = clear && best.entry == first;
  qsort(placed, (size_t)kept, sizeof *placed, by_order);
  if (wins) add_rows(question, &best, out);
  for (int i = 0; i < kept && out->row_count < VOICE_RANK_ROWS; i++) {
    if (!wins || placed[i].entry != best.entry) add_rows(question, &placed[i], out);
  }
  out->decision = wins && !out->rows[0].needs_ok ? VOICE_ACT : VOICE_LIST;
}

static int clear_winner(const struct question *question, const struct placed *placed, int count) {
  const struct voice_entry *entries = question->names->entries;
  if (placed[0].score < VOICE_RANK_ACT) return 0;
  if (count > 1 && placed[0].score - placed[1].score < VOICE_RANK_LEAD) return 0;
  if (!is_game(&entries[placed[0].entry])) return 1;
  for (int i = 1; i < count; i++) {
    if (title_has_words(&entries[placed[i].entry], question->wanted)) return 0;
  }
  return 1;
}

static int title_has_words(const struct voice_entry *entry, const char *words) {
  char title[VOICE_INTENT_TEXT];
  char said[VOICE_INTENT_TEXT];
  char spaced_title[VOICE_INTENT_TEXT + 2];
  char spaced_words[VOICE_INTENT_TEXT + 2];
  voice_intent_title_key(entry->title, title, sizeof title);
  voice_intent_title_key(words, said, sizeof said);
  snprintf(spaced_title, sizeof spaced_title, " %s ", title);
  snprintf(spaced_words, sizeof spaced_words, " %s ", said);
  return strstr(spaced_title, spaced_words) != NULL;
}

static void add_rows(const struct question *question, const struct placed *placed,
  struct voice_answer *out) {
  const struct voice_entry *entry = &question->names->entries[placed->entry];
  const enum voice_row_does asked = question->first ? question->first->does : VOICE_ROW_OPENS;
  const int programme = entry->kind == VOICE_KIND_PROGRAMME;
  const int records = entry->action == VOICE_ACTION_RECORD ||
    (programme && (asked == VOICE_ROW_RECORDS || asked == VOICE_ROW_RECORDS_SERIES));
  if (!records) {
    add_row(question, placed, programme ? asked : VOICE_ROW_OPENS, out);
    return;
  }
  const int series_first = programme && asked == VOICE_ROW_RECORDS_SERIES;
  add_row(question, placed, series_first ? VOICE_ROW_RECORDS_SERIES : VOICE_ROW_RECORDS, out);
  add_row(question, placed, series_first ? VOICE_ROW_RECORDS : VOICE_ROW_RECORDS_SERIES, out);
}

static void add_row(const struct question *question, const struct placed *placed,
  enum voice_row_does does, struct voice_answer *out) {
  if (out->row_count >= VOICE_RANK_ROWS) return;
  const struct voice_entry *entry = &question->names->entries[placed->entry];
  const struct voice_name *name = question->scored[placed->entry].name;
  const int records_now = entry->action == VOICE_ACTION_RECORD;
  struct voice_row *row = &out->rows[out->row_count++];
  *row = (struct voice_row){.key = entry->key, .kind = entry->kind, .does = does,
    .action = entry->action, .undo = entry->undo, .place = entry->place,
    .channel_number = entry->channel_number, .score = (int)(placed->score + 0.5f),
    .needs_ok = needs_ok(question, placed->entry, does)};
  if (name && name->channel_number) row->channel_number = name->channel_number;
  if (entry->action == VOICE_ACTION_MUTE) row->mute_name = mute_name(question);
  if (entry->action == VOICE_ACTION_SLEEP) row->minutes = sleep_minutes(question, name);
  const char *on_now = question->situation->on_now;
  const char *title = records_now && on_now[0] ? on_now : entry->title;
  snprintf(row->title, sizeof row->title, "%s", title);
  snprintf(row->path, sizeof row->path, "%s", entry->path);
}

static enum voice_mute_name mute_name(const struct question *question) {
  const int lead = question->mute_scores[1] - question->mute_scores[0];
  if (lead >= VOICE_MUTE_LEAD) return VOICE_SAID_UNMUTE;
  return lead <= -VOICE_MUTE_LEAD ? VOICE_SAID_MUTE : VOICE_SAID_EITHER;
}

static int sleep_minutes(const struct question *question, const struct voice_name *name) {
  int minutes = VOICE_SLEEP_CHOOSE;
  if (question->minutes_heard) return question->minutes;
  return name && voice_intent_sleep(name->letters.key, &minutes) ? minutes : VOICE_SLEEP_CHOOSE;
}

static int needs_ok(const struct question *question, int index, enum voice_row_does does) {
  const struct voice_entry *entry = &question->names->entries[index];
  const struct voice_situation *situation = question->situation;
  const int keeps_picture = entry->flags & VOICE_ENTRY_KEEPS_PICTURE;
  const int beside = !(entry->flags & VOICE_ENTRY_NOT_BESIDE_A_PICTURE);
  return does != VOICE_ROW_OPENS || entry->undo == VOICE_UNDO_ASKS_FIRST ||
    entry->undo == VOICE_UNDO_MISSING || (question->first && question->first->only_lists) ||
    (entry->flags & VOICE_ENTRY_BLOCKED) != 0 ||
    (is_game(entry) && (situation->picture_in_picture || question->other_verb ||
      question->scored[index].alike < VOICE_RANK_ACT)) ||
    (situation->settings_locked && entry->kind == VOICE_KIND_SETTING) ||
    (situation->place_can_be_lost && !keeps_picture) ||
    (situation->picture_in_picture && !beside);
}

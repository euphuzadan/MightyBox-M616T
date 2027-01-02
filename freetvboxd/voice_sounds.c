#include <ctype.h>
#include <string.h>
#include "voice_sounds.h"

#define WORD_ROOM 32
#define PERCENT 100
#define VOWEL_CHANGE 35
#define CLOSE_CHANGE 25
#define NEAR_CHANGE 40
#define CONSONANT_CHANGE 90
#define KIND_CHANGE 120
#define WEAK_LEFT_OUT 40
#define SOUND_LEFT_OUT 70

enum place_in_word {
  ANYWHERE,
  AT_START,
  AT_END,
};

struct spelling_sound {
  const char *letters;
  const char *sounds;
  enum place_in_word place;
};

struct sound_pair {
  const char *sounds;
  int cost;
};

static const char vowels[] = "aeiou@AIOW";
static const char weak_sounds[] = "yhrlw@";
static const struct spelling_sound spelling_sounds[] = {
  {"you", "yu", AT_START}, {"kn", "n", AT_START}, {"wr", "r", AT_START}, {"wh", "w", AT_START},
  {"ye", "yi", AT_START}, {"tele", "teli", AT_START}, {"tion", "S@n", AT_END},
  {"sion", "S@n", AT_END}, {"ture", "C@", AT_END}, {"ume", "yum", AT_END}, {"ute", "yut", AT_END},
  {"use", "yuz", AT_END}, {"ing", "iN", AT_END}, {"igh", "I", ANYWHERE}, {"ough", "o", ANYWHERE},
  {"augh", "o", ANYWHERE}, {"tch", "C", ANYWHERE}, {"sch", "sk", ANYWHERE}, {"dge", "J", ANYWHERE},
  {"own", "Wn", AT_END}, {"all", "ol", ANYWHERE}, {"ould", "ud", AT_END}, {"our", "o", ANYWHERE},
  {"oor", "o", ANYWHERE}, {"ear", "i@", ANYWHERE}, {"air", "e", ANYWHERE}, {"are", "e", AT_END},
  {"ore", "o", AT_END}, {"ch", "C", ANYWHERE}, {"sh", "S", ANYWHERE}, {"th", "T", ANYWHERE},
  {"ph", "f", ANYWHERE}, {"gh", "", ANYWHERE}, {"ck", "k", ANYWHERE}, {"qu", "kw", ANYWHERE},
  {"ng", "N", ANYWHERE}, {"ee", "i", ANYWHERE}, {"ea", "i", ANYWHERE}, {"oo", "u", ANYWHERE},
  {"ou", "W", ANYWHERE}, {"ow", "W", ANYWHERE}, {"oi", "oi", ANYWHERE}, {"oy", "oi", ANYWHERE},
  {"oa", "O", ANYWHERE}, {"oe", "O", AT_END}, {"ai", "A", ANYWHERE}, {"ay", "A", ANYWHERE},
  {"ei", "A", ANYWHERE}, {"ey", "i", ANYWHERE}, {"ie", "i", ANYWHERE}, {"au", "o", ANYWHERE},
  {"aw", "o", ANYWHERE}, {"ew", "yu", ANYWHERE}, {"ue", "yu", AT_END}, {"ar", "a", ANYWHERE},
  {"er", "@", ANYWHERE}, {"ir", "@", ANYWHERE}, {"ur", "@", ANYWHERE}, {"or", "o", ANYWHERE},
  {"ce", "s", ANYWHERE}, {"ci", "si", ANYWHERE}, {"cy", "si", ANYWHERE}, {"es", "s", AT_END},
  {"y", "y", AT_START}, {"y", "i", ANYWHERE}, {"a", "a", ANYWHERE}, {"b", "b", ANYWHERE},
  {"c", "k", ANYWHERE}, {"d", "d", ANYWHERE}, {"e", "e", ANYWHERE}, {"f", "f", ANYWHERE},
  {"g", "g", ANYWHERE}, {"h", "h", ANYWHERE}, {"i", "i", ANYWHERE}, {"j", "J", ANYWHERE},
  {"k", "k", ANYWHERE}, {"l", "l", ANYWHERE}, {"m", "m", ANYWHERE}, {"n", "n", ANYWHERE},
  {"o", "o", ANYWHERE}, {"p", "p", ANYWHERE}, {"r", "r", ANYWHERE}, {"s", "s", ANYWHERE},
  {"t", "t", ANYWHERE}, {"u", "a", ANYWHERE}, {"v", "v", ANYWHERE}, {"w", "w", ANYWHERE},
  {"x", "ks", ANYWHERE}, {"z", "z", ANYWHERE},
};
static const struct sound_pair sound_pairs[] = {
  {"pb", CLOSE_CHANGE}, {"td", CLOSE_CHANGE}, {"kg", CLOSE_CHANGE}, {"fv", CLOSE_CHANGE},
  {"sz", CLOSE_CHANGE}, {"CJ", CLOSE_CHANGE}, {"mn", CLOSE_CHANGE}, {"nN", CLOSE_CHANGE},
  {"mN", CLOSE_CHANGE}, {"sS", CLOSE_CHANGE}, {"SC", CLOSE_CHANGE}, {"SJ", CLOSE_CHANGE},
  {"Tf", CLOSE_CHANGE}, {"Tt", NEAR_CHANGE}, {"Td", NEAR_CHANGE}, {"Tv", NEAR_CHANGE},
  {"Ts", NEAR_CHANGE}, {"bv", NEAR_CHANGE}, {"bf", NEAR_CHANGE}, {"wv", NEAR_CHANGE},
  {"wb", NEAR_CHANGE}, {"wl", NEAR_CHANGE}, {"wr", NEAR_CHANGE}, {"lr", NEAR_CHANGE},
};

static void spell_word(const char *word, char *out, size_t size, size_t *used);
static const struct spelling_sound *sound_at(const char *word, size_t at);
static int silent_e(const char *word, size_t at);
static char long_vowel(const char *word, size_t at);
static void append(const char *sounds, char *out, size_t size, size_t *used);
static int change_cost(char a, char b);
static int left_out_cost(char sound);
static int is_vowel(char sound);
static int smaller(int a, int b);

void voice_sounds_costs(struct voice_sounds_costs *out) {
  for (int a = 0; a < VOICE_SOUNDS_LETTERS; a++) {
    out->left_out[a] = (unsigned char)left_out_cost((char)a);
    for (int b = 0; b < VOICE_SOUNDS_LETTERS; b++) {
      out->change[a][b] = (unsigned char)change_cost((char)a, (char)b);
    }
  }
}

void voice_sounds_spell(const char *text, char *out, size_t size) {
  size_t used = 0;
  out[0] = 0;
  char word[WORD_ROOM];
  size_t length = 0;
  for (const unsigned char *at = (const unsigned char *)text;; at++) {
    if (isalpha(*at)) {
      if (length + 1 < sizeof word) word[length++] = (char)tolower(*at);
      continue;
    }
    if (*at == '\'') continue;
    word[length] = 0;
    if (length) spell_word(word, out, size, &used);
    length = 0;
    if (!*at) return;
  }
}

int voice_sounds_likeness(const struct voice_sounds_costs *costs, const struct voice_sounds *a,
  const struct voice_sounds *b, int least) {
  if (!a->length || !b->length) return 0;
  const int longer = a->length > b->length ? a->length : b->length;
  const int shorter = a->length > b->length ? b->length : a->length;
  const int too_much = (PERCENT - least + 1) * longer;
  if ((longer - shorter) * WEAK_LEFT_OUT >= too_much) return 0;
  int row[VOICE_SOUNDS_ROOM];
  row[0] = 0;
  for (int j = 1; j <= b->length; j++) {
    row[j] = row[j - 1] + costs->left_out[(unsigned char)b->text[j - 1]];
  }
  for (int i = 1; i <= a->length; i++) {
    const unsigned char *change = costs->change[(unsigned char)a->text[i - 1]];
    const int added = costs->left_out[(unsigned char)a->text[i - 1]];
    int diagonal = row[0];
    row[0] += added;
    int lowest = row[0];
    for (int j = 1; j <= b->length; j++) {
      const unsigned char sound = (unsigned char)b->text[j - 1];
      const int changed = diagonal + change[sound];
      diagonal = row[j];
      row[j] = smaller(changed, smaller(row[j] + added, row[j - 1] + costs->left_out[sound]));
      lowest = smaller(lowest, row[j]);
    }
    if (lowest >= too_much) return 0;
  }
  const int unlike = row[b->length] / longer;
  const int likeness = unlike >= PERCENT ? 0 : PERCENT - unlike;
  return likeness >= least ? likeness : 0;
}

static void spell_word(const char *word, char *out, size_t size, size_t *used) {
  for (size_t at = 0; word[at];) {
    if (at && word[at] == word[at - 1] && !strchr("eo", word[at])) {
      at++;
      continue;
    }
    const char lengthened = long_vowel(word, at);
    if (lengthened) {
      const char sounds[] = {lengthened, 0};
      append(lengthened == 'u' ? "yu" : sounds, out, size, used);
      at++;
      continue;
    }
    if (silent_e(word, at)) return;
    const struct spelling_sound *sound = sound_at(word, at);
    if (!sound) {
      at++;
      continue;
    }
    append(sound->sounds, out, size, used);
    at += strlen(sound->letters);
  }
}

static const struct spelling_sound *sound_at(const char *word, size_t at) {
  for (size_t i = 0; i < sizeof spelling_sounds / sizeof *spelling_sounds; i++) {
    const struct spelling_sound *sound = &spelling_sounds[i];
    const size_t length = strlen(sound->letters);
    if (strncmp(word + at, sound->letters, length)) continue;
    if (sound->place == AT_START && at) continue;
    if (sound->place == AT_END && word[at + length]) continue;
    return sound;
  }
  return NULL;
}

static int silent_e(const char *word, size_t at) {
  return word[at] == 'e' && !word[at + 1] && at >= 2 && !strchr("aeiouy", word[at - 1]);
}

static char long_vowel(const char *word, size_t at) {
  static const char letters[] = "aiou";
  static const char sounds[] = "AIOu";
  const char *found = strchr(letters, word[at]);
  if (!found || !word[at + 1] || strchr("aeiouywrh", word[at + 1])) return 0;
  if (word[at + 2] != 'e' || word[at + 3]) return 0;
  return sounds[found - letters];
}

static void append(const char *sounds, char *out, size_t size, size_t *used) {
  for (; *sounds && *used + 1 < size; sounds++) {
    if (*used && out[*used - 1] == *sounds) continue;
    out[(*used)++] = *sounds;
  }
  out[*used] = 0;
}

static int change_cost(char a, char b) {
  if (a == b) return 0;
  if (is_vowel(a) && is_vowel(b)) return VOWEL_CHANGE;
  if (is_vowel(a) != is_vowel(b)) return KIND_CHANGE;
  for (size_t i = 0; i < sizeof sound_pairs / sizeof *sound_pairs; i++) {
    const char *pair = sound_pairs[i].sounds;
    if ((pair[0] == a && pair[1] == b) || (pair[0] == b && pair[1] == a)) {
      return sound_pairs[i].cost;
    }
  }
  return CONSONANT_CHANGE;
}

static int left_out_cost(char sound) {
  return is_vowel(sound) || strchr(weak_sounds, sound) ? WEAK_LEFT_OUT : SOUND_LEFT_OUT;
}

static int is_vowel(char sound) {
  return strchr(vowels, sound) != NULL;
}

static int smaller(int a, int b) {
  return a < b ? a : b;
}

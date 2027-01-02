#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "voice_rank.h"

#define CLIPS "freetvboxd/tests/voice-clips/"
#define LINES 2000
#define TITLES 1000
#define PHRASES 100
#define VOICES 7
#define FIRST_ROWS 7
#define NOW 1000

struct clip {
  int phrase;
  char voice[16];
  char text[VOICE_INTENT_TEXT];
};

struct phrase {
  char text[VOICE_INTENT_TEXT];
  char kind[16];
  char wanted[VOICE_INTENT_TEXT];
};

struct tally {
  int clips;
  int may_act;
  int right;
  int wrong;
  int first_rows;
  int nothing;
};

static int failures;
static int showing;
static struct clip clips[LINES];
static struct phrase phrases[PHRASES];
static char titles[TITLES][VOICE_INTENT_TEXT];
static char others[TITLES][VOICE_INTENT_TEXT];
static char station_names[100][VOICE_INTENT_TEXT];
static struct voice_station stations[100];
static struct voice_programme programmes[TITLES];
static int title_count;
static int other_count;
static int station_count;
static const struct owner_text {
  const char *heard;
  enum voice_decision decision;
  const char *first;
} owner_texts[] = {
  {"Mute up.", VOICE_LIST, "Mute"}, {"A mute.", VOICE_ACT, "Mute"},
  {"Falling down.", VOICE_LIST, "Volume down"}, {"Fall ye in down", VOICE_ACT, "Volume down"},
  {"Mut.", VOICE_LIST, "Mute"}, {"Meet.", VOICE_LIST, "Stacey Dooley: Meet The Shoplifters"},
  {"Mirta.", VOICE_LIST, "Mute"}, {"Chen Ossolian.", VOICE_LIST, "10"},
  {"Play tellis.", VOICE_LIST, "Tennis"}, {"Play sonic.", VOICE_LIST, "Snake"},
  {"Runner.", VOICE_LIST, "Runner"}, {"Play runner.", VOICE_ACT, "Runner"},
  {"Golf.", VOICE_LIST, "Mini golf"}, {"Mini golf.", VOICE_ACT, "Mini golf"},
  {"Play mini-gold.", VOICE_ACT, "Mini golf"}, {"By many goals.", VOICE_LIST, "Mini golf"},
};
static struct voice_situation live = {
  .spot = VOICE_SPOT_LIVE_TV, .playing = 1, .now = NOW, .on_now = "Hard Quiz",
};

static void test_known_phrases(const struct voice_names *names);
static void test_owner_texts(const struct voice_names *names);
static void test_other_titles(const struct voice_names *names);
static void test_points_change_no_decision(const struct voice_names *names);
static void test_fast_letters(const struct voice_names *names);
static void show_time(const struct voice_names *names);
static struct tally count_clips(const struct voice_names *names, int count, const char *voice);
static void show_wrong(const struct voice_answer *answer, const char *said, int clip);
static void count_answer(const struct voice_answer *answer, const struct phrase *phrase,
  struct tally *tally);
static int is_wanted(const struct voice_row *row, const struct phrase *phrase);
static int may_act(const struct phrase *phrase);
static int names_channel(const struct voice_row *row, int number);
static struct voice_names *guide_without(const char *left_out);
static float percent(int part, int whole);
static int tenths(int part, int whole);
static int read_clips(const char *path);
static int read_lines(const char *path, char lines[][VOICE_INTENT_TEXT], int limit);
static void read_stations(void);
static void read_phrases(void);
static int by_time(const void *left, const void *right);
static double milliseconds(void);
static void expect(int condition, const char *what, float figure);

int main(int argc, char **argv) {
  showing = argc > 1 && !strcmp(argv[1], "--show");
  title_count = read_lines(CLIPS "titles.txt", titles, TITLES);
  other_count = read_lines(CLIPS "other-titles.txt", others, TITLES);
  read_stations();
  read_phrases();
  struct voice_names *names = guide_without("");
  test_owner_texts(names);
  test_known_phrases(names);
  test_points_change_no_decision(names);
  test_fast_letters(names);
  show_time(names);
  test_other_titles(names);
  voice_names_free(names);
  if (failures) {
    printf("voice_clips_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("voice_clips_test: all passed\n");
  return 0;
}

static void test_owner_texts(const struct voice_names *names) {
  for (size_t i = 0; i < sizeof owner_texts / sizeof *owner_texts; i++) {
    struct voice_answer answer;
    voice_rank(owner_texts[i].heard, names, &live, &answer);
    const int same = answer.decision == owner_texts[i].decision &&
      !strcmp(answer.rows[0].title, owner_texts[i].first);
    expect(same, owner_texts[i].heard, (float)answer.decision);
  }
}

static void test_known_phrases(const struct voice_names *names) {
  const struct tally quiet = count_clips(names, read_clips(CLIPS "quiet.txt"), "");
  const float quiet_once = percent(quiet.right, quiet.may_act);
  const float quiet_first = percent(quiet.right + quiet.first_rows, quiet.clips);
  printf("quiet: at once %.1f, first rows %.1f, wrong %.1f, nothing %.1f\n", quiet_once,
    quiet_first, percent(quiet.wrong, quiet.clips), percent(quiet.nothing, quiet.clips));
  expect(quiet_once >= 45, "quiet: at once 45 or more", quiet_once);
  expect(quiet_first >= 81, "quiet: first rows 81 or more", quiet_first);
  expect(percent(quiet.wrong, quiet.clips) <= 1.2f, "quiet: wrong 1.2 or less",
    percent(quiet.wrong, quiet.clips));
  static const char *const voices[VOICES] = {
    "karenE", "karenF", "p326", "p326f", "p335", "p374", "p374f",
  };
  const int count = read_clips(CLIPS "box.txt");
  const struct tally box = count_clips(names, count, "");
  const float box_once = percent(box.right, box.may_act);
  const float box_first = percent(box.right + box.first_rows, box.clips);
  printf("box: at once %.1f, first rows %.1f, wrong %.1f, nothing %.1f\n", box_once, box_first,
    percent(box.wrong, box.clips), percent(box.nothing, box.clips));
  expect(box_once >= 41, "box: at once 41 or more", box_once);
  expect(box_first >= 80, "box: first rows 80 or more", box_first);
  expect(percent(box.wrong, box.clips) <= 1, "box: wrong 1.0 or less",
    percent(box.wrong, box.clips));
  for (int i = 0; i < VOICES; i++) {
    const struct tally one = count_clips(names, count, voices[i]);
    const float first = percent(one.right + one.first_rows, one.clips);
    const float wrong = percent(one.wrong, one.clips);
    printf("  %s: at once %.1f, first rows %.1f, wrong %.1f\n", voices[i],
      percent(one.right, one.may_act), first, wrong);
    expect(first >= 73, voices[i], first);
    expect(wrong <= 4, voices[i], wrong);
  }
}

static void test_other_titles(const struct voice_names *names) {
  const int count = read_clips(CLIPS "other.txt");
  int wrong = 0;
  int wrong_when_gone = 0;
  struct voice_names *gone = NULL;
  int gone_phrase = 0;
  for (int i = 0; i < count; i++) {
    struct voice_answer answer;
    voice_rank(clips[i].text, names, &live, &answer);
    wrong += answer.decision == VOICE_ACT;
    if (answer.decision == VOICE_ACT) show_wrong(&answer, others[clips[i].phrase - 1], i);
    if (clips[i].phrase != gone_phrase) {
      voice_names_free(gone);
      gone_phrase = clips[i].phrase;
      gone = guide_without(others[gone_phrase - 1]);
    }
    voice_rank(clips[i].text, gone, &live, &answer);
    wrong_when_gone += answer.decision == VOICE_ACT;
    if (answer.decision == VOICE_ACT) show_wrong(&answer, others[clips[i].phrase - 1], i);
  }
  voice_names_free(gone);
  printf("other titles: %d of %d wrong, and %d when they are not in the guide\n", wrong, count,
    wrong_when_gone);
  expect(tenths(wrong, count) <= 3, "other titles: wrong 0.3 or less", percent(wrong, count));
  expect(tenths(wrong_when_gone, count) <= 3, "titles not in the guide: wrong 0.3 or less",
    percent(wrong_when_gone, count));
}

static void test_points_change_no_decision(const struct voice_names *names) {
  const int count = read_clips(CLIPS "box.txt");
  for (int spot = VOICE_SPOT_MENU; spot <= VOICE_SPOT_SETTINGS; spot++) {
    for (int i = 0; i < count; i++) {
      struct voice_answer plain;
      struct voice_answer used;
      voice_rank(clips[i].text, names, &live, &plain);
      struct voice_situation other = live;
      other.spot = (enum voice_spot)spot;
      for (int row = 0; row < plain.row_count; row++) {
        other.use[other.use_count++] = (struct voice_use){plain.rows[row].key,
          (unsigned char)(row * 50)};
      }
      voice_rank(clips[i].text, names, &other, &used);
      const int same = plain.decision == used.decision &&
        (plain.decision != VOICE_ACT || plain.rows[0].key == used.rows[0].key);
      expect(same, "place and use change no decision", (float)i);
    }
  }
}

static void test_fast_letters(const struct voice_names *names) {
  const int count = read_clips(CLIPS "quiet.txt");
  int different = 0;
  for (int i = 0; i < count; i += 5) {
    struct voice_store store = {0};
    struct voice_letters letters;
    char key[VOICE_INTENT_TEXT];
    voice_intent_title_key(clips[i].text, key, sizeof key);
    voice_letters_prepare(key, &store, &letters);
    for (int n = 0; n < names->name_count; n++) {
      const struct voice_letters *name = &names->names[n].letters;
      different += voice_letters_score(&letters, name) != voice_intent_score(key, name->key);
    }
    voice_store_free(&store);
  }
  expect(!different, "the fast letters give another score", (float)different);
}

static void show_time(const struct voice_names *names) {
  static double times[LINES];
  const int count = read_clips(CLIPS "box.txt");
  for (int i = 0; i < count; i++) {
    struct voice_answer answer;
    const double start = milliseconds();
    voice_rank(clips[i].text, names, &live, &answer);
    times[i] = milliseconds() - start;
  }
  qsort(times, (size_t)count, sizeof *times, by_time);
  const double start = milliseconds();
  voice_names_free(guide_without(""));
  printf("time for a text, %d names: middle %.2f ms, slowest %.2f ms; catalogue %.1f ms\n",
    names->name_count, times[count / 2], times[count - 1], milliseconds() - start);
}

static struct tally count_clips(const struct voice_names *names, int count, const char *voice) {
  struct tally tally = {0};
  for (int i = 0; i < count; i++) {
    if (voice[0] && strcmp(clips[i].voice, voice)) continue;
    struct voice_answer answer;
    const struct phrase *phrase = &phrases[clips[i].phrase - 1];
    voice_rank(clips[i].text, names, &live, &answer);
    const int wrong = tally.wrong;
    count_answer(&answer, phrase, &tally);
    if (!voice[0] && tally.wrong > wrong) show_wrong(&answer, phrase->text, i);
  }
  return tally;
}

static void show_wrong(const struct voice_answer *answer, const char *said, int clip) {
  if (!showing) return;
  printf("  wrong: %s for %s (%s)\n", answer->rows[0].title, said, clips[clip].text);
}

static void count_answer(const struct voice_answer *answer, const struct phrase *phrase,
  struct tally *tally) {
  tally->clips++;
  tally->may_act += may_act(phrase);
  tally->nothing += answer->decision == VOICE_NO_MATCH;
  if (answer->decision == VOICE_ACT) {
    if (is_wanted(&answer->rows[0], phrase)) tally->right++;
    else tally->wrong++;
    return;
  }
  for (int i = 0; i < answer->row_count && i < FIRST_ROWS; i++) {
    if (!is_wanted(&answer->rows[i], phrase)) continue;
    tally->first_rows++;
    return;
  }
}

static int is_wanted(const struct voice_row *row, const struct phrase *phrase) {
  if (!strcmp(phrase->kind, "action")) {
    return row->kind == VOICE_KIND_ACTION &&
      (!strcmp(row->title, phrase->wanted) ||
        (row->action == VOICE_ACTION_RECORD && !strcmp(phrase->wanted, "Record")));
  }
  if (!strcmp(phrase->kind, "channel")) {
    return row->kind == VOICE_KIND_CHANNEL && names_channel(row, atoi(phrase->wanted));
  }
  if (!strcmp(phrase->kind, "place")) {
    char name[VOICE_INTENT_TEXT + UI_LONG_TEXT];
    snprintf(name, sizeof name, "%s|%s", row->title, row->path);
    return row->kind != VOICE_KIND_PROGRAMME && !strcmp(name, phrase->wanted);
  }
  char key[VOICE_INTENT_TEXT];
  voice_intent_title_key(row->title, key, sizeof key);
  return row->kind == VOICE_KIND_PROGRAMME &&
    !strncmp(key, phrase->wanted, strlen(phrase->wanted));
}

static int may_act(const struct phrase *phrase) {
  if (!strcmp(phrase->kind, "title")) return 0;
  return strcmp(phrase->wanted, "Record") && strcmp(phrase->wanted, "Stop") &&
    strcmp(phrase->wanted, "Sleep timer");
}

static int names_channel(const struct voice_row *row, int number) {
  char wanted[VOICE_CHANNEL_NAMES][VOICE_INTENT_TEXT];
  char shown[VOICE_CHANNEL_NAMES][VOICE_INTENT_TEXT];
  for (int i = 0; i < station_count; i++) {
    if (stations[i].number != number) continue;
    voice_intent_channel_names(stations[i].name, wanted);
    voice_intent_channel_names(row->title, shown);
    return !strcmp(wanted[0], shown[0]);
  }
  return 0;
}

static struct voice_names *guide_without(const char *left_out) {
  int count = 0;
  for (int i = 0; i < title_count; i++) {
    if (!strcmp(titles[i], left_out)) continue;
    programmes[count++] = (struct voice_programme){titles[i], 2, NOW + 1, NOW + 2, 1};
  }
  const struct voice_catalogue_sources sources = {
    .stations = stations, .station_count = station_count,
    .programmes = programmes, .programme_count = count,
  };
  struct voice_names *names = voice_names_collect(&sources);
  if (!names || voice_names_prepare(names)) {
    printf("voice_clips_test: no catalogue\n");
    exit(1);
  }
  return names;
}

static float percent(int part, int whole) {
  return whole ? 100.0f * (float)part / (float)whole : 0;
}

static int tenths(int part, int whole) {
  return (int)(percent(part, whole) * 10 + 0.5f);
}

static int read_clips(const char *path) {
  static char lines[LINES][VOICE_INTENT_TEXT];
  const int count = read_lines(path, lines, LINES);
  for (int i = 0; i < count; i++) {
    const char *voice = strchr(lines[i], '\t') + 1;
    const char *text = strchr(voice, '\t') + 1;
    clips[i].phrase = atoi(lines[i]);
    snprintf(clips[i].voice, sizeof clips[i].voice, "%.*s", (int)(text - voice - 1), voice);
    snprintf(clips[i].text, sizeof clips[i].text, "%s", text);
  }
  return count;
}

static int read_lines(const char *path, char lines[][VOICE_INTENT_TEXT], int limit) {
  FILE *file = fopen(path, "r");
  if (!file) {
    printf("voice_clips_test: no file %s\n", path);
    exit(1);
  }
  char line[1000];
  int count = 0;
  while (count < limit && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\n")] = 0;
    snprintf(lines[count++], VOICE_INTENT_TEXT, "%.*s", VOICE_INTENT_TEXT - 1, line);
  }
  fclose(file);
  return count;
}

static void read_stations(void) {
  station_count = read_lines(CLIPS "channels.txt", station_names, 100);
  for (int i = 0; i < station_count; i++) {
    stations[i] = (struct voice_station){.number = atoi(station_names[i]),
      .name = strchr(station_names[i], '\t') + 1};
  }
}

static void read_phrases(void) {
  char lines[PHRASES][VOICE_INTENT_TEXT];
  const int count = read_lines(CLIPS "phrases.txt", lines, PHRASES);
  for (int i = 0; i < count; i++) {
    char *rest = lines[i];
    snprintf(phrases[i].text, sizeof phrases[i].text, "%s", strsep(&rest, "\t"));
    snprintf(phrases[i].kind, sizeof phrases[i].kind, "%.15s", strsep(&rest, "\t"));
    snprintf(phrases[i].wanted, sizeof phrases[i].wanted, "%s", rest);
  }
}

static int by_time(const void *left, const void *right) {
  const double a = *(const double *)left;
  const double b = *(const double *)right;
  return a < b ? -1 : a > b;
}

static double milliseconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec * 1e3 + (double)now.tv_nsec / 1e6;
}

static void expect(int condition, const char *what, float figure) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %.2f\n", what, figure);
}

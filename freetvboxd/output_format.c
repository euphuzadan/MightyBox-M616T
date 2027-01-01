#include <stdio.h>
#include <string.h>
#include "output_format.h"

static const int tv_systems[UI_PICTURE_RATE_COUNT][UI_RESOLUTION_COUNT] = {
  [UI_PICTURE_RATE_50] = {
    [UI_RESOLUTION_1080P] = TV_SYSTEM_1080P_50,
    [UI_RESOLUTION_1080I] = TV_SYSTEM_1080I_50,
    [UI_RESOLUTION_720P] = TV_SYSTEM_720P_50,
    [UI_RESOLUTION_2160P] = TV_SYSTEM_2160P_50,
  },
  [UI_PICTURE_RATE_60] = {
    [UI_RESOLUTION_1080P] = TV_SYSTEM_1080P_60,
    [UI_RESOLUTION_1080I] = TV_SYSTEM_1080I_60,
    [UI_RESOLUTION_720P] = TV_SYSTEM_720P_60,
    [UI_RESOLUTION_2160P] = TV_SYSTEM_2160P_60,
  },
};
static const char *const setting_keys[UI_RESOLUTION_COUNT] = {
  "automatic", "1080p", "1080i", "720p", "2160p",
};
static const enum ui_resolution sharpest_first[] = {
  UI_RESOLUTION_1080P, UI_RESOLUTION_1080I, UI_RESOLUTION_720P,
};

static const enum tv_listing *lists_at(const struct tv_formats *tv, enum ui_picture_rate rate);
static int same_tv(const struct tv_reading *one, const struct tv_reading *other);
static int has_name(const struct tv_reading *tv);
static int lists_any(const enum tv_listing *lists, enum tv_listing listing);
static int tv_known(const enum tv_listing *lists);
static enum ui_resolution resolution_of(int tv_system);
static int is_4k(int tv_system);
static int nearest_at_rate(int tv_system, enum ui_picture_rate rate);
static void name_picture(char *out, int tv_system, int with_rate);
static const char *listing_json(enum tv_listing listing);
static void lists_json(const enum tv_listing *lists, enum ui_picture_rate rate, char *out,
  size_t size);

struct tv_formats tv_formats_trusted(struct tv_formats read) {
  const int lists_a_format = lists_any(read.lists, TV_LISTING_YES) ||
    lists_any(read.sixty_lists, TV_LISTING_YES);
  return lists_a_format ? read : (struct tv_formats){0};
}

void tv_watch_start(struct tv_watch *watch, const struct tv_reading *tv, int64_t now_ms) {
  *watch = (struct tv_watch){*tv, now_ms, now_ms + TV_SETTLE_READ_MS};
}

int tv_watch_read_due(const struct tv_watch *watch, int connected, int hotplug, int64_t now_ms) {
  if (hotplug || connected != watch->tv.connected) return 1;
  return connected && now_ms >= watch->next_read_ms;
}

enum tv_change tv_watch_note(struct tv_watch *watch, const struct tv_reading *tv, int hotplug,
  int64_t now_ms) {
  const int was_connected = watch->tv.connected;
  const int same = tv->connected == was_connected && (!was_connected || same_tv(tv, &watch->tv));
  if (hotplug || !same) watch->changed_ms = now_ms;
  const int settling = now_ms - watch->changed_ms < TV_SETTLE_MS;
  watch->next_read_ms = now_ms + (settling ? TV_SETTLE_READ_MS : TV_READ_MS);
  if (same) return TV_CHANGE_NONE;
  watch->tv = *tv;
  if (!tv->connected) return TV_CHANGE_GONE;
  return was_connected ? TV_CHANGE_REPLACED : TV_CHANGE_CONNECTED;
}

enum tv_listing tv_listing_of(const struct tv_formats *tv, int tv_system) {
  const enum ui_picture_rate rate = output_format_rate_of(tv_system);
  if (!output_rate_chosen(rate)) return TV_LISTING_UNKNOWN;
  return lists_at(tv, rate)[resolution_of(tv_system)];
}

int output_format_choose(struct output_choice choice, const struct tv_formats *tv,
  int current_tv_system) {
  const enum ui_picture_rate rate = output_choice_rate(choice, current_tv_system);
  if (!output_setting_chosen(choice.resolution)) {
    if (is_4k(current_tv_system) || !output_rate_chosen(choice.rate)) return current_tv_system;
    return nearest_at_rate(current_tv_system, rate);
  }
  const enum tv_listing *lists = lists_at(tv, rate);
  const int manual = choice.resolution != UI_RESOLUTION_AUTOMATIC;
  if (manual && lists[choice.resolution] != TV_LISTING_NO) {
    return tv_systems[rate][choice.resolution];
  }
  if (!tv_known(lists)) return nearest_at_rate(current_tv_system, rate);
  for (size_t i = 0; i < sizeof sharpest_first / sizeof sharpest_first[0]; i++) {
    if (lists[sharpest_first[i]] == TV_LISTING_YES) return tv_systems[rate][sharpest_first[i]];
  }
  return tv_systems[rate][UI_RESOLUTION_720P];
}

int output_format_wanted(struct output_choice choice, const struct tv_formats *tv,
  int current_tv_system) {
  const int manual = output_setting_chosen(choice.resolution) &&
    choice.resolution != UI_RESOLUTION_AUTOMATIC;
  const int rate_only = !output_setting_chosen(choice.resolution) &&
    output_rate_chosen(choice.rate);
  if (rate_only) return nearest_at_rate(current_tv_system, choice.rate);
  if (!manual) return output_format_choose(choice, tv, current_tv_system);
  return tv_systems[output_choice_rate(choice, current_tv_system)][choice.resolution];
}

int output_format_tv_system_of(enum ui_resolution setting, enum ui_picture_rate rate) {
  return setting < UI_RESOLUTION_COUNT && rate < UI_PICTURE_RATE_COUNT
    ? tv_systems[rate][setting]
    : 0;
}

enum ui_picture_rate output_format_rate_of(int tv_system) {
  for (int rate = 0; rate < UI_PICTURE_RATE_COUNT; rate++) {
    for (int i = UI_RESOLUTION_1080P; i < UI_RESOLUTION_COUNT; i++) {
      if (tv_systems[rate][i] == tv_system) return (enum ui_picture_rate)rate;
    }
  }
  return UI_PICTURE_RATE_COUNT;
}

enum ui_picture_rate output_choice_rate(struct output_choice choice, int current_tv_system) {
  if (output_rate_chosen(choice.rate)) return choice.rate;
  if (output_setting_chosen(choice.resolution)) return UI_PICTURE_RATE_50;
  const enum ui_picture_rate current = output_format_rate_of(current_tv_system);
  return output_rate_chosen(current) ? current : UI_PICTURE_RATE_50;
}

int output_choice_made(struct output_choice choice) {
  return output_setting_chosen(choice.resolution) || output_rate_chosen(choice.rate);
}

int output_rate_chosen(enum ui_picture_rate rate) {
  return rate == UI_PICTURE_RATE_50 || rate == UI_PICTURE_RATE_60;
}

const char *output_format_name(int tv_system) {
  if (tv_system == TV_SYSTEM_1080P_50) return "1080p50";
  if (tv_system == TV_SYSTEM_1080I_50) return "1080i50";
  if (tv_system == TV_SYSTEM_720P_50) return "720p50";
  if (tv_system == TV_SYSTEM_1080P_60) return "1080p60";
  if (tv_system == TV_SYSTEM_1080I_60) return "1080i60";
  if (tv_system == TV_SYSTEM_720P_60) return "720p60";
  if (tv_system == TV_SYSTEM_2160P_24) return "2160p24";
  if (tv_system == TV_SYSTEM_2160P_25) return "2160p25";
  if (tv_system == TV_SYSTEM_2160P_30) return "2160p30";
  if (tv_system == TV_SYSTEM_2160P_50) return "2160p50";
  if (tv_system == TV_SYSTEM_2160P_60) return "2160p60";
  return "other";
}

int output_format_4k_of_rate(int hertz) {
  if (hertz == 24) return TV_SYSTEM_2160P_24;
  if (hertz == 25) return TV_SYSTEM_2160P_25;
  if (hertz == 30) return TV_SYSTEM_2160P_30;
  if (hertz == 50) return TV_SYSTEM_2160P_50;
  return hertz == 60 ? TV_SYSTEM_2160P_60 : 0;
}

int output_format_sixty_hertz_of(int tv_system) {
  if (output_format_rate_of(tv_system) != UI_PICTURE_RATE_50) return -1;
  return tv_systems[UI_PICTURE_RATE_60][resolution_of(tv_system)];
}

int output_format_for_pip(int tv_system) {
  if (resolution_of(tv_system) != UI_RESOLUTION_2160P) return -1;
  return tv_systems[output_format_rate_of(tv_system)][UI_RESOLUTION_1080P];
}

const char *output_format_short_name(int tv_system) {
  static const char *const names[] = {"", "1080p", "1080i", "720p", "4K"};
  return names[output_format_shown(tv_system)];
}

enum output_shown output_format_shown(int tv_system) {
  if (is_4k(tv_system)) return OUTPUT_SHOWN_4K;
  const enum ui_resolution resolution = resolution_of(tv_system);
  if (resolution == UI_RESOLUTION_1080P) return OUTPUT_SHOWN_1080P;
  if (resolution == UI_RESOLUTION_1080I) return OUTPUT_SHOWN_1080I;
  return resolution == UI_RESOLUTION_720P ? OUTPUT_SHOWN_720P : OUTPUT_SHOWN_OTHER;
}

int output_format_offer(struct output_choice choice, const struct tv_formats *tv,
  int current_tv_system) {
  const int at_fifty = output_format_rate_of(current_tv_system) == UI_PICTURE_RATE_50 &&
    choice.rate != UI_PICTURE_RATE_60;
  const int sharpest_now = current_tv_system == TV_SYSTEM_1080P_50;
  if (output_setting_chosen(choice.resolution) || !at_fifty || sharpest_now) return 0;
  return tv->lists[UI_RESOLUTION_1080P] == TV_LISTING_YES ? TV_SYSTEM_1080P_50 : 0;
}

int output_format_below_4k(struct output_choice choice, const struct tv_formats *tv, int attempt) {
  static const enum tv_listing likeliest_first[] = {
    TV_LISTING_YES, TV_LISTING_UNKNOWN, TV_LISTING_NO,
  };
  const int sixty_first = choice.rate == UI_PICTURE_RATE_60;
  for (int i = 0; i < 3 * UI_PICTURE_RATE_COUNT; i++) {
    const enum tv_listing listing = likeliest_first[i / UI_PICTURE_RATE_COUNT];
    const int rate = (i % UI_PICTURE_RATE_COUNT) ^ sixty_first;
    for (size_t j = 0; j < sizeof sharpest_first / sizeof sharpest_first[0]; j++) {
      if (lists_at(tv, (enum ui_picture_rate)rate)[sharpest_first[j]] != listing) continue;
      if (!attempt--) return tv_systems[rate][sharpest_first[j]];
    }
  }
  return 0;
}

int output_shown_hertz(struct output_choice choice, int tv_system) {
  static const int of_4k[] = {24, 25, 30, 50, 60};
  if (is_4k(tv_system)) return of_4k[tv_system - TV_SYSTEM_2160P_24];
  return output_choice_rate(choice, tv_system) == UI_PICTURE_RATE_60 ? 60 : 50;
}

struct tv_reading tv_reading_joined(struct tv_reading known, const struct tv_reading *read) {
  if (!read->connected) return known;
  const int both_named = has_name(&known) && has_name(read);
  const int other_name = strncmp(known.maker, read->maker, sizeof known.maker) ||
    strncmp(known.model, read->model, sizeof known.model);
  if (both_named && other_name) return *read;
  if (has_name(read)) {
    memcpy(known.maker, read->maker, sizeof known.maker);
    memcpy(known.model, read->model, sizeof known.model);
  }
  for (int i = 0; i < UI_RESOLUTION_COUNT; i++) {
    if (known.formats.lists[i] != TV_LISTING_YES) known.formats.lists[i] = read->formats.lists[i];
    if (known.formats.sixty_lists[i] != TV_LISTING_YES) {
      known.formats.sixty_lists[i] = read->formats.sixty_lists[i];
    }
  }
  return known;
}

int tv_lists_less(const struct tv_reading *read, const struct tv_reading *known) {
  const int lists_a_format = lists_any(read->formats.lists, TV_LISTING_YES) ||
    lists_any(read->formats.sixty_lists, TV_LISTING_YES);
  return read->connected && lists_a_format && !tv_formats_same(&read->formats, &known->formats);
}

struct output_names output_question_names(int tried_tv_system, int previous_tv_system) {
  struct output_names names;
  const char *tried = output_format_short_name(tried_tv_system);
  const char *previous = output_format_short_name(previous_tv_system);
  const int only_rate_differs = previous[0] && !strcmp(tried, previous);
  name_picture(names.tried, tried_tv_system, only_rate_differs);
  name_picture(names.previous, previous_tv_system, only_rate_differs);
  return names;
}

const char *output_setting_key(enum ui_resolution setting) {
  if (!output_setting_chosen(setting)) return "unchosen";
  return setting_keys[output_setting_valid((int)setting)];
}

int output_setting_chosen(enum ui_resolution setting) {
  return setting >= UI_RESOLUTION_AUTOMATIC && setting < UI_RESOLUTION_COUNT;
}

enum ui_resolution output_setting_valid(int value) {
  const int known = value >= UI_RESOLUTION_AUTOMATIC && value < UI_RESOLUTION_COUNT;
  return known ? (enum ui_resolution)value : UI_RESOLUTION_AUTOMATIC;
}

void output_trial_start(struct output_trial *trial, enum output_question question,
  struct output_choice previous, int previous_tv_system, int64_t now_ms) {
  trial->active = 1;
  trial->started_ms = now_ms;
  trial->question = question;
  trial->previous = previous;
  trial->previous_tv_system = previous_tv_system;
}

int output_trial_seconds_left(const struct output_trial *trial, int64_t now_ms) {
  if (!trial->active) return 0;
  const int64_t elapsed = now_ms - trial->started_ms;
  if (elapsed >= OUTPUT_TRIAL_MS) return 0;
  return (int)((OUTPUT_TRIAL_MS - elapsed + 999) / 1000);
}

int output_trial_expired(const struct output_trial *trial, int64_t now_ms) {
  return trial->active && now_ms - trial->started_ms >= OUTPUT_TRIAL_MS;
}

void output_revert_start(struct output_revert *revert, int tv_system, int64_t now_ms) {
  revert->active = 1;
  revert->tv_system = tv_system;
  revert->next_ms = now_ms;
  revert->wait_ms = OUTPUT_REVERT_FIRST_WAIT_MS;
}

int output_revert_due(const struct output_revert *revert, int64_t now_ms) {
  return revert->active && now_ms >= revert->next_ms;
}

void output_revert_note(struct output_revert *revert, int restored, int64_t now_ms) {
  if (restored) {
    revert->active = 0;
    return;
  }
  revert->next_ms = now_ms + revert->wait_ms;
  revert->wait_ms *= 2;
  if (revert->wait_ms > OUTPUT_REVERT_LONGEST_WAIT_MS) {
    revert->wait_ms = OUTPUT_REVERT_LONGEST_WAIT_MS;
  }
}

void output_format_json(const struct output_state *state, char *out, size_t size) {
  char fifty[96];
  char sixty[96];
  lists_json(state->tv.lists, UI_PICTURE_RATE_50, fifty, sizeof fifty);
  lists_json(state->tv.sixty_lists, UI_PICTURE_RATE_60, sixty, sizeof sixty);
  snprintf(out, size,
    "{\"format\":\"%s\",\"tv_system\":%d,\"width\":%d,\"height\":%d,\"setting\":\"%s\","
    "\"picture_rate\":%d,\"tv_lists\":{%s,%s},\"confirming\":%d,\"reverting\":%d}",
    output_format_name(state->tv_system), state->tv_system, state->width, state->height,
    output_setting_key(state->choice.resolution),
    output_shown_hertz(state->choice, state->tv_system), fifty, sixty,
    state->confirming, state->reverting);
}

static const enum tv_listing *lists_at(const struct tv_formats *tv, enum ui_picture_rate rate) {
  return rate == UI_PICTURE_RATE_60 ? tv->sixty_lists : tv->lists;
}

static int same_tv(const struct tv_reading *one, const struct tv_reading *other) {
  return one->hdmi_version == other->hdmi_version &&
    !strncmp(one->maker, other->maker, sizeof one->maker) &&
    !strncmp(one->model, other->model, sizeof one->model) &&
    tv_formats_same(&one->formats, &other->formats);
}

static int has_name(const struct tv_reading *tv) {
  return tv->maker[0] || tv->model[0];
}

int tv_formats_same(const struct tv_formats *one, const struct tv_formats *other) {
  for (int i = 0; i < UI_RESOLUTION_COUNT; i++) {
    if (one->lists[i] != other->lists[i] || one->sixty_lists[i] != other->sixty_lists[i]) return 0;
  }
  return 1;
}

static int lists_any(const enum tv_listing *lists, enum tv_listing listing) {
  for (int i = UI_RESOLUTION_1080P; i < UI_RESOLUTION_COUNT; i++) {
    if (lists[i] == listing) return 1;
  }
  return 0;
}

static int tv_known(const enum tv_listing *lists) {
  return lists_any(lists, TV_LISTING_YES) || lists_any(lists, TV_LISTING_NO);
}

static enum ui_resolution resolution_of(int tv_system) {
  for (int rate = 0; rate < UI_PICTURE_RATE_COUNT; rate++) {
    for (int i = UI_RESOLUTION_1080P; i < UI_RESOLUTION_COUNT; i++) {
      if (tv_systems[rate][i] == tv_system) return (enum ui_resolution)i;
    }
  }
  return UI_RESOLUTION_COUNT;
}

static int is_4k(int tv_system) {
  return tv_system >= TV_SYSTEM_2160P_24 && tv_system <= TV_SYSTEM_2160P_60;
}

static int nearest_at_rate(int tv_system, enum ui_picture_rate rate) {
  const enum ui_resolution resolution = resolution_of(tv_system);
  if (is_4k(tv_system)) return tv_systems[rate][UI_RESOLUTION_1080P];
  return tv_systems[rate][resolution == UI_RESOLUTION_COUNT ? UI_RESOLUTION_720P : resolution];
}

static void name_picture(char *out, int tv_system, int with_rate) {
  const char *name = output_format_short_name(tv_system);
  const int hertz = output_format_rate_of(tv_system) == UI_PICTURE_RATE_60 ? 60 : 50;
  if (with_rate) snprintf(out, OUTPUT_NAME_TEXT, "%s at %d Hz", name, hertz);
  else snprintf(out, OUTPUT_NAME_TEXT, "%s", name[0] ? name : "the old picture");
}

static void lists_json(const enum tv_listing *lists, enum ui_picture_rate rate, char *out,
  size_t size) {
  size_t used = 0;
  for (int i = UI_RESOLUTION_1080P; i < UI_RESOLUTION_COUNT && used < size; i++) {
    used += (size_t)snprintf(out + used, size - used, "%s\"%s\":%s", used ? "," : "",
      output_format_name(tv_systems[rate][i]), listing_json(lists[i]));
  }
}

static const char *listing_json(enum tv_listing listing) {
  if (listing == TV_LISTING_YES) return "true";
  if (listing == TV_LISTING_NO) return "false";
  return "null";
}

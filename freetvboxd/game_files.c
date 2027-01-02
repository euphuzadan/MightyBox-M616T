#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "folder_reader.h"
#include "game_files.h"
#include "game_shared.h"

#define NES_MAGIC "NES\x1a"
#define NES_MAGIC_BYTES 4
#define GB_TITLE_START 0x134
#define GB_COLOUR_FLAG 0x143
#define GB_CHECKSUM_END 0x14c
#define GB_CHECKSUM 0x14d
#define GB_COLOUR_SUPPORTED 0x80
#define MEGABYTES(count) ((long)(count) * 1024 * 1024)
#define GBA_FIXED_VALUE_AT 0xb2
#define GBA_FIXED_VALUE 0x96
#define MEGA_DRIVE_NAME_AT 0x100
#define MEGA_DRIVE_NAME "SEGA"
#define CHD_MAGIC "MComprHD"
#define PBP_MAGIC "\0PBP"
#define CUE_TEXT_LIMIT 8192
#define CUE_LINE_LIMIT 1024
#define DPAD (GAME_BUTTON_UP | GAME_BUTTON_DOWN | GAME_BUTTON_LEFT | GAME_BUTTON_RIGHT)
#define FACE_PAIR (DPAD | GAME_BUTTON_A | GAME_BUTTON_B | GAME_BUTTON_START)

struct extension_system {
  const char *extension;
  enum game_system system;
};

static const struct game_system_info systems[] = {
  {GAME_SYSTEM_NES, "nes", "nes", "NES", MEGABYTES(4), 0, 0, 1, 1,
    FACE_PAIR | GAME_BUTTON_SELECT},
  {GAME_SYSTEM_SNES, "snes", "snes", "Super Nintendo", MEGABYTES(8), 0, 0, 1, 1,
    FACE_PAIR | GAME_BUTTON_SELECT | GAME_BUTTON_X | GAME_BUTTON_Y | GAME_BUTTON_L | GAME_BUTTON_R},
  {GAME_SYSTEM_GB, "gb", "gb", "Game Boy", MEGABYTES(4), 0, 1, 1, 1,
    FACE_PAIR | GAME_BUTTON_SELECT},
  {GAME_SYSTEM_GBC, "gbc", "gbc", "Game Boy Color", MEGABYTES(4), 0, 1, 1, 1,
    FACE_PAIR | GAME_BUTTON_SELECT},
  {GAME_SYSTEM_GBA, "gba", "gba", "Game Boy Advance", MEGABYTES(32), 0, 1, 1, 1,
    FACE_PAIR | GAME_BUTTON_SELECT | GAME_BUTTON_L | GAME_BUTTON_R},
  {GAME_SYSTEM_MEGA_DRIVE, "md", "megadrive", "Mega Drive", MEGABYTES(8), 0, 0, 1, 1,
    FACE_PAIR | GAME_BUTTON_Y},
  {GAME_SYSTEM_MASTER_SYSTEM, "sms", "mastersystem", "Master System", MEGABYTES(4), 0, 0, 1, 1,
    DPAD | GAME_BUTTON_A | GAME_BUTTON_B},
  {GAME_SYSTEM_GAME_GEAR, "gg", "gamegear", "Game Gear", MEGABYTES(4), 0, 0, 1, 1, FACE_PAIR},
  {GAME_SYSTEM_PLAYSTATION, "ps1", "ps1", "PlayStation", MEGABYTES(1024), 1, 0, 0, 0,
    FACE_PAIR | GAME_BUTTON_SELECT | GAME_BUTTON_X | GAME_BUTTON_Y | GAME_BUTTON_L |
    GAME_BUTTON_R | GAME_BUTTON_L2 | GAME_BUTTON_R2},
  {GAME_SYSTEM_ATARI_2600, "a26", "atari2600", "Atari 2600", MEGABYTES(1), 0, 0, 1, 1,
    DPAD | GAME_BUTTON_B | GAME_BUTTON_START | GAME_BUTTON_SELECT},
};
#define SYSTEM_COUNT (sizeof systems / sizeof systems[0])

static const struct extension_system extensions[] = {
  {"nes", GAME_SYSTEM_NES}, {"gb", GAME_SYSTEM_GB}, {"gbc", GAME_SYSTEM_GB},
  {"sfc", GAME_SYSTEM_SNES}, {"smc", GAME_SYSTEM_SNES}, {"gba", GAME_SYSTEM_GBA},
  {"md", GAME_SYSTEM_MEGA_DRIVE}, {"gen", GAME_SYSTEM_MEGA_DRIVE},
  {"bin", GAME_SYSTEM_PLAYSTATION}, {"sms", GAME_SYSTEM_MASTER_SYSTEM},
  {"gg", GAME_SYSTEM_GAME_GEAR}, {"cue", GAME_SYSTEM_PLAYSTATION},
  {"chd", GAME_SYSTEM_PLAYSTATION}, {"pbp", GAME_SYSTEM_PLAYSTATION},
  {"a26", GAME_SYSTEM_ATARI_2600},
};
#define EXTENSION_COUNT (sizeof extensions / sizeof extensions[0])

static const uint8_t cd_sync[] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};

static const char *extension_of(const char *file_name);
static enum game_system system_of_extension(const char *file_name);
static enum game_system nintendo_system(const char *file_name, const uint8_t *header, size_t size);
static enum game_system sega_system(enum game_system system, const uint8_t *header, size_t size);
static enum game_system disc_system(const char *file_name, const uint8_t *header, size_t size);
static int starts_with(const uint8_t *header, size_t size, const void *magic, size_t magic_size);
static int contains_text(const uint8_t *header, size_t size, const char *text);
static int gb_header_valid(const uint8_t *header, size_t size);
static void write_left_out_note(char *out, size_t size, int (*allowed)(enum game_system));
static void hide_cue_tracks(struct game_file_entry *entries, int first, int *count);
static int entry_mentioned_by_cue(const struct game_file_entry *entries, int first, int count,
  const struct game_file_entry *track);
static void strip_tags(char *text);
static void tidy_spaces(char *text);
static void copy_whole_characters(char *out, size_t size, const char *text);
static void remove_known_extension(char *text);
static int has_uppercase(const char *text);
static void capitalise_title(char *text);
static char ascii_upper(char letter);
static int is_small_word(const char *word, size_t length);
static int is_roman_numeral(const char *word, size_t length);
static int scan_folder(const char *folder, int on_usb, const char *saves,
  struct game_file_entry *out, int count, int limit);
static int read_header(const char *path, int on_usb, uint8_t *header, size_t *size, long *bytes);
static FILE *open_regular_file(const char *path, int on_usb);
static int regular_file(int descriptor);
static int regular_at(const char *path);
static int cue_leaves_folder(const char *folder, const char *cue_path);
static int cue_track_name(char *line, const char **name);
static void remove_saves(const char *saves, const char *game_path);
static int remove_cue_tracks(const char *folder, const char *cue_path);

const struct game_system_info *game_system_info(enum game_system system) {
  for (size_t i = 0; i < SYSTEM_COUNT; i++) {
    if (systems[i].system == system) return &systems[i];
  }
  return NULL;
}

int game_system_fills(enum game_system system) {
  const struct game_system_info *info = game_system_info(system);
  return info && info->fills;
}

int game_system_second_player(enum game_system system) {
  return system == GAME_SYSTEM_NES || system == GAME_SYSTEM_SNES ||
    system == GAME_SYSTEM_MEGA_DRIVE || system == GAME_SYSTEM_MASTER_SYSTEM ||
    system == GAME_SYSTEM_PLAYSTATION || system == GAME_SYSTEM_ATARI_2600;
}

int game_system_has_backdrop(enum game_system system) {
  const struct game_system_info *info = game_system_info(system);
  return info && info->backdrop;
}

void game_fill_note(char *out, size_t size) {
  write_left_out_note(out, size, game_system_fills);
}

void game_backdrop_note(char *out, size_t size) {
  write_left_out_note(out, size, game_system_has_backdrop);
}

enum game_system game_system_from_flag(const char *flag) {
  for (size_t i = 0; flag && i < SYSTEM_COUNT; i++) {
    if (!strcmp(systems[i].flag, flag)) return systems[i].system;
  }
  return GAME_SYSTEM_NONE;
}

int game_system_order(enum game_system system) {
  for (size_t i = 0; i < SYSTEM_COUNT; i++) {
    if (systems[i].system == system) return (int)i;
  }
  return (int)SYSTEM_COUNT;
}

void game_status_json(enum game_system system, int paused, char *out, size_t size) {
  const struct game_system_info *info = game_system_info(system);
  if (!info) {
    snprintf(out, size, "null");
    return;
  }
  snprintf(out, size, "{\"system\":\"%s\",\"paused\":%s}", info->layout,
    paused ? "true" : "false");
}

long game_file_bytes_limit(const char *file_name) {
  const struct game_system_info *info = game_system_info(system_of_extension(file_name));
  return info ? info->bytes_limit : 0;
}

int game_file_is_cue_track(const char *folder, const char *file_name) {
  if (strcasecmp(extension_of(file_name), "bin")) return 0;
  struct folder_reader *directory = folder_open(folder);
  if (!directory) return 0;
  int mentioned = 0;
  struct folder_entry entry;
  while (!mentioned && folder_next(directory, &entry) > 0) {
    if (strcasecmp(extension_of(entry.name), "cue")) continue;
    char cue[GAME_PATH_LIMIT * 2];
    snprintf(cue, sizeof cue, "%s/%s", folder, entry.name);
    mentioned = game_file_cue_mentions(cue, file_name);
  }
  folder_close(directory);
  return mentioned;
}

int game_file_cue_mentions(const char *cue_path, const char *file_name) {
  FILE *file = fopen(cue_path, "rb");
  if (!file) return 0;
  char text[CUE_TEXT_LIMIT + 1];
  const size_t size = fread(text, 1, CUE_TEXT_LIMIT, file);
  fclose(file);
  text[size] = 0;
  const size_t length = strlen(file_name);
  for (const char *at = strstr(text, file_name); at; at = strstr(at + 1, file_name)) {
    const int quoted_before = at > text && (at[-1] == '"' || at[-1] == ' ');
    const int quoted_after = at[length] == '"' || at[length] == ' ';
    if (quoted_before && quoted_after) return 1;
  }
  return 0;
}

enum game_system game_file_system(const char *file_name, const uint8_t *header, size_t size) {
  const enum game_system system = system_of_extension(file_name);
  if (system == GAME_SYSTEM_NES || system == GAME_SYSTEM_GB || system == GAME_SYSTEM_GBA) {
    return nintendo_system(file_name, header, size);
  }
  if (system == GAME_SYSTEM_PLAYSTATION) return disc_system(file_name, header, size);
  if (system == GAME_SYSTEM_MEGA_DRIVE) return sega_system(system, header, size);
  return size ? system : GAME_SYSTEM_NONE;
}

int game_file_name_allowed(const char *file_name) {
  const size_t length = strlen(file_name);
  if (!length || length >= GAME_NAME_LIMIT || file_name[0] == '.') return 0;
  for (size_t i = 0; i < length; i++) {
    const unsigned char c = (unsigned char)file_name[i];
    const int plain = isalnum(c) || strchr(" ._-()[]!&',+", c);
    if (!plain) return 0;
  }
  return system_of_extension(file_name) != GAME_SYSTEM_NONE;
}

void game_file_display_name(const char *file_name, char *out, size_t size) {
  if (!size) return;
  char text[GAME_NAME_LIMIT];
  copy_whole_characters(text, sizeof text, file_name);
  remove_known_extension(text);
  char fallback[GAME_NAME_LIMIT];
  snprintf(fallback, sizeof fallback, "%s", text);
  strip_tags(text);
  tidy_spaces(text);
  const int file_style = !strchr(text, ' ') && !has_uppercase(text);
  for (char *at = text; *at; at++) {
    if (*at == '_' || (file_style && *at == '-')) *at = ' ';
  }
  tidy_spaces(text);
  if (!has_uppercase(text)) capitalise_title(text);
  copy_whole_characters(out, size, text[0] ? text : fallback[0] ? fallback : file_name);
}

void game_file_save_path(const char *game_path, const char *saves, const char *suffix, char *out,
  size_t size) {
  const char *slash = strrchr(game_path, '/');
  const char *base = slash ? slash + 1 : game_path;
  snprintf(out, size, "%s/%s.%s", saves, base, suffix);
}

int game_file_clear_progress(const char *saves, const char *file_name) {
  if (!game_file_name_allowed(file_name)) return -1;
  remove_saves(saves, file_name);
  return 0;
}

int game_file_delete(const char *folder, const char *saves, const char *file_name) {
  if (!game_file_name_allowed(file_name)) return -1;
  char target[GAME_PATH_LIMIT];
  snprintf(target, sizeof target, "%s/%s", folder, file_name);
  if (access(target, F_OK)) return GAME_FILE_MISSING;
  const int is_cue = !strcasecmp(extension_of(file_name), "cue");
  if (is_cue && remove_cue_tracks(folder, target)) return GAME_FILE_FOLDER_UNREAD;
  if (unlink(target)) return GAME_FILE_MISSING;
  remove_saves(saves, target);
  return 0;
}

int game_file_compare(const void *one, const void *other) {
  const struct game_file_entry *first = one;
  const struct game_file_entry *second = other;
  const int by_system = game_system_order(first->system) - game_system_order(second->system);
  if (by_system) return by_system;
  const int by_name = strcasecmp(first->name, second->name);
  return by_name ? by_name : first->on_usb - second->on_usb;
}

int game_files_scan(const char *const *folders, const int *on_usb, int folder_count,
  const char *saves, struct game_file_entry *out, int limit) {
  int count = 0;
  for (int i = 0; i < folder_count && count < limit; i++) {
    count = scan_folder(folders[i], on_usb[i], saves, out, count, limit);
  }
  qsort(out, (size_t)count, sizeof out[0], game_file_compare);
  return count;
}

static const char *extension_of(const char *file_name) {
  const char *dot = strrchr(file_name, '.');
  return dot ? dot + 1 : "";
}

static enum game_system system_of_extension(const char *file_name) {
  const char *extension = extension_of(file_name);
  for (size_t i = 0; i < EXTENSION_COUNT; i++) {
    if (!strcasecmp(extension, extensions[i].extension)) return extensions[i].system;
  }
  return GAME_SYSTEM_NONE;
}

static enum game_system nintendo_system(const char *file_name, const uint8_t *header, size_t size) {
  const enum game_system system = system_of_extension(file_name);
  if (system == GAME_SYSTEM_NES) {
    return starts_with(header, size, NES_MAGIC, NES_MAGIC_BYTES) ? system : GAME_SYSTEM_NONE;
  }
  if (system == GAME_SYSTEM_GBA) {
    const int fixed = size > GBA_FIXED_VALUE_AT && header[GBA_FIXED_VALUE_AT] == GBA_FIXED_VALUE;
    return fixed ? system : GAME_SYSTEM_NONE;
  }
  if (!gb_header_valid(header, size)) return GAME_SYSTEM_NONE;
  return header[GB_COLOUR_FLAG] & GB_COLOUR_SUPPORTED ? GAME_SYSTEM_GBC : GAME_SYSTEM_GB;
}

static enum game_system sega_system(enum game_system system, const uint8_t *header, size_t size) {
  const size_t name_length = strlen(MEGA_DRIVE_NAME);
  for (size_t at = MEGA_DRIVE_NAME_AT; at <= MEGA_DRIVE_NAME_AT + 1; at++) {
    const int fits = size >= at + name_length;
    if (fits && !memcmp(header + at, MEGA_DRIVE_NAME, name_length)) return system;
  }
  return GAME_SYSTEM_NONE;
}

static enum game_system disc_system(const char *file_name, const uint8_t *header, size_t size) {
  const char *extension = extension_of(file_name);
  if (!strcasecmp(extension, "chd")) {
    const int chd = starts_with(header, size, CHD_MAGIC, strlen(CHD_MAGIC));
    return chd ? GAME_SYSTEM_PLAYSTATION : GAME_SYSTEM_NONE;
  }
  if (!strcasecmp(extension, "pbp")) {
    const int pbp = starts_with(header, size, PBP_MAGIC, sizeof PBP_MAGIC - 1);
    return pbp ? GAME_SYSTEM_PLAYSTATION : GAME_SYSTEM_NONE;
  }
  if (!strcasecmp(extension, "cue")) {
    const int cue = contains_text(header, size, "FILE") && contains_text(header, size, "TRACK");
    return cue ? GAME_SYSTEM_PLAYSTATION : GAME_SYSTEM_NONE;
  }
  if (sega_system(GAME_SYSTEM_MEGA_DRIVE, header, size)) return GAME_SYSTEM_MEGA_DRIVE;
  const int disc = starts_with(header, size, cd_sync, sizeof cd_sync);
  return disc ? GAME_SYSTEM_PLAYSTATION : GAME_SYSTEM_NONE;
}

static int starts_with(const uint8_t *header, size_t size, const void *magic, size_t magic_size) {
  return size >= magic_size && !memcmp(header, magic, magic_size);
}

static int contains_text(const uint8_t *header, size_t size, const char *text) {
  const size_t length = strlen(text);
  for (size_t at = 0; at + length <= size; at++) {
    if (!strncasecmp((const char *)header + at, text, length)) return 1;
  }
  return 0;
}

static int gb_header_valid(const uint8_t *header, size_t size) {
  if (size < GAME_HEADER_BYTES) return 0;
  uint8_t sum = 0;
  for (int i = GB_TITLE_START; i <= GB_CHECKSUM_END; i++) sum = (uint8_t)(sum - header[i] - 1);
  return sum == header[GB_CHECKSUM];
}

static void strip_tags(char *text) {
  char *write = text;
  int depth = 0;
  for (const char *read = text; *read; read++) {
    if (*read == '(' || *read == '[') depth++;
    else if ((*read == ')' || *read == ']') && depth > 0) depth--;
    else if (!depth) *write++ = *read;
  }
  *write = 0;
}

static void tidy_spaces(char *text) {
  char *write = text;
  int space = 1;
  for (const char *read = text; *read; read++) {
    const int is_space = *read == ' ';
    if (is_space && space) continue;
    *write++ = *read;
    space = is_space;
  }
  if (write > text && write[-1] == ' ') write--;
  *write = 0;
}

static void copy_whole_characters(char *out, size_t size, const char *text) {
  size_t length = strlen(text);
  if (length >= size) {
    length = size - 1;
    while (length && ((unsigned char)text[length] & 0xc0) == 0x80) length--;
  }
  memcpy(out, text, length);
  out[length] = 0;
}

static void remove_known_extension(char *text) {
  char *dot = strrchr(text, '.');
  if (dot && dot != text && system_of_extension(text) != GAME_SYSTEM_NONE) *dot = 0;
}

static int has_uppercase(const char *text) {
  for (const char *at = text; *at; at++) {
    if (*at >= 'A' && *at <= 'Z') return 1;
  }
  return 0;
}

static void capitalise_title(char *text) {
  const char *last_word = strrchr(text, ' ');
  last_word = last_word ? last_word + 1 : text;
  char *word = text;
  while (*word) {
    const size_t length = strcspn(word, " ");
    const int edge = word == text || word == last_word;
    if (is_roman_numeral(word, length)) {
      for (size_t i = 0; i < length; i++) word[i] = ascii_upper(word[i]);
    } else if (edge || !is_small_word(word, length)) {
      word[0] = ascii_upper(word[0]);
    }
    word += length;
    if (*word == ' ') word++;
  }
}

static char ascii_upper(char letter) {
  return letter >= 'a' && letter <= 'z' ? (char)(letter - 'a' + 'A') : letter;
}

static int is_small_word(const char *word, size_t length) {
  static const char *const small_words[] = {"a", "an", "and", "of", "the", "to", "in", "on", "at",
    "for", "or", "vs"};
  for (size_t i = 0; i < sizeof small_words / sizeof small_words[0]; i++) {
    if (strlen(small_words[i]) == length && !strncmp(word, small_words[i], length)) return 1;
  }
  return 0;
}

static int is_roman_numeral(const char *word, size_t length) {
  static const char *const numerals[] = {"i", "ii", "iii", "iv", "v", "vi", "vii", "viii", "ix",
    "x"};
  for (size_t i = 0; i < sizeof numerals / sizeof numerals[0]; i++) {
    if (strlen(numerals[i]) == length && !strncmp(word, numerals[i], length)) return 1;
  }
  return 0;
}

static int scan_folder(const char *folder, int on_usb, const char *saves,
  struct game_file_entry *out, int count, int limit) {
  struct folder_reader *directory = folder_open(folder);
  if (!directory) return count;
  const int first = count;
  struct folder_entry entry;
  while (count < limit && folder_next(directory, &entry) > 0) {
    if (!game_file_name_allowed(entry.name)) continue;
    struct game_file_entry *found = &out[count];
    memset(found, 0, sizeof *found);
    const int length = snprintf(found->path, sizeof found->path, "%s/%s", folder, entry.name);
    if (length < 0 || length >= (int)sizeof found->path) continue;
    uint8_t header[GAME_HEADER_BYTES];
    size_t size = 0;
    long bytes = 0;
    if (read_header(found->path, on_usb, header, &size, &bytes)) continue;
    found->system = game_file_system(entry.name, header, size);
    if (found->system == GAME_SYSTEM_NONE) continue;
    if (bytes > game_system_info(found->system)->bytes_limit) continue;
    const int cue = !strcasecmp(extension_of(entry.name), "cue");
    if (on_usb && cue && cue_leaves_folder(folder, found->path)) continue;
    game_file_display_name(entry.name, found->name, sizeof found->name);
    found->on_usb = on_usb;
    char save[GAME_PATH_LIMIT * 2];
    static const char *const suffixes[] = {GAME_SAVE_SUFFIXES};
    found->saved = found->progress = 0;
    for (size_t i = 0; i < sizeof suffixes / sizeof suffixes[0]; i++) {
      game_file_save_path(found->path, saves, suffixes[i], save, sizeof save);
      if (access(save, F_OK)) continue;
      found->saved = !strcmp(suffixes[i], "state");
      found->progress = 1;
      break;
    }
    count++;
  }
  folder_close(directory);
  hide_cue_tracks(out, first, &count);
  return count;
}

static void hide_cue_tracks(struct game_file_entry *entries, int first, int *count) {
  int kept = first;
  for (int i = first; i < *count; i++) {
    if (entry_mentioned_by_cue(entries, first, *count, &entries[i])) continue;
    if (kept != i) entries[kept] = entries[i];
    kept++;
  }
  *count = kept;
}

static int entry_mentioned_by_cue(const struct game_file_entry *entries, int first, int count,
  const struct game_file_entry *track) {
  if (track->system != GAME_SYSTEM_PLAYSTATION || strcasecmp(extension_of(track->path), "bin")) {
    return 0;
  }
  const char *slash = strrchr(track->path, '/');
  const char *file_name = slash ? slash + 1 : track->path;
  for (int i = first; i < count; i++) {
    const int cue = !strcasecmp(extension_of(entries[i].path), "cue");
    if (cue && game_file_cue_mentions(entries[i].path, file_name)) return 1;
  }
  return 0;
}

static int read_header(const char *path, int on_usb, uint8_t *header, size_t *size, long *bytes) {
  FILE *file = open_regular_file(path, on_usb);
  if (!file) return 1;
  *size = fread(header, 1, GAME_HEADER_BYTES, file);
  const int seek_failed = fseek(file, 0, SEEK_END);
  *bytes = seek_failed ? -1 : ftell(file);
  fclose(file);
  return seek_failed || *bytes < 0;
}

static FILE *open_regular_file(const char *path, int on_usb) {
  if (on_usb && !regular_at(path)) return NULL;
  const int links = on_usb ? O_NOFOLLOW : 0;
  const int descriptor = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | links);
  if (descriptor < 0) return NULL;
  FILE *file = regular_file(descriptor) ? fdopen(descriptor, "rb") : NULL;
  if (!file) close(descriptor);
  return file;
}

#if defined(__linux__) && defined(SYS_fstat64)
static int regular_file(int descriptor) {
  struct stat64 status;
  return !syscall(SYS_fstat64, descriptor, &status) && S_ISREG(status.st_mode);
}

static int regular_at(const char *path) {
  struct stat64 status;
  return !syscall(SYS_lstat64, path, &status) && S_ISREG(status.st_mode);
}
#else
static int regular_file(int descriptor) {
  struct stat status;
  return !fstat(descriptor, &status) && S_ISREG(status.st_mode);
}

static int regular_at(const char *path) {
  struct stat status;
  return !lstat(path, &status) && S_ISREG(status.st_mode);
}
#endif

static int cue_leaves_folder(const char *folder, const char *cue_path) {
  FILE *file = open_regular_file(cue_path, 1);
  if (!file) return 1;
  char line[CUE_LINE_LIMIT];
  int leaves = 0;
  while (!leaves && fgets(line, sizeof line, file)) {
    const char *name = NULL;
    const int whole = strchr(line, '\n') || feof(file);
    if (!whole) leaves = 1;
    else if (!cue_track_name(line, &name)) continue;
    else if (strpbrk(name, "/\\")) leaves = 1;
    else {
      char path[GAME_PATH_LIMIT + CUE_LINE_LIMIT];
      snprintf(path, sizeof path, "%s/%s", folder, name);
      errno = 0;
      FILE *track = open_regular_file(path, 1);
      leaves = !track && errno != ENOENT;
      if (track) fclose(track);
    }
  }
  fclose(file);
  return leaves;
}

static int cue_track_name(char *line, const char **name) {
  char *at = line + strspn(line, " \t\xef\xbb\xbf");
  if (strncasecmp(at, "FILE", 4) || !strchr(" \t\"", at[4]) || !at[4]) return 0;
  at += 4 + strspn(at + 4, " \t");
  const int quoted = *at == '"';
  if (quoted) at++;
  at[strcspn(at, quoted ? "\"\r\n" : " \t\r\n")] = 0;
  *name = at;
  return 1;
}

static int remove_cue_tracks(const char *folder, const char *cue_path) {
  struct folder_reader *directory = folder_open(folder);
  if (!directory) return -1;
  struct folder_entry entry;
  int found;
  while ((found = folder_next(directory, &entry)) > 0) {
    const int track = !strcasecmp(extension_of(entry.name), "bin") &&
      game_file_name_allowed(entry.name) && game_file_cue_mentions(cue_path, entry.name);
    if (!track) continue;
    char path[GAME_PATH_LIMIT * 2];
    snprintf(path, sizeof path, "%s/%s", folder, entry.name);
    unlink(path);
  }
  folder_close(directory);
  return found;
}

static void remove_saves(const char *saves, const char *game_path) {
  static const char *const suffixes[] = {GAME_SAVE_SUFFIXES};
  for (size_t i = 0; i < sizeof suffixes / sizeof suffixes[0]; i++) {
    char path[GAME_PATH_LIMIT * 2];
    game_file_save_path(game_path, saves, suffixes[i], path, sizeof path);
    unlink(path);
  }
}

static void write_left_out_note(char *out, size_t size, int (*allowed)(enum game_system)) {
  const char *left_out[SYSTEM_COUNT];
  size_t count = 0;
  for (size_t i = 0; i < SYSTEM_COUNT; i++) {
    if (!allowed(systems[i].system)) left_out[count++] = systems[i].name;
  }
  size_t used = 0;
  out[0] = 0;
  for (size_t i = 0; i < count && used < size; i++) {
    const char *joiner = !i ? "Does not apply to " : i + 1 == count ? " or " : ", ";
    const int wrote = snprintf(out + used, size - used, "%s%s", joiner, left_out[i]);
    if (wrote < 0) return;
    used += (size_t)wrote;
  }
  if (count && used + 1 < size) snprintf(out + used, size - used, " games.");
}

enum game_system game_file_extension_system(const char *name) {
  return system_of_extension(name);
}

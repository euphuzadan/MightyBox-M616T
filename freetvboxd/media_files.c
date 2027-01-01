#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "folder_reader.h"
#include "media_files.h"

#define ROWS_READ_LIMIT 40000
#define FIRST_ROOM 64
#define COMBINING_FIRST 0x300
#define COMBINING_LAST 0x36f
#define LATIN_FIRST 0xc0
#define LATIN_LAST 0xff
#define REPLACEMENT "\xef\xbf\xbd"

#ifdef __linux__
#define LARGE_FILE O_LARGEFILE
#else
#define LARGE_FILE 0
#endif

struct facts {
  int folder;
  int regular;
  int64_t bytes;
  int64_t modified;
};

struct extension_kind {
  const char *extension;
  enum media_kind kind;
};

static const struct extension_kind extensions[] = {
  {"mp4", MEDIA_VIDEO}, {"m4v", MEDIA_VIDEO}, {"mkv", MEDIA_VIDEO}, {"avi", MEDIA_VIDEO},
  {"mov", MEDIA_VIDEO}, {"ts", MEDIA_VIDEO}, {"m2ts", MEDIA_VIDEO}, {"mts", MEDIA_VIDEO},
  {"mpg", MEDIA_VIDEO}, {"mpeg", MEDIA_VIDEO}, {"vob", MEDIA_VIDEO}, {"webm", MEDIA_VIDEO},
  {"wmv", MEDIA_VIDEO}, {"flv", MEDIA_VIDEO}, {"3gp", MEDIA_VIDEO}, {"divx", MEDIA_VIDEO},
  {"mp3", MEDIA_MUSIC}, {"m4a", MEDIA_MUSIC}, {"aac", MEDIA_MUSIC}, {"flac", MEDIA_MUSIC},
  {"ogg", MEDIA_MUSIC}, {"oga", MEDIA_MUSIC}, {"opus", MEDIA_MUSIC}, {"wav", MEDIA_MUSIC},
  {"wma", MEDIA_MUSIC}, {"ac3", MEDIA_MUSIC},
  {"jpg", MEDIA_PHOTO}, {"jpeg", MEDIA_PHOTO}, {"png", MEDIA_PHOTO},
};
#define EXTENSION_COUNT (sizeof extensions / sizeof extensions[0])

static const char *const hidden_folders[] = {
  "System Volume Information", "$RECYCLE.BIN", "RECYCLER", "LOST.DIR", "lost+found",
  "FOUND.000",
};
#define HIDDEN_COUNT (sizeof hidden_folders / sizeof hidden_folders[0])

static const char plain_latin[] =
  "aaaaaaaceeeeiiiidnooooo\xd7ouuuuytsaaaaaaaceeeeiiiidnooooo\xf7ouuuuyty";

static int open_mount(const char *mount);
static int open_below(int folder, const char *path, int flags, int *failed_with);
static int regular_below(int folder, const char *name);
static enum media_answer answer_of(int error);
static enum media_answer read_rows(struct folder_reader *rows, int top,
  struct media_listing *listing);
static int add_entry(struct media_listing *listing, int *room, const char *name,
  const struct facts *facts, enum media_kind kind);
static int hidden(const char *name);
static int read_facts(int folder, const char *name, struct facts *facts);
static int facts_of(int file, struct facts *facts);
static int by_name(const void *one, const void *other);
static int by_newest(const void *one, const void *other);
static int by_size(const void *one, const void *other);
static int compare_shown(const struct media_entry *one, const struct media_entry *other);
static int folders_first(const struct media_entry *one, const struct media_entry *other);
static uint32_t next_letter(const unsigned char **at);
static uint32_t fold(uint32_t letter);
static int read_character(const unsigned char *at, uint32_t *letter);
static int compare_numbers(const unsigned char **one, const unsigned char **other);

enum media_kind media_kind_of(const char *name) {
  const char *dot = strrchr(name, '.');
  for (size_t i = 0; dot && dot != name && i < EXTENSION_COUNT; i++) {
    if (!strcasecmp(dot + 1, extensions[i].extension)) return extensions[i].kind;
  }
  return MEDIA_OTHER;
}

enum media_answer media_files_list(const char *mount, const char *folder, enum media_order order,
  struct media_listing *listing) {
  memset(listing, 0, sizeof *listing);
  if (!media_path_allowed(folder)) return MEDIA_NOT_FOUND;
  const int top = open_mount(mount);
  if (top < 0) return MEDIA_GONE;
  int error = 0;
  const int opened = open_below(top, folder, O_DIRECTORY, &error);
  close(top);
  if (opened < 0) return answer_of(error);
  struct folder_reader *rows = folder_open_descriptor(opened);
  if (!rows) {
    close(opened);
    return MEDIA_NO_MEMORY;
  }
  const enum media_answer answer = read_rows(rows, !folder[0], listing);
  folder_close(rows);
  if (answer != MEDIA_OK) {
    media_listing_free(listing);
    return answer;
  }
  media_listing_sort(listing, order);
  return MEDIA_OK;
}

void media_listing_sort(struct media_listing *listing, enum media_order order) {
  static int (*const orders[])(const void *, const void *) = {by_name, by_newest, by_size};
  if (!listing->count) return;
  qsort(listing->entries, (size_t)listing->count, sizeof listing->entries[0], orders[order]);
}

void media_listing_free(struct media_listing *listing) {
  for (int i = 0; i < listing->count; i++) {
    free(listing->entries[i].name);
    free(listing->entries[i].title);
    free(listing->entries[i].artist);
    free(listing->entries[i].album);
  }
  free(listing->entries);
  memset(listing, 0, sizeof *listing);
}

enum media_answer media_files_open(const char *mount, const char *path, int *file,
  int64_t *bytes) {
  if (!path[0] || !media_path_allowed(path)) return MEDIA_NOT_FOUND;
  const int top = open_mount(mount);
  if (top < 0) return MEDIA_GONE;
  int error = 0;
  const int opened = open_below(top, path, O_NONBLOCK | LARGE_FILE, &error);
  close(top);
  if (opened < 0) return answer_of(error);
  struct facts facts;
  if (facts_of(opened, &facts) || !facts.regular) {
    close(opened);
    return MEDIA_NOT_FOUND;
  }
  *file = opened;
  *bytes = facts.bytes;
  return MEDIA_OK;
}

int media_name_compare(const char *one, const char *other) {
  const unsigned char *left = (const unsigned char *)one;
  const unsigned char *right = (const unsigned char *)other;
  while (*left && *right) {
    if (isdigit(*left) && isdigit(*right)) {
      const int difference = compare_numbers(&left, &right);
      if (difference) return difference;
      continue;
    }
    const uint32_t first = next_letter(&left);
    const uint32_t second = next_letter(&right);
    if (first != second) return first < second ? -1 : 1;
  }
  if (*left || *right) return *left ? 1 : -1;
  return strcmp(one, other);
}

void media_shown_name(const char *name, char *out, size_t size) {
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)name; *at;) {
    uint32_t letter = 0;
    const int bytes = read_character(at, &letter);
    const int control = letter < 0x20 || letter == 0x7f;
    const char *from = bytes && !control ? (const char *)at : REPLACEMENT;
    const size_t needed = bytes && !control ? (size_t)bytes : strlen(REPLACEMENT);
    if (used + needed >= size) break;
    memcpy(out + used, from, needed);
    used += needed;
    at += bytes ? bytes : 1;
  }
  if (size) out[used] = 0;
}

int media_path_allowed(const char *path) {
  if (path[0] == '/' || strlen(path) >= MEDIA_PATH_LIMIT) return 0;
  while (*path) {
    const size_t length = strcspn(path, "/");
    if (!length || length >= MEDIA_NAME_LIMIT || path[0] == '.') return 0;
    path += length;
    if (*path && !*++path) return 0;
  }
  return 1;
}

static int open_mount(const char *mount) {
  return open(mount, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
}

static int open_below(int folder, const char *path, int flags, int *failed_with) {
  int at = dup(folder);
  if (at >= 0) fcntl(at, F_SETFD, FD_CLOEXEC);
  while (at >= 0 && *path) {
    char name[MEDIA_NAME_LIMIT];
    const size_t length = strcspn(path, "/");
    memcpy(name, path, length);
    name[length] = 0;
    path += length + (path[length] == '/');
    if (!*path && !(flags & O_DIRECTORY) && !regular_below(at, name)) {
      *failed_with = errno;
      close(at);
      return -1;
    }
    const int next = openat(at, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC |
      (*path ? O_DIRECTORY : flags));
    *failed_with = errno;
    close(at);
    at = next;
  }
  return at;
}

static int regular_below(int folder, const char *name) {
  struct facts facts;
  if (read_facts(folder, name, &facts)) return 0;
  errno = ENOENT;
  return facts.regular;
}

static enum media_answer answer_of(int error) {
  if (error == EIO || error == ENODEV || error == ENXIO || error == ENOTCONN) return MEDIA_GONE;
  if (error == ENOENT || error == ENOTDIR || error == ELOOP) return MEDIA_NOT_FOUND;
  return error == ENOMEM ? MEDIA_NO_MEMORY : MEDIA_UNREADABLE;
}

static enum media_answer read_rows(struct folder_reader *rows, int top,
  struct media_listing *listing) {
  int room = 0;
  for (int count = 0; ; count++) {
    struct folder_entry row;
    const int found = folder_next(rows, &row);
    if (found <= 0) return found ? answer_of(errno) : MEDIA_OK;
    if (hidden(row.name)) continue;
    const enum media_kind kind = media_kind_of(row.name);
    if (kind == MEDIA_OTHER && row.type == DT_REG) continue;
    struct facts facts;
    if (read_facts(folder_descriptor(rows), row.name, &facts)) {
      if (errno == EIO || errno == ENODEV) return MEDIA_GONE;
      continue;
    }
    if (top && facts.folder && !strcasecmp(row.name, MEDIA_GAMES_FOLDER)) {
      listing->has_games = 1;
      continue;
    }
    if (!facts.folder && (!facts.regular || kind == MEDIA_OTHER)) continue;
    if (listing->count == MEDIA_LIST_LIMIT || count >= ROWS_READ_LIMIT) {
      listing->more = 1;
      return MEDIA_OK;
    }
    if (add_entry(listing, &room, row.name, &facts, kind)) return MEDIA_NO_MEMORY;
  }
}

static int add_entry(struct media_listing *listing, int *room, const char *name,
  const struct facts *facts, enum media_kind kind) {
  if (listing->count == *room) {
    const int wanted = *room ? *room * 2 : FIRST_ROOM;
    struct media_entry *grown = realloc(listing->entries, (size_t)wanted * sizeof *grown);
    if (!grown) return -1;
    listing->entries = grown;
    *room = wanted;
  }
  struct media_entry *entry = &listing->entries[listing->count];
  memset(entry, 0, sizeof *entry);
  entry->children = -1;
  entry->name = strdup(name);
  if (!entry->name) return -1;
  entry->kind = facts->folder ? MEDIA_FOLDER : kind;
  entry->bytes = facts->folder ? 0 : facts->bytes;
  entry->modified = facts->modified;
  listing->count++;
  return 0;
}

static int hidden(const char *name) {
  if (name[0] == '.') return 1;
  for (size_t i = 0; i < HIDDEN_COUNT; i++) if (!strcasecmp(name, hidden_folders[i])) return 1;
  return 0;
}

#if defined(__linux__) && defined(SYS_fstatat64) && defined(SYS_fstat64)
static int read_facts(int folder, const char *name, struct facts *facts) {
  struct stat64 status;
  if (syscall(SYS_fstatat64, folder, name, &status, AT_SYMLINK_NOFOLLOW)) return -1;
  *facts = (struct facts){S_ISDIR(status.st_mode), S_ISREG(status.st_mode), status.st_size,
    status.st_mtim.tv_sec};
  return 0;
}

static int facts_of(int file, struct facts *facts) {
  struct stat64 status;
  if (syscall(SYS_fstat64, file, &status)) return -1;
  *facts = (struct facts){S_ISDIR(status.st_mode), S_ISREG(status.st_mode), status.st_size,
    status.st_mtim.tv_sec};
  return 0;
}
#else
static int read_facts(int folder, const char *name, struct facts *facts) {
  struct stat status;
  if (fstatat(folder, name, &status, AT_SYMLINK_NOFOLLOW)) return -1;
  *facts = (struct facts){S_ISDIR(status.st_mode), S_ISREG(status.st_mode), status.st_size,
    status.st_mtime};
  return 0;
}

static int facts_of(int file, struct facts *facts) {
  struct stat status;
  if (fstat(file, &status)) return -1;
  *facts = (struct facts){S_ISDIR(status.st_mode), S_ISREG(status.st_mode), status.st_size,
    status.st_mtime};
  return 0;
}
#endif

static int by_name(const void *one, const void *other) {
  const struct media_entry *first = one;
  const struct media_entry *second = other;
  const int folders = folders_first(first, second);
  return folders ? folders : compare_shown(first, second);
}

static int by_newest(const void *one, const void *other) {
  const struct media_entry *first = one;
  const struct media_entry *second = other;
  const int folders = folders_first(first, second);
  if (folders) return folders;
  if (first->modified != second->modified) return first->modified > second->modified ? -1 : 1;
  return compare_shown(first, second);
}

static int by_size(const void *one, const void *other) {
  const struct media_entry *first = one;
  const struct media_entry *second = other;
  const int folders = folders_first(first, second);
  if (folders) return folders;
  if (first->bytes != second->bytes) return first->bytes > second->bytes ? -1 : 1;
  return compare_shown(first, second);
}

static int compare_shown(const struct media_entry *one, const struct media_entry *other) {
  return media_name_compare(one->title ? one->title : one->name,
    other->title ? other->title : other->name);
}

static int folders_first(const struct media_entry *one, const struct media_entry *other) {
  return (other->kind == MEDIA_FOLDER) - (one->kind == MEDIA_FOLDER);
}

static uint32_t next_letter(const unsigned char **at) {
  uint32_t letter = 0;
  const int bytes = read_character(*at, &letter);
  if (!bytes) letter = **at;
  *at += bytes ? bytes : 1;
  uint32_t mark = 0;
  int mark_bytes = read_character(*at, &mark);
  while (mark_bytes && mark >= COMBINING_FIRST && mark <= COMBINING_LAST) {
    *at += mark_bytes;
    mark_bytes = read_character(*at, &mark);
  }
  return fold(letter);
}

static uint32_t fold(uint32_t letter) {
  if (letter < 0x80) return (uint32_t)tolower((int)letter);
  if (letter < LATIN_FIRST || letter > LATIN_LAST) return letter;
  return (unsigned char)plain_latin[letter - LATIN_FIRST];
}

static int read_character(const unsigned char *at, uint32_t *letter) {
  const unsigned char first = at[0];
  *letter = first;
  if (first < 0x80) return first ? 1 : 0;
  const int bytes = first >= 0xc2 && first < 0xe0 ? 2
    : first >= 0xe0 && first < 0xf0 ? 3
    : first >= 0xf0 && first < 0xf5 ? 4 : 0;
  uint32_t value = bytes ? first & (0xffu >> (bytes + 1)) : 0;
  for (int i = 1; i < bytes; i++) {
    if ((at[i] & 0xc0) != 0x80) return 0;
    value = value << 6 | (at[i] & 0x3f);
  }
  const int wrong = (bytes == 3 && (value < 0x800 || (value >= 0xd800 && value < 0xe000))) ||
    (bytes == 4 && (value < 0x10000 || value > 0x10ffff));
  if (!bytes || wrong) return 0;
  *letter = value;
  return bytes;
}

static int compare_numbers(const unsigned char **one, const unsigned char **other) {
  while (**one == '0') (*one)++;
  while (**other == '0') (*other)++;
  size_t first = 0;
  size_t second = 0;
  while (isdigit((*one)[first])) first++;
  while (isdigit((*other)[second])) second++;
  const int difference = first != second ? (first < second ? -1 : 1)
    : memcmp(*one, *other, first);
  *one += first;
  *other += second;
  return difference;
}

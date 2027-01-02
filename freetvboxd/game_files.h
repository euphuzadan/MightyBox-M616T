#ifndef FREETVBOX_GAME_FILES_H
#define FREETVBOX_GAME_FILES_H

#include <stddef.h>
#include <stdint.h>

#define GAME_FILES_DIRECTORY "/tmp/sda1/freetvbox/games/files"
#define GAME_SAVES_DIRECTORY "/tmp/sda1/freetvbox/games/saves"
#define GAME_NETWORK_SAVES_DIRECTORY "/tmp/sda1/freetvbox/games/network-saves"
#define GAME_SAVE_SUFFIXES "state", "sav", "slot1", "slot2"
#define GAME_HEADER_BYTES 0x150
#define GAME_NAME_LIMIT 96
#define GAME_PATH_LIMIT 256
#define GAME_USB_FOLDER "Games"
#define GAME_STATUS_TEXT 64

enum game_system {
  GAME_SYSTEM_NONE, GAME_SYSTEM_NES, GAME_SYSTEM_GB, GAME_SYSTEM_GBC, GAME_SYSTEM_SNES,
  GAME_SYSTEM_GBA, GAME_SYSTEM_MEGA_DRIVE, GAME_SYSTEM_MASTER_SYSTEM, GAME_SYSTEM_GAME_GEAR,
  GAME_SYSTEM_PLAYSTATION, GAME_SYSTEM_ATARI_2600, GAME_SYSTEM_COUNT,
};

struct game_system_info {
  enum game_system system;
  const char *flag;
  const char *layout;
  const char *name;
  long bytes_limit;
  int loads_from_path;
  int blends_frames;
  int fills;
  int backdrop;
  uint32_t minimum_buttons;
};

struct game_file_entry {
  char name[GAME_NAME_LIMIT];
  char path[GAME_PATH_LIMIT];
  enum game_system system;
  int on_usb;
  int saved;
  int progress;
};

const struct game_system_info *game_system_info(enum game_system system);
int game_system_fills(enum game_system system);
int game_system_has_backdrop(enum game_system system);
int game_system_second_player(enum game_system system);
void game_fill_note(char *out, size_t size);
void game_backdrop_note(char *out, size_t size);
enum game_system game_system_from_flag(const char *flag);
int game_system_order(enum game_system system);
void game_status_json(enum game_system system, int paused, char *out, size_t size);
enum game_system game_file_extension_system(const char *name);
long game_file_bytes_limit(const char *file_name);
int game_file_is_cue_track(const char *folder, const char *file_name);
int game_file_cue_mentions(const char *cue_path, const char *file_name);
enum game_system game_file_system(const char *file_name, const uint8_t *header, size_t size);
int game_file_name_allowed(const char *file_name);
void game_file_display_name(const char *file_name, char *out, size_t size);
void game_file_save_path(const char *game_path, const char *saves, const char *suffix, char *out,
  size_t size);
int game_file_clear_progress(const char *saves, const char *file_name);
#define GAME_FILE_MISSING 1
#define GAME_FILE_FOLDER_UNREAD 2
int game_file_delete(const char *folder, const char *saves, const char *file_name);
int game_file_compare(const void *one, const void *other);
int game_files_scan(const char *const *folders, const int *on_usb, int folder_count,
  const char *saves, struct game_file_entry *out, int limit);

#endif

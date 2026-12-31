#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "game_files.h"
#include "game_times.h"
#include "usb_mounts.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void make_gb_header(uint8_t *header, int colour) {
  memset(header, 0, GAME_HEADER_BYTES);
  memcpy(header + 0x134, "TESTGAME", 8);
  header[0x143] = colour ? 0x80 : 0x00;
  uint8_t sum = 0;
  for (int i = 0x134; i <= 0x14c; i++) sum = (uint8_t)(sum - header[i] - 1);
  header[0x14d] = sum;
}

static void write_file(const char *path, const uint8_t *data, size_t size) {
  FILE *file = fopen(path, "wb");
  fwrite(data, 1, size, file);
  fclose(file);
}

static void test_systems(void) {
  const uint8_t nes[16] = {'N', 'E', 'S', 0x1a, 1, 1};
  expect(game_file_system("game.nes", nes, sizeof nes) == GAME_SYSTEM_NES, "NES magic");
  expect(game_file_system("game.NES", nes, sizeof nes) == GAME_SYSTEM_NES, "extension case");
  const uint8_t not_nes[16] = {'X'};
  expect(game_file_system("game.nes", not_nes, sizeof not_nes) == GAME_SYSTEM_NONE,
    "NES without magic is refused");
  uint8_t header[GAME_HEADER_BYTES];
  make_gb_header(header, 0);
  expect(game_file_system("game.gb", header, sizeof header) == GAME_SYSTEM_GB, "Game Boy header");
  make_gb_header(header, 1);
  expect(game_file_system("game.gbc", header, sizeof header) == GAME_SYSTEM_GBC,
    "Game Boy Color flag");
  header[0x14d] ^= 0xff;
  expect(game_file_system("game.gb", header, sizeof header) == GAME_SYSTEM_NONE,
    "bad header checksum is refused");
  expect(game_file_system("game.gb", header, 100) == GAME_SYSTEM_NONE, "short file is refused");
  expect(game_file_system("game.zip", nes, sizeof nes) == GAME_SYSTEM_NONE, "zip is refused");
}

static void test_new_systems(void) {
  uint8_t header[GAME_HEADER_BYTES] = {0};
  expect(game_file_system("game.sfc", header, sizeof header) == GAME_SYSTEM_SNES, "SNES .sfc");
  expect(game_file_system("game.SMC", header, sizeof header) == GAME_SYSTEM_SNES, "SNES .smc");
  expect(game_file_system("game.sms", header, sizeof header) == GAME_SYSTEM_MASTER_SYSTEM,
    "Master System");
  expect(game_file_system("game.gg", header, sizeof header) == GAME_SYSTEM_GAME_GEAR, "Game Gear");
  expect(game_file_system("game.a26", header, sizeof header) == GAME_SYSTEM_ATARI_2600,
    "Atari 2600");
  expect(game_file_system("game.a26", header, 0) == GAME_SYSTEM_NONE, "empty file refused");
  expect(game_file_system("game.gba", header, sizeof header) == GAME_SYSTEM_NONE,
    "GBA without the fixed byte refused");
  header[0xb2] = 0x96;
  expect(game_file_system("game.gba", header, sizeof header) == GAME_SYSTEM_GBA, "GBA header");
  memset(header, 0, sizeof header);
  expect(game_file_system("game.md", header, sizeof header) == GAME_SYSTEM_NONE,
    "Mega Drive without SEGA refused");
  memcpy(header + 0x100, "SEGA MEGA DRIVE", 15);
  expect(game_file_system("game.md", header, sizeof header) == GAME_SYSTEM_MEGA_DRIVE,
    "Mega Drive .md");
  expect(game_file_system("game.gen", header, sizeof header) == GAME_SYSTEM_MEGA_DRIVE,
    "Mega Drive .gen");
  expect(game_file_system("game.bin", header, sizeof header) == GAME_SYSTEM_MEGA_DRIVE,
    "Mega Drive .bin");
  memset(header, 0, sizeof header);
  memset(header + 1, 0xff, 10);
  expect(game_file_system("track.bin", header, sizeof header) == GAME_SYSTEM_PLAYSTATION,
    "CD track .bin");
  header[5] = 0;
  expect(game_file_system("other.bin", header, sizeof header) == GAME_SYSTEM_NONE,
    "unknown .bin refused");
  const char cue[] = "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n";
  expect(game_file_system("game.cue", (const uint8_t *)cue, sizeof cue - 1) ==
    GAME_SYSTEM_PLAYSTATION, "cue sheet");
  expect(game_file_system("game.cue", (const uint8_t *)"hello", 5) == GAME_SYSTEM_NONE,
    "text that is not a cue sheet refused");
  expect(game_file_system("game.chd", (const uint8_t *)"MComprHD", 8) == GAME_SYSTEM_PLAYSTATION,
    "CHD image");
  expect(game_file_system("game.pbp", (const uint8_t *)"\0PBP", 4) == GAME_SYSTEM_PLAYSTATION,
    "PBP image");
  expect(game_file_system("game.chd", (const uint8_t *)"\0PBP", 4) == GAME_SYSTEM_NONE,
    "CHD without its magic refused");
}

static void test_system_table(void) {
  for (int system = GAME_SYSTEM_NES; system < GAME_SYSTEM_COUNT; system++) {
    const struct game_system_info *info = game_system_info((enum game_system)system);
    expect(info && info->name && info->bytes_limit > 0, "every system has an entry");
    expect(info && game_system_from_flag(info->flag) == (enum game_system)system,
      "flags round trip");
  }
  expect(game_system_info(GAME_SYSTEM_NONE) == NULL, "no entry for none");
  expect(!strcmp(game_system_info(GAME_SYSTEM_MEGA_DRIVE)->name, "Mega Drive"),
    "Australian name for the Mega Drive");
  expect(game_system_info(GAME_SYSTEM_PLAYSTATION)->loads_from_path, "PlayStation reads discs");
  expect(!game_system_info(GAME_SYSTEM_GBA)->loads_from_path, "GBA loads into memory");
  expect(game_file_bytes_limit("big.gba") == 32L * 1024 * 1024, "GBA limit");
  expect(game_file_bytes_limit("game.nes") == 4L * 1024 * 1024, "NES limit unchanged");
  expect(game_file_bytes_limit("disc.chd") > 600L * 1024 * 1024, "PlayStation discs fit");
  expect(game_file_bytes_limit("notes.txt") == 0, "other types have no limit");
  expect(game_system_order(GAME_SYSTEM_NES) < game_system_order(GAME_SYSTEM_SNES) &&
    game_system_order(GAME_SYSTEM_SNES) < game_system_order(GAME_SYSTEM_GB),
    "Nintendo consoles group in order");
  expect(game_system_info(GAME_SYSTEM_GB)->blends_frames &&
    game_system_info(GAME_SYSTEM_GBA)->blends_frames &&
    !game_system_info(GAME_SYSTEM_NES)->blends_frames &&
    !game_system_info(GAME_SYSTEM_SNES)->blends_frames, "handhelds blend frames");
}

static void test_status_json(void) {
  char text[GAME_STATUS_TEXT];
  game_status_json(GAME_SYSTEM_NONE, 0, text, sizeof text);
  expect(!strcmp(text, "null"), "no game gives null");
  game_status_json(GAME_SYSTEM_MEGA_DRIVE, 1, text, sizeof text);
  expect(!strcmp(text, "{\"system\":\"megadrive\",\"paused\":true}"), "paused Mega Drive");
  game_status_json(GAME_SYSTEM_ATARI_2600, 0, text, sizeof text);
  expect(!strcmp(text, "{\"system\":\"atari2600\",\"paused\":false}"), "running Atari");
  const char *const layouts[] = {"nes", "gb", "gbc", "snes", "gba", "megadrive", "mastersystem",
    "gamegear", "ps1", "atari2600"};
  for (int system = GAME_SYSTEM_NES; system < GAME_SYSTEM_COUNT; system++) {
    expect(!strcmp(game_system_info((enum game_system)system)->layout, layouts[system - 1]),
      "layout ids match the web gamepad layouts");
  }
}

static void test_cue_tracks(void) {
  char root[] = "/tmp/freetvbox-games-cue-test-XXXXXX";
  if (!mkdtemp(root)) {
    expect(0, "temporary folder");
    return;
  }
  char path[GAME_PATH_LIMIT * 2];
  uint8_t track[64] = {0};
  memset(track + 1, 0xff, 10);
  const char cue[] = "FILE \"Quest (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n";
  snprintf(path, sizeof path, "%s/Quest.cue", root);
  write_file(path, (const uint8_t *)cue, sizeof cue - 1);
  expect(game_file_cue_mentions(path, "Quest (Track 1).bin"), "cue names its track");
  expect(!game_file_cue_mentions(path, "Track 1).bin"), "part of a name does not count");
  snprintf(path, sizeof path, "%s/Quest (Track 1).bin", root);
  write_file(path, track, sizeof track);
  snprintf(path, sizeof path, "%s/Loose.bin", root);
  write_file(path, track, sizeof track);
  const char *folders[1] = {root};
  const int on_usb[1] = {0};
  struct game_file_entry found[8];
  const int count = game_files_scan(folders, on_usb, 1, root, found, 8);
  expect(count == 2, "the cue track is hidden");
  expect(count == 2 && !strcmp(found[0].name, "Loose") && !strcmp(found[1].name, "Quest"),
    "the cue and the loose disc show");
  expect(game_file_is_cue_track(root, "Quest (Track 1).bin"), "track belongs to a cue");
  expect(!game_file_is_cue_track(root, "Loose.bin"), "loose disc belongs to no cue");
  expect(game_file_delete(root, root, "Quest.cue") == 0, "cue deleted");
  snprintf(path, sizeof path, "%s/Quest (Track 1).bin", root);
  expect(access(path, F_OK), "its track goes with it");
  snprintf(path, sizeof path, "%s/Loose.bin", root);
  expect(!access(path, F_OK), "other discs stay");
  char command[GAME_PATH_LIMIT + 16];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) expect(0, "clean up");
}

static void test_names(void) {
  expect(game_file_name_allowed("My Game (v1.1).nes"), "plain name allowed");
  expect(!game_file_name_allowed("../escape.nes"), "slash refused");
  expect(!game_file_name_allowed(".hidden.gb"), "hidden file refused");
  expect(!game_file_name_allowed("program.exe"), "other type refused");
  expect(game_file_name_allowed("Disc (Track 1).bin") && game_file_name_allowed("a.a26") &&
    game_file_name_allowed("b.pbp"), "new types allowed");
  expect(!game_file_name_allowed("quote\".gb"), "quote refused");
  char name[GAME_NAME_LIMIT];
  game_file_display_name("Max_Pirate (World) [!].gb", name, sizeof name);
  expect(!strcmp(name, "Max Pirate"), "tags and underscores removed");
  char save[GAME_PATH_LIMIT];
  game_file_save_path("/usb/Games/a.gb", "/saves", "state", save, sizeof save);
  expect(!strcmp(save, "/saves/a.gb.state"), "save path from the file name");
}

static void expect_title(const char *file_name, const char *title) {
  char name[GAME_NAME_LIMIT];
  game_file_display_name(file_name, name, sizeof name);
  if (!strcmp(name, title)) return;
  printf("FAIL title of %s: wanted \"%s\" got \"%s\"\n", file_name, title, name);
  failures++;
}

static void test_titles(void) {
  expect_title("squishy-the-turtle.gb", "Squishy the Turtle");
  expect_title("retail-clerk-89.md", "Retail Clerk 89");
  expect_title("the-hero-iii.gba", "The Hero III");
  expect_title("hero-iv.nes", "Hero IV");
  expect_title("mix-up.nes", "Mix Up");
  expect_title("i-am-the-hero.nes", "I Am the Hero");
  expect_title("breksta's-cat.gb", "Breksta's Cat");
  expect_title("the-legend-of-the-hero.nes", "The Legend of the Hero");
  expect_title("lord-of-the.nes", "Lord of The");
  expect_title("a-game-for.nes", "A Game For");
  expect_title("robots-vs-ghosts.sms", "Robots vs Ghosts");
  expect_title("squishy-the-turtle (USA).gb", "Squishy the Turtle");
  expect_title("--foo__bar-.gb", "Foo Bar");
  expect_title("foo___bar.gb", "Foo Bar");
  expect_title("squishy_the_turtle.gb", "Squishy the Turtle");
  expect_title("Moki, the Monster Kid - GBCompo23 (World).gb",
    "Moki, the Monster Kid - GBCompo23");
  expect_title("GB-Wordyl.gb", "GB-Wordyl");
  expect_title("Tobu-Tobu-Girl.gb", "Tobu-Tobu-Girl");
  expect_title("GB-Wordyl (USA).gb", "GB-Wordyl");
  expect_title("my-cool game.gb", "My-cool Game");
  expect_title("PostBot.gb", "PostBot");
  expect_title("mGBA test.gb", "mGBA test");
  expect_title("AIRPLANZ.gb", "AIRPLANZ");
  expect_title("GB Corp..gb", "GB Corp.");
  expect_title("SquishyTheTurtle.gb", "SquishyTheTurtle");
  expect_title("CrossConnect.gb", "CrossConnect");
  expect_title("Shock_lobster.gb", "Shock lobster");
  expect_title("Thwaite (World) (V1.1) [!].nes", "Thwaite");
  expect_title("Max_Pirate (World) [!].gb", "Max Pirate");
  expect_title("max.pirate.extra.gb", "Max.pirate.extra");
  expect_title("v1.2-release.gb", "V1.2 Release");
  expect_title("game.GB", "Game");
  expect_title("(USA).gb", "(USA)");
  expect_title("(Beta) [!].nes", "(Beta) [!]");
  expect_title("_.gb", "_");
  expect_title("---.gb", "---");
  expect_title("a.gb", "A");
  expect_title("no-extension-here", "No Extension Here");
  expect_title("odd.unknown", "Odd.unknown");
  expect_title("sp\xc3\xa9" "cial-game.gb", "Sp\xc3\xa9" "cial Game");
  expect_title("\xc3\xa9tude-game.gb", "\xc3\xa9tude Game");
  expect_title("game-\xe2\x82\xac.gb", "Game \xe2\x82\xac");
}

static void test_title_limits(void) {
  char long_name[GAME_NAME_LIMIT + 40];
  memset(long_name, 'a', sizeof long_name - 1);
  long_name[sizeof long_name - 1] = 0;
  char name[GAME_NAME_LIMIT];
  game_file_display_name(long_name, name, sizeof name);
  expect(strlen(name) == GAME_NAME_LIMIT - 1 && name[0] == 'A', "long name fits the buffer");
  char small[8];
  game_file_display_name("max-pirate-extra-boom.gb", small, sizeof small);
  expect(!strcmp(small, "Max Pir"), "short buffer is cut and ended");
  char cut[5];
  game_file_display_name("ab\xe2\x82\xac-x.gb", cut, sizeof cut);
  expect(!strcmp(cut, "Ab"), "a cut never splits a UTF-8 character");
  char one[1] = {'x'};
  game_file_display_name("game.gb", one, sizeof one);
  expect(one[0] == 0, "one-byte buffer holds the end only");
  one[0] = 'x';
  game_file_display_name("game.gb", one, 0);
  expect(one[0] == 'x', "zero-size buffer is untouched");
  memset(long_name, 'b', sizeof long_name - 1);
  long_name[sizeof long_name - 1] = 0;
  memcpy(long_name + 94, "\xc3\xa9\xc3\xa9\xc3\xa9", 7);
  game_file_display_name(long_name, name, sizeof name);
  expect(strlen(name) <= GAME_NAME_LIMIT - 1 && name[strlen(name) - 1] != '\xc3',
    "multibyte name near the limit is cut on a character");
}

static void test_scan(void) {
  char root[] = "/tmp/freetvbox-games-test-XXXXXX";
  if (!mkdtemp(root)) {
    expect(0, "temporary folder");
    return;
  }
  char files[GAME_PATH_LIMIT];
  char saves[GAME_PATH_LIMIT];
  char usb_root[GAME_PATH_LIMIT];
  char path[GAME_PATH_LIMIT * 2];
  snprintf(files, sizeof files, "%s/files", root);
  snprintf(saves, sizeof saves, "%s/saves", root);
  snprintf(usb_root, sizeof usb_root, "%s/mounts", root);
  mkdir(files, 0755);
  mkdir(saves, 0755);
  mkdir(usb_root, 0755);
  const uint8_t nes[16] = {'N', 'E', 'S', 0x1a, 1, 1};
  uint8_t gb[GAME_HEADER_BYTES];
  make_gb_header(gb, 0);
  snprintf(path, sizeof path, "%s/zeta_quest.nes", files);
  write_file(path, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/Alpha.gb", files);
  write_file(path, gb, sizeof gb);
  snprintf(path, sizeof path, "%s/broken.gb", files);
  write_file(path, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/notes.txt", files);
  write_file(path, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/Alpha.gb.state", saves);
  write_file(path, nes, sizeof nes);
  char usb[1][USB_MOUNT_PATH_LIMIT * 2];
  snprintf(usb[0], sizeof usb[0], "%s/Games", usb_root);
  mkdir(usb[0], 0755);
  snprintf(path, sizeof path, "%s/Mid.nes", usb[0]);
  write_file(path, nes, sizeof nes);
  const char *folders[2] = {files, usb[0]};
  const int on_usb[2] = {0, 1};
  struct game_file_entry found[8];
  const int count = game_files_scan(folders, on_usb, 2, saves, found, 8);
  expect(count == 3, "three valid game files");
  expect(count == 3 && !strcmp(found[0].name, "Mid") && found[0].on_usb, "NES first, USB marked");
  expect(count == 3 && !strcmp(found[1].name, "Zeta Quest") && !found[1].saved, "no save");
  expect(count == 3 && !strcmp(found[2].name, "Alpha") && found[2].saved, "Game Boy group, save");
  expect(count == 3 && found[2].progress && !found[0].progress && !found[1].progress,
    "progress follows the snapshot");
  expect(game_last_played_time(found[2].path, saves) > 0, "last played is the save file time");
  expect(game_last_played_time(found[1].path, saves) == 0, "no save means never played");
  expect(game_added_time(found[0].path) > 0, "added is the file change time");
  snprintf(path, sizeof path, "%s/Mid.nes.sav", saves);
  write_file(path, nes, sizeof nes);
  const int rescanned = game_files_scan(folders, on_usb, 2, saves, found, 8);
  expect(rescanned == 3 && found[0].progress && !found[0].saved,
    "an in-game save alone counts as progress but not as a snapshot");
  unlink(path);
  snprintf(path, sizeof path, "%s/Mid.nes.slot2", saves);
  write_file(path, nes, sizeof nes);
  expect(game_files_scan(folders, on_usb, 2, saves, found, 8) == 3 &&
    found[0].progress && !found[0].saved, "a quick save is progress, not auto-resume");
  expect(game_last_played_time(found[0].path, saves) > 0, "quick save records play time");
  char command[GAME_PATH_LIMIT + 16];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) expect(0, "clean up");
}

static void write_text(const char *folder, const char *name, const char *text) {
  char path[GAME_PATH_LIMIT * 2];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  write_file(path, (const uint8_t *)text, strlen(text));
}

static void link_into(const char *target, const char *folder, const char *name) {
  char path[GAME_PATH_LIMIT * 2];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  if (symlink(target, path)) expect(0, "make a link");
}

static void test_usb_links(void) {
  char root[] = "/tmp/freetvbox-games-link-test-XXXXXX";
  if (!mkdtemp(root)) {
    expect(0, "temporary folder");
    return;
  }
  char stick[GAME_PATH_LIMIT];
  char outside[GAME_PATH_LIMIT * 2];
  char path[GAME_PATH_LIMIT * 2];
  snprintf(stick, sizeof stick, "%s/Games", root);
  mkdir(stick, 0755);
  const uint8_t nes[16] = {'N', 'E', 'S', 0x1a, 1, 1};
  snprintf(outside, sizeof outside, "%s/outside.nes", root);
  write_file(outside, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/Inside.nes", stick);
  write_file(path, nes, sizeof nes);
  link_into(outside, stick, "Linked.nes");
  snprintf(path, sizeof path, "%s/Pipe.nes", stick);
  if (mkfifo(path, 0600)) expect(0, "make a pipe");
  link_into(outside, stick, "linked.bin");
  write_text(stick, "Good.cue", "FILE \"good.bin\" BINARY\n  TRACK 01 MODE2/2352\n");
  write_text(stick, "Up.cue", "FILE \"../outside.nes\" BINARY\n");
  write_text(stick, "Bare.cue", "file ../outside.nes BINARY\n");
  write_text(stick, "Track.cue", "FILE \"linked.bin\" BINARY\n");
  const char *folders[1] = {stick};
  const int from_stick[1] = {1};
  const int from_box[1] = {0};
  struct game_file_entry found[16];
  const int count = game_files_scan(folders, from_stick, 1, root, found, 16);
  int good = 0;
  int inside = 0;
  for (int i = 0; i < count; i++) {
    good += !strcmp(found[i].name, "Good");
    inside += !strcmp(found[i].name, "Inside");
  }
  expect(count == 2 && good == 1 && inside == 1,
    "a stick lists its own files, not links, pipes or discs with tracks elsewhere");
  const int on_box = game_files_scan(folders, from_box, 1, root, found, 16);
  expect(on_box > count, "the box folder keeps its rules");
  char command[GAME_PATH_LIMIT + 16];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) expect(0, "clean up");
}

static void test_delete(void) {
  char root[] = "/tmp/freetvbox-games-delete-test-XXXXXX";
  if (!mkdtemp(root)) {
    expect(0, "temporary folder");
    return;
  }
  char files[GAME_PATH_LIMIT];
  char saves[GAME_PATH_LIMIT];
  char path[GAME_PATH_LIMIT * 2];
  snprintf(files, sizeof files, "%s/files", root);
  snprintf(saves, sizeof saves, "%s/saves", root);
  mkdir(files, 0755);
  mkdir(saves, 0755);
  const uint8_t nes[16] = {'N', 'E', 'S', 0x1a, 1, 1};
  snprintf(path, sizeof path, "%s/kept.nes", root);
  write_file(path, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/Quest.nes", files);
  write_file(path, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/Quest.nes.state", saves);
  write_file(path, nes, sizeof nes);
  snprintf(path, sizeof path, "%s/Quest.nes.sav", saves);
  write_file(path, nes, sizeof nes);
  expect(game_file_delete(files, saves, "") < 0, "empty name refused");
  expect(game_file_delete(files, saves, "..") < 0, "parent name refused");
  expect(game_file_delete(files, saves, "../kept.nes") < 0, "parent path refused");
  expect(game_file_delete(files, saves, "a/b.nes") < 0, "slash refused");
  snprintf(path, sizeof path, "%s/kept.nes", root);
  expect(!access(path, F_OK), "file outside the folder kept");
  expect(game_file_delete(files, saves, "Missing.nes") > 0, "missing file reported");
  expect(game_file_delete(files, saves, "Quest.nes") == 0, "game file deleted");
  snprintf(path, sizeof path, "%s/Quest.nes", files);
  expect(access(path, F_OK), "game file gone");
  snprintf(path, sizeof path, "%s/Quest.nes.state", saves);
  expect(access(path, F_OK), "saved state gone");
  snprintf(path, sizeof path, "%s/Quest.nes.sav", saves);
  expect(access(path, F_OK), "saved game gone");
  char command[GAME_PATH_LIMIT + 16];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) expect(0, "clean up");
}

static void test_clear_progress(void) {
  char root[] = "/tmp/freetvbox-games-clear-test-XXXXXX";
  if (!mkdtemp(root)) {
    expect(0, "temporary folder");
    return;
  }
  char saves[GAME_PATH_LIMIT];
  char path[GAME_PATH_LIMIT * 2];
  snprintf(saves, sizeof saves, "%s/saves", root);
  mkdir(saves, 0755);
  const uint8_t bytes[4] = {1, 2, 3, 4};
  const char *const cleared[] = {"Quest.nes.state", "Quest.nes.sav", "Quest.nes.slot1",
    "Quest.nes.slot2"};
  for (size_t i = 0; i < sizeof cleared / sizeof cleared[0]; i++) {
    snprintf(path, sizeof path, "%s/%s", saves, cleared[i]);
    write_file(path, bytes, sizeof bytes);
  }
  snprintf(path, sizeof path, "%s/Other.nes.state", saves);
  write_file(path, bytes, sizeof bytes);
  snprintf(path, sizeof path, "%s/Other.nes.sav", saves);
  write_file(path, bytes, sizeof bytes);
  expect(game_file_clear_progress(saves, "../Quest.nes") < 0, "parent path refused");
  expect(game_file_clear_progress(saves, "notes.txt") < 0, "other type refused");
  snprintf(path, sizeof path, "%s/Quest.nes.state", saves);
  expect(!access(path, F_OK), "refused names delete nothing");
  expect(game_file_clear_progress(saves, "Quest.nes") == 0, "progress cleared");
  for (size_t i = 0; i < sizeof cleared / sizeof cleared[0]; i++) {
    snprintf(path, sizeof path, "%s/%s", saves, cleared[i]);
    expect(access(path, F_OK), "snapshot and in-game save gone");
  }
  snprintf(path, sizeof path, "%s/Quest.nes.state", saves);
  expect(game_file_clear_progress(saves, "Quest.nes") == 0, "clearing nothing is fine");
  snprintf(path, sizeof path, "%s/Other.nes.state", saves);
  expect(!access(path, F_OK), "other game snapshot kept");
  snprintf(path, sizeof path, "%s/Other.nes.sav", saves);
  expect(!access(path, F_OK), "other game in-game save kept");
  char command[GAME_PATH_LIMIT + 16];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) expect(0, "clean up");
}

static void test_fill_note(void) {
  char note[256];
  game_fill_note(note, sizeof note);
  int left_out = 0;
  for (int system = GAME_SYSTEM_NES; system < GAME_SYSTEM_COUNT; system++) {
    if (game_system_fills((enum game_system)system)) continue;
    left_out++;
    expect(strstr(note, game_system_info((enum game_system)system)->name) != NULL,
      "the fill note names each console that keeps sharp pixels");
  }
  expect(!game_system_fills(GAME_SYSTEM_NONE), "no console has no fill");
  expect(left_out ? !strcmp(note, "Does not apply to PlayStation games.") : !note[0],
    "the fill note is empty or reads Does not apply to PlayStation games");
}

static void test_backdrop_note(void) {
  char note[256];
  game_backdrop_note(note, sizeof note);
  int left_out = 0;
  for (int system = GAME_SYSTEM_NES; system < GAME_SYSTEM_COUNT; system++) {
    if (game_system_has_backdrop((enum game_system)system)) continue;
    left_out++;
    expect(strstr(note, game_system_info((enum game_system)system)->name) != NULL,
      "the note names each console without background effects");
  }
  expect(!game_system_has_backdrop(GAME_SYSTEM_NONE), "no console has no background effects");
  expect(left_out ? !strcmp(note, "Does not apply to PlayStation games.") : !note[0],
    "the note is empty or reads Does not apply to PlayStation games");
  char tiny[4];
  game_backdrop_note(tiny, sizeof tiny);
  expect(strlen(tiny) < sizeof tiny, "the note fits a small buffer");
}

int main(void) {
  test_fill_note();
  test_backdrop_note();
  test_systems();
  test_new_systems();
  test_system_table();
  test_cue_tracks();
  test_status_json();
  test_names();
  test_titles();
  test_title_limits();
  test_scan();
  test_usb_links();
  test_delete();
  test_clear_progress();
  if (failures) return 1;
  printf("game_files_test passed\n");
  return 0;
}

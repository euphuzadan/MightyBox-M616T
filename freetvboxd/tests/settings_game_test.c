#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "durable_save.h"
#include "settings.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void write_settings(const char *path, const char *text) {
  durable_save_flush();
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect_game_choices(const char *path) {
  const struct ui_game_choices first = settings_game_choices(3);
  expect(first.difficulty == GAME_DIFFICULTY_NORMAL && !first.simple &&
    first.voice == UI_GAME_VOICE_AUSTRALIAN && first.music,
    "each game starts on Normal, Detailed, Australian voice and music on");
  const struct ui_game_choices runner = {GAME_DIFFICULTY_EASY, 1, UI_GAME_VOICE_OFF, 0,
    {2, {GAME_DIFFICULTY_EASY, GAME_DIFFICULTY_HARD}}};
  settings_set_game_choices(3, &runner);
  settings_load(path);
  const struct ui_game_choices kept = settings_game_choices(3);
  expect(kept.difficulty == GAME_DIFFICULTY_EASY && kept.simple &&
    kept.voice == UI_GAME_VOICE_OFF && !kept.music, "a game's choices are kept");
  expect(first.players.count == 1 && first.players.levels[0] == GAME_DIFFICULTY_NORMAL &&
    first.players.levels[1] == GAME_DIFFICULTY_NORMAL, "each game starts for one player");
  expect(kept.players.count == 2 && kept.players.levels[0] == GAME_DIFFICULTY_EASY &&
    kept.players.levels[1] == GAME_DIFFICULTY_HARD, "the players and both levels are kept");
  expect(settings_game_choices(2).difficulty == GAME_DIFFICULTY_NORMAL,
    "another game keeps its own choices");
  settings_set_playing_game(3);
  expect(settings_game_difficulty() == GAME_DIFFICULTY_EASY && settings_game_simple() &&
    !settings_game_cues(), "the game being played uses its own choices");
  const struct ui_game_choices tennis = {GAME_DIFFICULTY_HARD, 0, UI_GAME_VOICE_AMERICAN, 1,
    GAME_FOR_ONE};
  settings_set_game_choices(1, &tennis);
  settings_set_playing_game(1);
  expect(settings_game_difficulty() == GAME_DIFFICULTY_HARD && !settings_game_simple() &&
    settings_game_cues() && settings_announcer_american(), "Tennis uses Hard and Brian");
}

static void expect_file_of_one_player(const char *path) {
  const struct ui_game_choices golf = settings_game_choices(4);
  expect(golf.players.count == 1 && golf.difficulty == GAME_DIFFICULTY_HARD && golf.simple &&
    !golf.music, "a file with no lines for players gives one player and the saved level");
  settings_set_game_fill(1);
  settings_load(path);
  const struct ui_game_choices again = settings_game_choices(4);
  expect(again.players.count == 1 && again.difficulty == GAME_DIFFICULTY_HARD,
    "and the same after the next save");
}

static void expect_free_play(const char *path) {
  expect(settings_games_free_play(), "Allow free play is on at first");
  const struct ui_game_choices free_play = {GAME_DIFFICULTY_FREE_PLAY, 0, UI_GAME_VOICE_OFF, 1,
    {2, {GAME_DIFFICULTY_FREE_PLAY, GAME_DIFFICULTY_NORMAL}}};
  settings_set_game_choices(0, &free_play);
  settings_set_game_choices(4, &free_play);
  expect(settings_game_choices(0).difficulty == GAME_DIFFICULTY_FREE_PLAY,
    "Snake can be set to Free play");
  expect(settings_game_choices(4).difficulty == GAME_DIFFICULTY_EASY,
    "Mini golf has no Free play and gets Easy");
  expect(settings_game_choices(4).players.levels[0] == GAME_DIFFICULTY_EASY &&
    settings_game_choices(4).players.levels[1] == GAME_DIFFICULTY_NORMAL &&
    settings_game_choices(0).players.levels[0] == GAME_DIFFICULTY_FREE_PLAY,
    "a player of Mini golf gets Easy too, and a player of Snake keeps Free play");
  settings_load(path);
  expect(settings_game_choices(0).difficulty == GAME_DIFFICULTY_FREE_PLAY, "Free play is kept");
  settings_set_games_free_play(0);
  expect(settings_game_choices(0).difficulty == GAME_DIFFICULTY_EASY,
    "turning Allow free play off moves Snake back to Easy");
  settings_set_game_choices(0, &free_play);
  expect(settings_game_choices(0).difficulty == GAME_DIFFICULTY_EASY,
    "Free play is refused while it is not allowed");
  settings_load(path);
  expect(!settings_games_free_play(), "Allow free play off is kept");
  settings_set_games_free_play(1);
  expect(settings_game_choices(0).difficulty == GAME_DIFFICULTY_EASY,
    "turning it on again keeps the games on Easy");
}

int main(void) {
  char path[] = "/tmp/settings-game-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  write_settings(path, "clock=12\ngame_fill=0\ngame_backdrop=0\n"
    "game_4_difficulty=2\ngame_4_graphics=1\ngame_4_voice=0\ngame_4_music=0\n");
  settings_load(path);
  expect_file_of_one_player(path);
  expect(settings_game_fill(), "a box that saved the old Sharp pixels default fills the screen");
  expect(settings_game_backdrop(), "a box that saved the old effects default shows the effects");
  settings_set_game_fill(0);
  settings_set_game_backdrop(0);
  settings_load(path);
  expect(!settings_game_fill(), "Sharp pixels chosen after the update is kept");
  expect(!settings_game_backdrop(), "effects turned off after the update stay off");
  settings_set_game_fill(1);
  settings_set_game_backdrop(1);
  settings_load(path);
  expect(settings_game_fill() && settings_game_backdrop(), "turning both back on is kept");
  expect(!settings_game_tips_seen(), "no game tip is seen at first");
  settings_set_game_tips_seen(1 << 3);
  settings_load(path);
  expect(settings_game_tips_seen() == 1 << 3, "a seen game tip stays seen");
  expect_game_choices(path);
  expect_free_play(path);
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings game tests passed\n");
  return 0;
}

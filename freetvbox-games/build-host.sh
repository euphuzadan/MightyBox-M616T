#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/freetvbox-games
./freetvbox-games/embed-board-art.sh > /dev/null
./ui/embed-fonts.sh > /dev/null
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
  -o build/freetvbox-games/freetvbox-games-host freetvbox-games/freetvbox-games.c \
  freetvboxd/folder_reader.c freetvboxd/game_files.c freetvboxd/game_place.c freetvboxd/sound_ring.c freetvbox-games/sound_decimator.c freetvbox-games/cores/game_cores_stub.c \
  freetvbox-games/board_text.c build/generated/fonts.c \
  freetvbox-games/board_play.c freetvbox-games/board_games.c freetvbox-games/runner_board.c \
  freetvbox-games/racer_board.c freetvbox-games/racer_objects.c freetvbox-games/racer_ground.c \
  freetvbox-games/racer_effects.c freetvbox-games/racer_shadow.c freetvbox-games/racer_damage.c freetvbox-games/racer_paint.c freetvbox-games/racer_traffic.c \
  freetvbox-games/tennis_board.c freetvbox-games/golf_board.c freetvbox-games/golf_effects.c \
  freetvbox-games/snake_board.c \
  freetvbox-games/bricks_board.c freetvbox-games/board_field.c ui/ui_snake_rules.c \
  ui/ui_snake_gems.c ui/ui_snake_chomp.c ui/ui_snake_bumper.c ui/ui_snake_fence.c \
  ui/ui_bricks_rules.c \
  freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c \
  freetvbox-games/jpeg_decode.c ui/ui_runner_rules.c ui/ui_racer_rules.c ui/ui_racer_look.c \
  ui/ui_tennis_rules.c ui/ui_hold_rules.c ui/ui_game_difficulty.c ui/ui_golf_rules.c ui/ui_golf_match.c ui/ui_game_players.c ui/ui_golf_roll.c \
  freetvbox-games/board_art.c freetvboxd/game_art_pack_files.c freetvboxd/sha256.c \
  build/generated/game_art_pack_table.c build/generated/board_art_files.c -lm -lpthread
echo build/freetvbox-games/freetvbox-games-host

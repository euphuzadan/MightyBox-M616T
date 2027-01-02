#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
base=${1:?"Use: freetvbox-games/golf-fixed-keys.sh <tree of the version to compare with>"}
out=$PWD/build/golf-fixed-keys
mkdir -p "$out"
cp freetvbox-games/golf_fixed_keys.c "$out/driver.c"

play() {
  local tree=$1 name=$2 rules
  cd "$tree"
  ./freetvbox-games/embed-board-art.sh > /dev/null
  ./ui/embed-fonts.sh > /dev/null
  rules=$(ls ui/ui_*_rules.c ui/ui_golf_match.c ui/ui_game_players.c 2> /dev/null |
    grep -E "golf|runner|racer|tennis|snake|bricks|hold|game_players")
  cc -std=gnu11 -Wall -Wextra -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
    -o "$out/$name" "$out/driver.c" $rules freetvbox-games/board_games.c freetvbox-games/board_art.c \
    freetvbox-games/golf_board.c freetvbox-games/golf_effects.c freetvbox-games/runner_board.c \
    $(ls freetvbox-games/racer_*.c | grep -v capture) freetvbox-games/tennis_board.c freetvbox-games/snake_board.c \
    freetvbox-games/bricks_board.c freetvbox-games/board_field.c freetvbox-games/board_text.c \
    freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c \
    ui/ui_game_difficulty.c ui/ui_golf_roll.c ui/ui_racer_look.c ui/ui_snake_gems.c \
    ui/ui_snake_chomp.c ui/ui_snake_bumper.c ui/ui_snake_fence.c freetvboxd/game_art_pack_files.c \
    freetvboxd/sha256.c build/generated/fonts.c build/generated/game_art_pack_table.c \
    build/generated/board_art_files.c -lm -lpthread
  "$out/$name" > "$out/$name.txt"
}

(play "$base" before)
(play "$PWD" after)
cat "$out/after.txt"
cmp "$out/before.txt" "$out/after.txt" || { echo "GOLF FIXED KEYS: ONE PLAYER CHANGED"; exit 1; }
echo "GOLF FIXED KEYS: ONE PLAYER IS THE SAME"

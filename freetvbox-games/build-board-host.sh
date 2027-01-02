#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/board-host
mkdir -p $out
./freetvbox-games/embed-board-art.sh > /dev/null
./ui/embed-fonts.sh > /dev/null
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
  -o $out/board-capture freetvbox-games/board_capture.c freetvbox-games/runner_board.c \
  freetvbox-games/board_text.c build/generated/fonts.c \
  freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c \
  ui/ui_runner_rules.c ui/ui_game_difficulty.c freetvbox-games/board_art.c freetvboxd/game_art_pack_files.c \
  freetvboxd/sha256.c build/generated/game_art_pack_table.c build/generated/board_art_files.c \
  freetvboxd/lodepng/lodepng.c -lm
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
  -o $out/racer-capture freetvbox-games/racer_capture.c freetvbox-games/racer_board.c \
  freetvbox-games/racer_objects.c freetvbox-games/racer_ground.c freetvbox-games/racer_effects.c \
  freetvbox-games/racer_shadow.c freetvbox-games/racer_damage.c freetvbox-games/racer_paint.c freetvbox-games/racer_traffic.c \
  freetvbox-games/board_text.c build/generated/fonts.c freetvbox-games/sprite_core.c \
  freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c ui/ui_racer_rules.c ui/ui_game_difficulty.c \
  ui/ui_racer_look.c freetvbox-games/board_art.c freetvboxd/game_art_pack_files.c \
  freetvboxd/sha256.c build/generated/game_art_pack_table.c build/generated/board_art_files.c \
  freetvboxd/lodepng/lodepng.c -lm
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
  -o $out/tennis-capture freetvbox-games/tennis_capture.c freetvbox-games/tennis_board.c \
  freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c \
  ui/ui_tennis_rules.c ui/ui_game_difficulty.c \
  ui/ui_hold_rules.c freetvbox-games/board_art.c freetvboxd/game_art_pack_files.c \
  freetvboxd/sha256.c build/generated/game_art_pack_table.c build/generated/board_art_files.c \
  freetvboxd/lodepng/lodepng.c -lm -lpthread
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
  -o $out/golf-capture freetvbox-games/golf_capture.c freetvbox-games/golf_board.c \
  freetvbox-games/golf_effects.c ui/ui_golf_roll.c \
  freetvbox-games/board_text.c build/generated/fonts.c freetvbox-games/sprite_core.c \
  freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c ui/ui_golf_rules.c ui/ui_golf_match.c ui/ui_game_players.c ui/ui_game_difficulty.c \
  freetvbox-games/board_art.c freetvboxd/game_art_pack_files.c freetvboxd/sha256.c \
  build/generated/game_art_pack_table.c build/generated/board_art_files.c \
  freetvboxd/lodepng/lodepng.c -lm -lpthread
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvboxd -Iui -Ibuild/generated \
  -o $out/board-session-check freetvbox-games/board_session_check.c ui/ui_racer_rules.c ui/ui_game_difficulty.c \
  ui/ui_golf_rules.c ui/ui_golf_match.c ui/ui_game_players.c ui/ui_bricks_rules.c -lm -lpthread
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvbox-games -Ifreetvboxd -Iui -Ibuild/generated \
  -o $out/board-game-capture freetvbox-games/board_game_capture.c freetvbox-games/snake_board.c \
  freetvbox-games/bricks_board.c freetvbox-games/board_field.c freetvbox-games/board_autopilot.c \
  freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c \
  ui/ui_snake_rules.c ui/ui_game_difficulty.c ui/ui_snake_gems.c ui/ui_snake_chomp.c ui/ui_snake_bumper.c \
  ui/ui_snake_fence.c \
  ui/ui_bricks_rules.c ui/ui_hold_rules.c \
  freetvbox-games/board_art.c \
  freetvboxd/game_art_pack_files.c freetvboxd/sha256.c build/generated/game_art_pack_table.c \
  build/generated/board_art_files.c freetvboxd/lodepng/lodepng.c -lm -lpthread
./freetvbox-games/build-host.sh > /dev/null
$out/board-session-check build/freetvbox-games/freetvbox-games-host $out/board.shared
rm -f $out/*.png
for size in 900x540 1350x810; do
  $out/board-capture $out ${size%x*} ${size#*x}
done
$out/board-capture $out 900 540 plain
mkdir -p $out/clip
rm -f $out/clip/*.png
$out/board-capture $out/clip 900 540 art clip > /dev/null
mkdir -p $out/racer $out/racer-clip
rm -f $out/racer/*.png $out/racer-clip/*.png
for size in 900x540 1350x810; do
  for look in plain art; do
    $out/racer-capture $out/racer ${size%x*} ${size#*x} $look lands
  done
done
for look in plain art; do
  $out/racer-capture $out/racer-clip 900 540 $look clip
done
mkdir -p $out/racer-objects $out/racer-approach
rm -f $out/racer-objects/*.png $out/racer-approach/*.png
for size in 900x540 1350x810; do
  for look in plain art; do
    $out/racer-capture $out/racer-objects ${size%x*} ${size#*x} $look objects > /dev/null
  done
done
$out/racer-capture $out/racer-approach 900 540 art approach
mkdir -p $out/runner-sheet
rm -f $out/runner-sheet/*.png
$out/board-capture $out/runner-sheet 900 540 art sheet > /dev/null
$out/board-capture $out/runner-sheet 900 540 plain sheet > /dev/null
$out/board-capture $out/runner-sheet 900 540 art effects > /dev/null
mkdir -p $out/tennis $out/tennis-clip
rm -f $out/tennis/*.png $out/tennis-clip/*.png
for size in 900x540 1350x810; do
  for look in plain art; do
    $out/tennis-capture $out/tennis ${size%x*} ${size#*x} $look matches
  done
done
for look in plain art; do
  $out/tennis-capture $out/tennis-clip 900 540 $look clip
done
for size in 900x540 1350x810; do
  $out/tennis-capture $out/tennis ${size%x*} ${size#*x} art objects
done
mkdir -p $out/golf $out/golf-clip
rm -f $out/golf/*.png $out/golf-clip/*.png
for size in 900x540 1350x810; do
  for look in plain art; do
    $out/golf-capture $out/golf ${size%x*} ${size#*x} $look holes
  done
done
for look in plain art; do
  $out/golf-capture $out/golf 900 540 $look every > /dev/null
  $out/golf-capture $out/golf-clip 900 540 $look clip
done
for game in snake bricks; do
  mkdir -p $out/$game $out/$game-clip
  rm -f $out/$game/*.png $out/$game-clip/*.png
done
for look in plain art; do
  for size in 960x520 1440x780; do
    $out/board-game-capture $out/snake snake ${size%x*} ${size#*x} $look scenes
  done
  for size in 900x540 1350x810; do
    $out/board-game-capture $out/bricks bricks ${size%x*} ${size#*x} $look scenes
  done
  $out/board-game-capture $out/snake-clip snake 960 520 $look clip
  $out/board-game-capture $out/snake-clip snake 960 520 $look chomp > /dev/null
  $out/board-game-capture $out/bricks-clip bricks 900 540 $look clip
done
mkdir -p $out/bricks-breaks
rm -f $out/bricks-breaks/*.png
$out/board-game-capture $out/bricks-breaks bricks 900 540 art breaks
echo $out

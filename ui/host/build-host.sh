#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
. tools/build-cache.sh
lib=build/host
out=${HOST_OUT:-build/host}
objects=$out/preview-obj
mkdir -p $objects
./ui/embed-fonts.sh > /dev/null
./ui/embed-game-art.sh > /dev/null
./freetvbox-games/embed-board-art.sh > /dev/null
flags=$(printf "%s " -O2 -DLV_CONF_INCLUDE_SIMPLE -Iui -Ithird-party/lvgl -Ithird-party ${UI_HOST_FLAGS:-})
./ui/host/build-lvgl.sh
sources="ui/host/host-main.c ui/ui*.c freetvboxd/picture.c freetvboxd/recording_rules.c freetvboxd/watch_words.c freetvboxd/disk_notice.c freetvboxd/picture_notices.c
  freetvboxd/live_clash_notice.c freetvboxd/clock_text.c freetvboxd/player_stopped_message.c freetvboxd/player_on_screen.c freetvboxd/present_timing.c freetvboxd/lodepng/lodepng.c build/generated/fonts.c
  freetvboxd/install_hold.c freetvboxd/kids_menu.c freetvboxd/settings_lock.c freetvboxd/kids_cards.c
  freetvboxd/kids_pictures.c freetvboxd/folder_reader.c freetvboxd/voice_actions.c freetvboxd/voice_intent.c
  freetvboxd/voice_store.c freetvboxd/voice_sounds.c freetvboxd/voice_catalogue.c freetvboxd/voice_rank.c freetvboxd/voice_rank_box.c freetvboxd/voice_lists.c freetvboxd/voice_results.c freetvboxd/voice_rows.c freetvboxd/voice_undo.c freetvboxd/voice_use.c freetvboxd/durable_save.c
  freetvboxd/search_everywhere.c freetvboxd/spoken_guess.c freetvboxd/title_search.c freetvboxd/durable_file.c freetvboxd/large_file.c
  freetvboxd/key_presses.c freetvboxd/key_dedupe.c freetvboxd/infrared_hold.c
  freetvboxd/remote.c freetvboxd/remote_buttons.c freetvboxd/bt_keymap.c
  freetvboxd/game_art.c freetvboxd/game_art_cache.c freetvboxd/game_art_pack_files.c freetvboxd/sha256.c
  build/generated/game_art_files.c build/generated/game_art_pack_table.c freetvbox-games/runner_board.c
  freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c freetvbox-games/jpeg_decode.c
  freetvbox-games/board_text.c freetvbox-games/board_art.c build/generated/board_art_files.c
  freetvbox-games/board_games.c freetvbox-games/racer_board.c freetvbox-games/racer_objects.c
  freetvbox-games/racer_ground.c freetvbox-games/racer_effects.c freetvbox-games/racer_shadow.c freetvbox-games/racer_damage.c freetvbox-games/racer_paint.c freetvbox-games/racer_traffic.c freetvbox-games/tennis_board.c
  freetvbox-games/golf_board.c freetvbox-games/golf_effects.c
  freetvbox-games/snake_board.c freetvbox-games/bricks_board.c freetvbox-games/board_field.c
  freetvbox-games/board_autopilot.c"
printf '%s\n' $sources | xargs -P "$(sysctl -n hw.ncpu)" -n 1 sh -c '
  '"$host_cc $flags"' -Wall -Wextra -Werror -Ibuild/generated -Ifreetvboxd -Ifreetvbox-games -c "$1" -o '$objects'/$(echo "$1" | tr / _).o' sh
cc $flags -o $out/preview $(for source in $sources; do echo $objects/$(echo $source | tr / _).o; done) $lib/liblvgl.a -lm
captures=$out
[ -z "${HOST_OUT:-}" ] && [ "${FREETVBOX_HOST_SCALE:-1}" = 1.5 ] && captures=build/host-1080
mkdir -p $captures
[ -n "${FREETVBOX_HOST_BUILD_ONLY:-}" ] && exit 0
rm -f $captures/*.bmp $captures/*.png
failed=$captures/preview-failed
rm -f $failed
{ $out/preview $captures || : > $failed; } | tee $captures/captures.txt | grep '\.bmp$' | tr '\n' '\0' |
  xargs -0 -n 1 -P 4 sh -c 'sips -s format png "$1" --out "${1%.bmp}.png" > /dev/null && rm "$1" && echo "${1%.bmp}.png"' sh
[ ! -f $failed ] || { rm -f $failed; echo "The host preview failed" >&2; exit 1; }

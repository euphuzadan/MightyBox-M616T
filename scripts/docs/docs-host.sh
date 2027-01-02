#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
. tools/build-cache.sh

work=${1:?Usage: scripts/docs/docs-host.sh <work-dir> [intro-light]}
variant=${2:-}
sources_dir=$work/sources
objects=$work/objects
mkdir -p "$objects" "$sources_dir"
node scripts/docs/docs-host.mjs "$sources_dir"
./ui/embed-fonts.sh > /dev/null
./ui/embed-game-art.sh > /dev/null
./freetvbox-games/embed-board-art.sh > /dev/null
./ui/host/build-lvgl.sh
flags=$(printf "%s " -O2 -DLV_CONF_INCLUDE_SIMPLE -Iui -Ithird-party/lvgl -Ithird-party ${UI_HOST_FLAGS:-})

intro_source=ui/ui_intro.c
if [ "$variant" = intro-light ]; then
  intro_source=$sources_dir/ui_intro.c
  sed 's/lv_color_hex(COLOUR_BG), 0);/lv_color_hex(0xffffff), 0);/' ui/ui_intro.c > "$intro_source"
  grep -q 0xffffff "$intro_source"
fi

list=$work/sources.txt
{
  echo "$sources_dir/host-main.c"
  ls ui/ui*.c | grep -v -e '^ui/ui_intro.c$' -e '^ui/ui.c$'
  echo "$sources_dir/ui.c"
  echo "$intro_source"
  echo freetvboxd/picture.c freetvboxd/recording_rules.c freetvboxd/disk_notice.c freetvboxd/picture_notices.c freetvboxd/install_hold.c
  echo freetvboxd/live_clash_notice.c freetvboxd/clock_text.c freetvboxd/player_stopped_message.c freetvboxd/player_on_screen.c freetvboxd/present_timing.c freetvboxd/lodepng/lodepng.c
  echo build/generated/fonts.c freetvboxd/game_art.c freetvboxd/game_art_cache.c freetvboxd/game_art_pack_files.c
  echo freetvboxd/sha256.c build/generated/game_art_files.c build/generated/game_art_pack_table.c
  echo freetvbox-games/runner_board.c freetvbox-games/sprite_core.c freetvbox-games/sprite_sheet.c
  echo freetvbox-games/jpeg_decode.c freetvbox-games/board_text.c freetvbox-games/board_art.c
  echo build/generated/board_art_files.c freetvbox-games/board_games.c freetvbox-games/racer_board.c
  echo freetvbox-games/racer_objects.c freetvbox-games/racer_ground.c freetvbox-games/racer_effects.c freetvbox-games/racer_shadow.c freetvbox-games/racer_damage.c freetvbox-games/racer_paint.c freetvbox-games/racer_traffic.c
  echo freetvbox-games/tennis_board.c freetvbox-games/golf_board.c freetvbox-games/golf_effects.c
  echo freetvbox-games/snake_board.c freetvbox-games/bricks_board.c freetvbox-games/board_field.c
  echo freetvbox-games/board_autopilot.c freetvboxd/watch_words.c freetvboxd/kids_menu.c
  echo freetvboxd/settings_lock.c freetvboxd/kids_cards.c freetvboxd/kids_pictures.c freetvboxd/folder_reader.c
  echo freetvboxd/voice_actions.c freetvboxd/voice_intent.c freetvboxd/search_everywhere.c
  echo freetvboxd/voice_store.c freetvboxd/voice_sounds.c freetvboxd/voice_catalogue.c freetvboxd/voice_rank.c freetvboxd/voice_rank_box.c freetvboxd/voice_lists.c freetvboxd/voice_results.c freetvboxd/voice_rows.c freetvboxd/voice_undo.c freetvboxd/voice_use.c freetvboxd/durable_save.c
  echo freetvboxd/spoken_guess.c freetvboxd/title_search.c freetvboxd/durable_file.c
  echo freetvboxd/large_file.c
  echo freetvboxd/key_presses.c freetvboxd/key_dedupe.c freetvboxd/infrared_hold.c freetvboxd/remote.c freetvboxd/remote_buttons.c freetvboxd/bt_keymap.c
} | tr ' ' '\n' > "$list"

object_for() {
  echo "$objects/$(echo "$1" | tr / _).o"
}

xargs -P "$(sysctl -n hw.ncpu)" -n 1 sh -c '
  object='"$objects"'/$(echo "$1" | tr / _).o
  [ -f "$object" ] && [ "$object" -nt "$1" ] && exit 0
  '"$host_cc $flags"' -Wall -Wextra -Werror -Ibuild/generated -Ifreetvboxd -Ifreetvbox-games -Iui/host -c "$1" -o "$object"
' sh < "$list"
cc $flags -o "$work/preview" $(while read -r source; do object_for "$source"; done < "$list") \
  build/host/liblvgl.a -lm

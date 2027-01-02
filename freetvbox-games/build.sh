#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./freetvbox-games/build-cores.sh
./freetvbox-games/embed-board-art.sh > /dev/null
./ui/embed-fonts.sh > /dev/null
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
l=/v/vendor-harvest/lib
S=/usr/arm-linux-gnueabihf/lib
B=$(arm-linux-gnueabihf-gcc -print-file-name=crtbegin.o)
E=$(arm-linux-gnueabihf-gcc -print-file-name=crtend.o)
C=$(arm-linux-gnueabihf-g++ -print-file-name=libstdc++.a)
U=$(arm-linux-gnueabihf-gcc -print-file-name=libgcc_eh.a)
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
  -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -fdata-sections \
  -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -I/v/freetvbox-games -I/v/freetvboxd -I/v/ui -I/v/build/generated \
  -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 -Wl,--build-id=none -Wl,--no-as-needed -Wl,--hash-style=both \
  -Wl,-rpath-link,$l -Wl,--gc-sections \
  -o /v/freetvbox-games/freetvbox-games $S/crt1.o $S/crti.o $B /v/freetvbox-games/freetvbox-games.c \
  /v/freetvboxd/folder_reader.c /v/freetvboxd/game_files.c /v/freetvboxd/game_place.c /v/freetvboxd/sound_ring.c /v/freetvbox-games/sound_decimator.c /v/freetvbox-games/board_play.c \
  /v/freetvbox-games/board_text.c /v/build/generated/fonts.c \
  /v/freetvbox-games/board_games.c /v/freetvbox-games/runner_board.c \
  /v/freetvbox-games/racer_board.c /v/freetvbox-games/racer_objects.c \
  /v/freetvbox-games/racer_ground.c /v/freetvbox-games/racer_effects.c \
  /v/freetvbox-games/racer_shadow.c /v/freetvbox-games/racer_damage.c /v/freetvbox-games/racer_paint.c /v/freetvbox-games/racer_traffic.c \
  /v/freetvbox-games/golf_board.c /v/freetvbox-games/golf_effects.c \
  /v/freetvbox-games/snake_board.c /v/freetvbox-games/bricks_board.c \
  /v/freetvbox-games/board_field.c /v/ui/ui_snake_rules.c /v/ui/ui_snake_gems.c \
  /v/ui/ui_snake_chomp.c /v/ui/ui_snake_bumper.c /v/ui/ui_snake_fence.c /v/ui/ui_bricks_rules.c \
  /v/freetvbox-games/sprite_core.c \
  /v/freetvbox-games/sprite_sheet.c /v/freetvbox-games/jpeg_decode.c /v/ui/ui_runner_rules.c \
  /v/ui/ui_racer_rules.c /v/ui/ui_racer_look.c /v/freetvbox-games/tennis_board.c \
  /v/ui/ui_tennis_rules.c /v/ui/ui_hold_rules.c /v/ui/ui_game_difficulty.c /v/ui/ui_golf_rules.c /v/ui/ui_golf_match.c /v/ui/ui_game_players.c /v/ui/ui_golf_roll.c \
  /v/freetvbox-games/board_art.c /v/freetvboxd/game_art_pack_files.c /v/freetvboxd/sha256.c \
  /v/build/generated/game_art_pack_table.c /v/build/generated/board_art_files.c \
  /v/build/arm/game-cores.a $C \
  $l/libm.so.6 $l/libpthread.so.0 $l/libdl.so.2 $l/libc.so.6 $l/ld-linux-armhf.so.3 -lgcc $U -lgcc $E $S/crtn.o
cd /v/freetvbox-games
cp freetvbox-games /v/build/arm/freetvbox-games.debug
arm-linux-gnueabihf-strip freetvbox-games
arm-linux-gnueabihf-readelf -h freetvbox-games | grep -E "Flags:"
arm-linux-gnueabihf-readelf -d freetvbox-games | grep NEEDED | sed "s/.*library: //" | tr "\n" " "; echo
sh /v/tools/check-box-program.sh freetvbox-games
arm-linux-gnueabihf-nm -D --undefined-only freetvbox-games | grep GLIBC | sed "s/.*@//" | sort | uniq -c
ls -l freetvbox-games | awk "{print \"SIZE\", \$5}"
'

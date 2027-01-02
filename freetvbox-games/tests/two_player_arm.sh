#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
runner=$PWD/freetvbox-games/freetvbox-games
released=$PWD/third-party/released-1.0.15/freetvbox-games
released_layout=$PWD/freetvbox-games/tests/released-1.0.15
games=$PWD/build/two-player-games
box_libraries=$PWD/vendor-harvest/lib
out=/tmp/two-player
failures=0

main() {
  mkdir -p $out
  ln -sf $box_libraries/ld-linux-armhf.so.3 /lib/ld-linux-armhf.so.3
  build check -Ifreetvboxd -Iui freetvboxd/game_files.c freetvboxd/game_screen.c \
    freetvboxd/folder_reader.c
  for system in nes snes md sms a26; do
    run "$system buttons" $out/check buttons $runner "$(game $system)" $system
  done
  build old-check -DONE_PLAYER_LAYOUT -I$released_layout -Ifreetvboxd
  run "released program, new layout" $out/check refuse $released $games/pads.nes nes
  run "new program, released layout" $out/old-check refuse $runner $games/pads.nes nes
  for system in nes snes md sms a26; do compare_places $system; done
  [ $failures = 0 ] && echo "TWO PLAYER CHECK PASSED" && return
  echo "TWO PLAYER CHECK FAILED $failures"
  exit 1
}

on_box() {
  env LD_LIBRARY_PATH=$box_libraries "$@"
}

build() {
  local name=$1
  shift
  arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -static -marm -march=armv7-a \
    -mfpu=vfpv3-d16 -mfloat-abi=hard -o $out/$name "$@" \
    freetvbox-games/tests/two_player_check.c -lm
}

game() {
  case $1 in
    snes) echo $games/pads.sfc ;;
    *) echo $games/pads.$1 ;;
  esac
}

run() {
  local name=$1
  shift
  rm -rf $out/saves && mkdir -p $out/saves
  on_box "$@" $out/saves $out/shared || { echo "FAIL $name"; failures=$((failures + 1)); }
}

compare_places() {
  local system=$1
  rm -rf $out/places $out/copies
  mkdir -p $out/places
  on_box $out/old-check place $released "$(game $system)" $system $out/places $out/shared
  cp -R $out/places $out/copies
  on_box $out/old-check trace $released "$(game $system)" $system $out/places \
    $out/shared > $out/released.txt || echo "$system: the released program was too slow"
  on_box $out/check trace $runner "$(game $system)" $system $out/copies $out/shared \
    > $out/new.txt || echo "$system: the new program was too slow"
  local pictures=$(wc -l < $out/new.txt)
  local first=$(head -1 $out/new.txt | cut -d' ' -f1)
  sort $out/released.txt > $out/released.sorted
  sort $out/new.txt > $out/new.sorted
  if cmp -s $out/released.sorted $out/new.sorted && [ "$pictures" -ge 128 ] && [ "$first" -ge 60 ]; then
    echo "$system: a place of the released program goes on at count $first, $pictures equal pictures"
    return
  fi
  echo "FAIL $system place: first count $first, $pictures pictures"
  diff $out/released.sorted $out/new.sorted | head -12
  failures=$((failures + 1))
}

main

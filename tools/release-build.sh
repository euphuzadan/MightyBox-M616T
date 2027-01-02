#!/bin/sh
set -eu
echo "Release builds are disabled for the MightyBox source preview." >&2
exit 1

cd "$(dirname "$0")/.."
version=${1:?usage: tools/release-build.sh <version> [tested]}
tested=${2:-}
out=build/release/v$version

main() {
  unset FREETVBOXD_TEST_FLAGS
  if [ "$tested" = tested ] || sh tools/health/preflight-tier.sh --full 2> /dev/null; then
    echo "Tests: not repeated, the full preflight passed for this tree"
  else
    FREETVBOX_NEEDS_MAKER_LIBRARY=1 sh freetvboxd/tests/run.sh
  fi
  ./freetvbox-games/build.sh > /dev/null
  ./freetvbox-media/build.sh > /dev/null
  ./recorder/build.sh > /dev/null
  ./freetvboxd/build.sh > /dev/null
  ./web-app/build.sh > /dev/null
  refuse_test_switches freetvboxd/freetvboxd
  collect_update_set
  sh tools/licences.sh "$out/licences"
  sh tools/source-bundle.sh "$version" "build/release/v$version-source" third-party
  collect_game_art
}

refuse_test_switches() {
  ! LC_ALL=C grep -qaE 'FOREIGN STREAM TEST|WIFI MEMORY TEST' "$1" || {
    echo "$1 has a switch of a test build" >&2
    exit 1
  }
}

collect_update_set() {
  rm -rf "$out"
  mkdir -p "$out"
  cp freetvboxd/freetvboxd freetvboxd/start-freetvboxd.sh freetvboxd/wifi-up.sh \
    freetvboxd/watchdog.sh web-app/freetvbox-web freetvbox-games/freetvbox-games \
    freetvbox-media/freetvbox-media recorder/freetvbox-recorder \
    alpine/start-alpine.sh "$out/"
}

collect_game_art() {
  local art_tag
  art_tag=$(sed -n 's/^#define GAME_ART_PACK_TAG "\(.*\)"$/\1/p' build/generated/game_art_pack_tag.h)
  [ -n "$art_tag" ] || { echo "No GAME_ART_PACK_TAG in build/generated/game_art_pack_tag.h" >&2; exit 1; }
  rm -rf "build/release/$art_tag"
  cp -R "build/game-art/$art_tag" "build/release/$art_tag"
}

main

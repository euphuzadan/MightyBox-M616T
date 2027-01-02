#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
sh freetvbox-games/tests/fetch-released.sh
node freetvbox-games/tests/restored-colours-games.mjs build/restored-colours-games
docker run --rm -v "$PWD":/v freetvbox-re sh /v/freetvbox-games/tests/restored_colours_arm.sh "$@"

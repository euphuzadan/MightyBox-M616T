#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
sh freetvbox-games/tests/fetch-released.sh
node freetvbox-games/tests/two-player-games.mjs build/two-player-games
docker run --rm -v "$PWD":/v freetvbox-re sh /v/freetvbox-games/tests/two_player_arm.sh

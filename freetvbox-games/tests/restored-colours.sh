#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
released=third-party/released-1.0.15/freetvbox-games
released_sha256=15101f53ddf58b3056636937a1e370ef7807d5fb6b92b7a0132ae58160e1c65e

fetch_released() {
  is_released $released 2> /dev/null && return
  mkdir -p "$(dirname $released)"
  curl -sSfL -o $released.new https://github.com/furey/freetvbox/releases/download/v1.0.15/freetvbox-games
  is_released $released.new
  chmod 755 $released.new
  mv $released.new $released
}

is_released() {
  echo "$released_sha256  $1" | shasum -a 256 -c - > /dev/null
}

fetch_released
node freetvbox-games/tests/restored-colours-games.mjs build/restored-colours-games
docker run --rm -v "$PWD":/v freetvbox-re sh /v/freetvbox-games/tests/restored_colours_arm.sh "$@"

#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
platform=${1:-linux/arm64}
"$repo/installer/receiver/build.sh"
image=$(sh "$repo/tools/box-shell/image.sh" "$platform")
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --cap-add NET_ADMIN --platform "$platform" --tmpfs /small:size=1m,exec \
  -e PAYLOAD="${PAYLOAD:+/payload}" ${PAYLOAD:+-v "$PAYLOAD:/payload:ro"} -v "$repo:/v:ro" "$image" \
  node --test --test-force-exit --test-concurrency=1 --test-reporter=spec --test-name-pattern="${2:-.}" \
  /v/installer/test/containers/copy/copy.container.mjs

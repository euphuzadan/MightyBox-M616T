#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
image=$(sh "$repo/tools/box-shell/image.sh")
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --tmpfs /tmp:exec -v "$repo:/v:ro" ${SOURCES:+-v "$SOURCES:/v/installer/src:ro"} $image \
  node --test --test-force-exit --test-concurrency=1 --test-reporter=spec --test-name-pattern="${1:-.}" \
  /v/installer/test/containers/silent/silent.container.mjs

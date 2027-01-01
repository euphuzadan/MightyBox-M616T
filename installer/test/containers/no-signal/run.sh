#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
docker build -q -t freetvbox-recorder-rig - < "$repo/tvh-test/weak-scan/Dockerfile" > /dev/null
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 -e VERBOSE -e ONLY="${1:-.}" -e SKIP="${2:-}" -v "$repo:/v:ro" "${IMAGE:-freetvbox-recorder-rig}" \
  sh /v/installer/test/containers/no-signal/inside.sh

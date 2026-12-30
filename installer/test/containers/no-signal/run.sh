#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 -e VERBOSE -e ONLY="${1:-.}" -v "$repo:/v:ro" "${IMAGE:-alpine:3.23}" \
  sh /v/installer/test/containers/no-signal/inside.sh

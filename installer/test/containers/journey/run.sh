#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
release=${RELEASE:?set RELEASE to a checkout of the public repository at v1.0.14}
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 -e VERBOSE -e ONLY="${1:-.}" -e FILE=journey/journey.container.mjs \
  -v "$repo:/v:ro" -v "$release:/release:ro" "${IMAGE:-alpine:3.23}" \
  sh /v/installer/test/containers/no-signal/inside.sh

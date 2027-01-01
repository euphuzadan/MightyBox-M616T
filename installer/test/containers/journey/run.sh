#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
version=v1.0.14
commit=5eb90f6a6b3b6253f9d86633f2d0f7f7a46b4911
release=${RELEASE:-$repo/build/public-releases/$version}
if [ -z "${RELEASE:-}" ]; then
  if [ ! -d "$release" ]; then
    git -c advice.detachedHead=false clone -q --depth 1 --branch $version https://github.com/furey/freetvbox "$release.$$"
    [ -d "$release" ] || mv "$release.$$" "$release"
    rm -rf "$release.$$"
  fi
  [ "$(git -C "$release" rev-parse HEAD)" = $commit ] || { echo "$release is not $version" >&2; exit 1; }
fi
docker build -q -t freetvbox-recorder-rig - < "$repo/tvh-test/weak-scan/Dockerfile" > /dev/null
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 -e VERBOSE -e ONLY="${1:-.}" -e SKIP="${2:-}" -e FILE=journey/journey.container.mjs \
  -v "$repo:/v:ro" -v "$release:/release:ro" "${IMAGE:-freetvbox-recorder-rig}" \
  sh /v/installer/test/containers/no-signal/inside.sh

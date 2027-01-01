#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
shell_image=$(sh "$repo/tools/box-shell/image.sh")
image=$(sh "$repo/tools/test-image.sh" freetvbox-fetch-file-test installer/test/containers/drive --build-arg BOX_SHELL="$shell_image")
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --privileged -v "$repo:/v:ro" "$image" \
  sh /v/installer/test/containers/drive/with-loops.sh node --test --test-concurrency=1 --test-reporter=spec --test-name-pattern="${1:-.}" /v/installer/test/containers/fetch-file/fetch-file.container.mjs

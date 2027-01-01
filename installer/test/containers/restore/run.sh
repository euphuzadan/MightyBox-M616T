#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
shell_image=$(sh "$repo/tools/box-shell/image.sh")
image=$(sh "$repo/tools/test-image.sh" freetvbox-restore-test installer/test/containers/restore --build-arg BOX_SHELL="$shell_image")
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --tmpfs /small:size=24m,exec -v "$repo:/v:ro" $image \
  node --test --test-reporter=spec --test-name-pattern="${1:-.}" /v/installer/test/containers/restore/restore.container.mjs

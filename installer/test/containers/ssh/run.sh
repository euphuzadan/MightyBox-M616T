#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
shell_image=$(sh "$repo/tools/box-shell/image.sh")
image=$(sh "$repo/tools/test-image.sh" freetvbox-ssh-test installer/test/containers/ssh --build-arg BOX_SHELL="$shell_image")
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --privileged -v "$repo:/v:ro" \
  ${START_SCRIPT:+-v "$START_SCRIPT:/start-alpine.sh:ro" -e START_SCRIPT=/start-alpine.sh} $image \
  node --test --test-force-exit --test-concurrency=1 --test-reporter=spec --test-name-pattern="${1:-.}" \
  /v/installer/test/containers/ssh/ssh.container.mjs

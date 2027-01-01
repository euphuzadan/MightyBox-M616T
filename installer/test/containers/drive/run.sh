#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
platform=${1:-linux/arm64}
pattern=${2:-}
tests=/v/installer/test/containers/drive
short_erase='erased and set up: (a Windows drive|an original Fetch drive that got NTFS)|no way to erase|not erased|never erased|goes on at the next run|never becomes an erase'
suffix=$(echo "$platform" | tr '/' '-')

shell_image=$(sh "$repo/tools/box-shell/image.sh" "$platform")
image=$(sh "$repo/tools/test-image.sh" "freetvbox-drive-$suffix" installer/test/containers/drive \
  --platform "$platform" --build-arg BOX_SHELL="$shell_image")

in_container() {
  docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --privileged --platform "$platform" -v "$repo:/v:ro" "$image" \
    sh /v/installer/test/containers/drive/with-loops.sh "$@"
}

run_files() {
  in_container node --test --test-concurrency=1 --test-reporter=spec --test-name-pattern="${pattern:-.}" "$@"
}

case "${SHARD:-all}" in
  1/2) run_files $tests/drive.container.mjs ;;
  2/2)
    run_files $tests/whole-disk.container.mjs
    pattern=$short_erase
    run_files $tests/erase.container.mjs
    ;;
  dead-disk) in_container sh /v/freetvboxd/tests/dead_disk_test.sh ;;
  all)
    run_files $tests/drive.container.mjs $tests/erase.container.mjs $tests/whole-disk.container.mjs
    in_container sh /v/freetvboxd/tests/dead_disk_test.sh
    ;;
esac

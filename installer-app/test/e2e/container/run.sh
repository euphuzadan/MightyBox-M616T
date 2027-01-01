#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
app=$(cd "$here/../../.." && pwd)
repo=$(cd "$app/.." && pwd)
image=freetvbox-window-test
context=$(mktemp -d)
trap 'rm -rf "$context"' EXIT
cp "$here/Dockerfile" "$app/package.json" "$app/package-lock.json" "$context"
docker build -q -t $image "$context" > /dev/null
docker run --rm --init --network none --shm-size 1g --user node -e ELECTRON_DISABLE_SANDBOX=1 \
  -e ONLY="${1:-.}" -v "$repo:/v:ro" $image sh /v/installer-app/test/e2e/container/inside.sh

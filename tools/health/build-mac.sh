#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

export BUILDX_NO_DEFAULT_ATTESTATIONS=1

main() {
  case "${1:-}" in
    ready) ready ;;
    *) echo "Usage: sh tools/health/build-mac.sh ready" >&2; exit 2 ;;
  esac
}

ready() {
  docker info > /dev/null 2>&1 || orb start < /dev/null
  docker build -q -t freetvbox-re - < tools/Dockerfile > /dev/null
  arm_binaries_run || { echo "Docker on the build Mac cannot run 32-bit ARM binaries" >&2; exit 1; }
  echo "Build Mac Docker ready: $(docker image inspect -f '{{.Id}}' freetvbox-re)"
}

arm_binaries_run() {
  docker run --rm -v "$PWD":/v freetvbox-re sh -c '
    printf "int main(void) { return 0; }\n" > /tmp/probe.c
    arm-linux-gnueabihf-gcc -static -o /tmp/probe /tmp/probe.c && /tmp/probe && test -w /v'
}

main "$@"

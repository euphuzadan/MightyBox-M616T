#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

export BUILDX_NO_DEFAULT_ATTESTATIONS=1
groups=build/health/build-mac-groups

main() {
  case "${1:-}" in
    ready) ready ;;
    stop) stop ;;
    *) echo "Usage: sh tools/health/build-mac.sh ready|stop" >&2; exit 2 ;;
  esac
}

ready() {
  mkdir -p "$(dirname $groups)"
  rm -f $groups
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

stop() {
  local group
  for group in $(cat $groups 2>/dev/null); do kill -TERM -- "-$group" 2>/dev/null || :; done
  sh tools/health/stop-containers.sh
  sleep 2
  for group in $(cat $groups 2>/dev/null); do kill -KILL -- "-$group" 2>/dev/null || :; done
  rm -f $groups
}

main "$@"

#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
free_drives=installer/test/containers/drive/free-drives.sh

main() {
  local containers with_drives
  containers=$(docker ps -q --filter "volume=$PWD" --filter "volume=$PWD/installer" 2> /dev/null || :)
  [ -n "$containers" ] || return 0
  with_drives=$(docker inspect -f '{{if .HostConfig.Privileged}}{{.Config.Image}} {{.Config.Hostname}}{{end}}' \
    $containers 2> /dev/null | grep -E '^freetvbox-(drive|clear)' || :)
  docker kill $containers > /dev/null 2>&1 || :
  [ -z "$with_drives" ] || free_drives_of "$with_drives"
}

free_drives_of() {
  docker run --rm --privileged -e FREETVBOX_TEST_CONTAINER=1 -v "$PWD:/v:ro" "$(echo "$1" | awk 'NR == 1 { print $1 }')" \
    sh "/v/$free_drives" $(echo "$1" | awk '{ print $2 }') || :
}

main

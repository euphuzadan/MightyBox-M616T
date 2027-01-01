#!/bin/sh
set -eu
core=$1
patch=${2:-}
[ -z "$patch" ] || ! git -C "$core" apply --reverse --check - < "$patch" 2> /dev/null || exit 0
changes=$(mktemp)
trap 'rm -f "$changes"' EXIT
git -C "$core" diff --binary --ignore-submodules HEAD > "$changes"
[ ! -s "$changes" ] || git -C "$core" apply --reverse - < "$changes"
[ -z "$patch" ] || git -C "$core" apply - < "$patch"

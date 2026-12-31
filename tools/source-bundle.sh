#!/bin/sh
set -euC
unset CDPATH
cd "$(dirname "$0")/.."

refuse() {
  printf '%s\n' "$1" >&2
  exit 1
}

# This preview has no binary release. Never package dependency worktrees,
# which can contain local files, compiled objects and links outside the tree.
[ "$#" -eq 3 ] && [ "$3" = freetvbox ] ||
  refuse "Source preview only. Usage: sh tools/source-bundle.sh <version> <new-directory> freetvbox"
version=$1
out=$2
case "$version" in
  ''|[!a-zA-Z0-9]*|*[!a-zA-Z0-9._+-]*) refuse "Invalid source version" ;;
esac
[ -n "$out" ] || refuse "Missing output directory"

# A source archive extracted inside a different checkout must never export it.
prefix=$(git rev-parse --show-prefix)
[ -z "$prefix" ] || refuse "Run from a MightyBox Git checkout"
ref=$(git rev-parse --verify 'HEAD^{commit}')
git diff --quiet -- && git diff --cached --quiet "$ref" -- ||
  refuse "Cannot archive MightyBox with uncommitted tracked changes"

# Reserve a fresh directory without replacing any previous export or following
# an existing output link. The parent must already exist.
parent=$(dirname -- "$out")
logical=$(cd -L -- "$parent" && pwd -L)
physical=$(cd -P -- "$parent" && pwd -P)
[ "$logical" = "$physical" ] || refuse "Output parent contains a symbolic link"
umask 077
mkdir -- "$out" || refuse "Choose a new output directory"

base=freetvbox-$version
git archive --format=tar.gz --prefix="$base/" "$ref" > "$out/$base.tar.gz.part"
mv -- "$out/$base.tar.gz.part" "$out/$base.tar.gz"
printf 'HEAD %s\n' "$ref" > "$out/$base.ref.txt"
printf '%s\n' "$out/$base.tar.gz" "$out/$base.ref.txt"

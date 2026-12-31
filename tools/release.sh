#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=$(sed -n 's/^#define FREETVBOXD_VERSION "\(.*\)"$/\1/p' freetvboxd/freetvboxd.c)
out=build/release/v$version
source_out=build/release/v$version-source
build_mac_inputs="third-party vendor-harvest"
build_mac=${FTB_REMOTE:-$HOME/.local/bin/ftb-remote}
[ -x "$build_mac" ] && [ -z "${FREETVBOX_LOCAL_ONLY:-}" ] || build_mac=

main() {
  local art_tag
  check_ready
  build_unsigned
  check_update_set
  sh tools/source-bundle.sh "$version" "$source_out" freetvbox
  node tools/release.mjs sign "$out" "$version"
  art_tag=$(sed -n 's/^#define GAME_ART_PACK_TAG "\(.*\)"$/\1/p' build/generated/game_art_pack_tag.h)
  [ -n "$art_tag" ] || { echo "No GAME_ART_PACK_TAG in build/generated/game_art_pack_tag.h" >&2; exit 1; }
  node tools/release.mjs game-art "build/release/$art_tag" "$art_tag"
}

check_ready() {
  [ -n "$version" ] || { echo "No FREETVBOXD_VERSION in freetvboxd/freetvboxd.c" >&2; exit 1; }
  [ -n "${FREETVBOX_SIGNING_KEY:-}" ] || { echo "Set FREETVBOX_SIGNING_KEY to the private key path" >&2; exit 1; }
  [ -f boot-hook/update-key.pub ] || { echo "No boot-hook/update-key.pub: run node tools/release.mjs keygen" >&2; exit 1; }
  if [ -n "${FREETVBOX_SKIP_PREFLIGHT:-}" ]; then
    echo "Warning: FREETVBOX_SKIP_PREFLIGHT is set, so this release has no health check" >&2
    git diff --quiet HEAD || echo "Warning: the release includes uncommitted changes" >&2
  else
    sh tools/health/preflight-tier.sh "$version"
  fi
}

build_unsigned() {
  local tested=
  rm -rf "$out" "$source_out"
  ! sh tools/health/preflight-tier.sh --full > /dev/null 2>&1 || tested=tested
  if [ -z "$build_mac" ]; then
    echo "Building the release on this Mac"
    sh tools/release-build.sh "$version" $tested
    return 0
  fi
  echo "Building the release on the build Mac"
  FTB_SUFFIX=-release FTB_INPUTS="$build_mac_inputs" "$build_mac" "$PWD" \
    "rm -rf build/release && sh tools/health/build-mac.sh ready && sh tools/release-build.sh $version $tested"
}

check_update_set() {
  local built_runner built_media script
  built_runner=$(sed -n 's/.*"\([0-9a-f]\{64\}\)".*/\1/p' build/generated/games_runner_hash.c)
  [ "$built_runner" = "$(shasum -a 256 "$out/freetvbox-games" | cut -d' ' -f1)" ] || {
    echo "freetvboxd does not hold the SHA-256 of the freetvbox-games in $out" >&2
    exit 1
  }
  built_media=$(sed -n 's/.*"\([0-9a-f]\{64\}\)".*/\1/p' build/generated/media_helper_hash.c)
  [ "$built_media" = "$(shasum -a 256 "$out/freetvbox-media" | cut -d' ' -f1)" ] || {
    echo "freetvboxd does not hold the SHA-256 of the freetvbox-media in $out" >&2
    exit 1
  }
  for script in "$out"/*.sh; do sh -n "$script"; done
}

echo "Release signing is disabled for the MightyBox source preview." >&2
exit 1

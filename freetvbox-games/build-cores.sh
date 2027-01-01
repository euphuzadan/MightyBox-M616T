#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
. tools/build-cache.sh
./freetvbox-games/fetch-cores.sh
mkdir -p build/generated build/arm
boot=build/generated/sameboy_boot.c
{
  for name in dmg cgb; do
    printf 'const unsigned char sameboy_%s_boot[] = {\n' "$name"
    xxd -i < "third-party/sameboy-boot/${name}_boot.bin"
    printf '};\nconst unsigned int sameboy_%s_boot_len = sizeof sameboy_%s_boot;\n' "$name" "$name"
  done
} > "$boot.new"
mv "$boot.new" "$boot"
image=$(image_id freetvbox-re)
cores="fceumm sameboy gearsystem supafaust stella clownmdemu pcsx mgba"

main() {
  local core missing=
  for core in $cores; do
    cache_fetch core-$core $(core_key $core) build/arm/cores || missing="$missing $core"
  done
  for core in $missing; do clean_tree third-party/$(core_folder $core); done
  docker run --rm -v "$PWD":/v freetvbox-re sh /v/freetvbox-games/cores/build-arm.sh $missing
  for core in $missing; do cache_store core-$core $(core_key $core) build/arm/cores $(core_output $core); done
}

core_key() {
  {
    echo "$image"
    cat freetvbox-games/cores/build-arm.sh
    git -C third-party/$(core_folder $1) rev-parse HEAD
    git -C third-party/$(core_folder $1) submodule status --recursive
    git -C third-party/$(core_folder $1) diff --binary --ignore-submodules HEAD
    case $1 in
      sameboy) cat third-party/sameboy-boot/dmg_boot.bin third-party/sameboy-boot/cgb_boot.bin ;;
      gearsystem) cat freetvbox-games/cores/silent-fm/* ;;
    esac
  } | cache_key
}

core_folder() {
  case $1 in
    gearsystem) echo Gearsystem ;;
    stella) echo stella2014-libretro ;;
    clownmdemu) echo clownmdemu-libretro ;;
    pcsx) echo pcsx_rearmed ;;
    *) echo $1 ;;
  esac
}

core_output() {
  [ $1 = sameboy ] && echo sameboy || echo $1.o
}

clean_tree() {
  git -C $1 clean -xfdq
  git -C $1 submodule foreach -q --recursive git clean -xfdq
}

main

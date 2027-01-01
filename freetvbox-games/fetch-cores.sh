#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
fceumm_commit=fb919fb6fa881aaa6279b765d480220579e5c606
sameboy_commit=ea667ad
sameboy_release=v1.0.5
sameboy_zip_sha256=5aa92fb376b53b57361b15c29a6ff5a4494f7ae6f4ba7cbdfa6ef8375765b655
supafaust_commit=642d1d1b6684aa7e306a02a89885f3f5456a5157
mgba_commit=0756cfb071bf1031b60777cfa02efa360a015c32
clownmdemu_commit=a4e557c73258e890fd94542d88c6249d8d98ed75
gearsystem_commit=21141fc4090efe932a2dcd51c53f473c0bcb6e64
pcsx_commit=e18c57469424764a191275868fa292da5899cb42
stella_commit=7d1361e407e63f29e52892655069e5fb4096e691
mkdir -p third-party
fetch() {
  [ -d "third-party/$1/.git" ] || git clone -q "$2" "third-party/$1"
  case "$(git -C "third-party/$1" rev-parse HEAD)" in "$3"*) return 0 ;; esac
  patch_core "$1"
  git -C "third-party/$1" fetch -q --depth 1 origin "$3" 2>/dev/null || git -C "third-party/$1" fetch -q origin
  git -C "third-party/$1" checkout -q "$3"
}
patch_core() {
  sh freetvbox-games/cores/patch-core.sh "third-party/$1" ${2:+"$2"}
}
fetch fceumm https://github.com/libretro/libretro-fceumm.git "$fceumm_commit"
fetch sameboy https://github.com/LIJI32/SameBoy.git "$sameboy_commit"
fetch supafaust https://github.com/libretro/supafaust.git "$supafaust_commit"
fetch mgba https://github.com/libretro/mgba.git "$mgba_commit"
fetch clownmdemu-libretro https://github.com/Clownacy/clownmdemu-libretro.git "$clownmdemu_commit"
git -C third-party/clownmdemu-libretro submodule update -q --init --recursive --depth 1
patch_core clownmdemu-libretro freetvbox-games/cores/patches/clownmdemu-restored-colours.patch
fetch Gearsystem https://github.com/drhelius/Gearsystem.git "$gearsystem_commit"
fetch pcsx_rearmed https://github.com/libretro/pcsx_rearmed.git "$pcsx_commit"
fetch stella2014-libretro https://github.com/libretro/stella2014-libretro.git "$stella_commit"
boot=third-party/sameboy-boot
if [ ! -f "$boot/dmg_boot.bin" ] || [ ! -f "$boot/cgb_boot.bin" ]; then
  mkdir -p "$boot"
  zip="$boot/sameboy_winsdl_$sameboy_release.zip"
  curl -sSfL -o "$zip" \
    "https://github.com/LIJI32/SameBoy/releases/download/$sameboy_release/sameboy_winsdl_$sameboy_release.zip"
  echo "$sameboy_zip_sha256  $zip" | shasum -a 256 -c - > /dev/null
  unzip -q -o -j "$zip" dmg_boot.bin cgb_boot.bin -d "$boot"
fi
for core in fceumm sameboy supafaust mgba clownmdemu-libretro Gearsystem pcsx_rearmed \
  stella2014-libretro; do
  echo "third-party/$core $(git -C "third-party/$core" rev-parse --short HEAD)"
done

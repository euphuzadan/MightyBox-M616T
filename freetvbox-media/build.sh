#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
. tools/build-cache.sh
version=7.1.6
sha256=d1406dea139dba8b99409d78222272fe25fe30cc5dad7e11c70874f45e4ed17f
tarball=third-party/ffmpeg-$version.tar.xz
exfat_version=1.4.0
exfat_sha256=a1cfedc55e0e7a12c184605aa0f0bf44b24a3fb272449b20b2c8bbe6edb3001e
exfat_tarball=third-party/fuse-exfat-$exfat_version.tar.gz
platform=${FREETVBOX_MEDIA_PLATFORM:-linux/arm/v7}
name=$(echo "$platform" | tr / -)
image=freetvbox-media-$name:$(cache_key < freetvbox-media/Dockerfile)
libraries=build/media/$name
program=${FREETVBOX_MEDIA_OUT:-freetvbox-media/freetvbox-media}

main() {
  fetch_source
  docker build -q --platform "$platform" -t "$image" freetvbox-media > /dev/null
  build_libraries
  build_program
}

fetch_source() {
  mkdir -p third-party
  fetch $tarball $sha256 https://ffmpeg.org/releases/ffmpeg-$version.tar.xz
  fetch $exfat_tarball $exfat_sha256 \
    https://github.com/relan/exfat/releases/download/v$exfat_version/fuse-exfat-$exfat_version.tar.gz
}

fetch() {
  if [ ! -f "$1" ]; then
    curl -sSfL -o "$1.part" "$3"
    mv "$1.part" "$1"
  fi
  echo "$2  $1" | shasum -a 256 -c - > /dev/null
}

in_image() {
  docker run --rm --platform "$platform" -v "$PWD":/v -e FREETVBOX_MEDIA_CPU="$cpu" \
    -e FREETVBOX_MEDIA_CFLAGS="$cflags" "$image" "$@"
}

build_libraries() {
  local key
  key=$({ image_id "$image"; cat freetvbox-media/libraries.sh freetvbox-media/ffmpeg.patch; echo "$sha256 $cpu $cflags"; } | cache_key)
  [ -f "$libraries/$key" ] && return 0
  rm -rf "$libraries"
  mkdir -p "$libraries"
  if ! cache_fetch "media-$name" "$key" build/media; then
    in_image sh /v/freetvbox-media/libraries.sh $version "/v/$libraries"
    touch "$libraries/$key"
    cache_store "media-$name" "$key" build/media "$name"
  fi
}

build_program() {
  in_image sh -c '
set -eu
. /v/freetvbox-media/sources.sh
mkdir /tmp/exfat
tar xzf "/v/$3" -C /tmp/exfat --strip-components 1
cd /tmp/exfat
exfat_flags="$FREETVBOX_MEDIA_CFLAGS -w -std=gnu99 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 \
  -DFUSE_USE_VERSION=26 -DPACKAGE=\"exfat\" -DVERSION=\"1.4.0\" -Ilibexfat -I. -I/usr/include/fuse \
  -I/v/freetvbox-media"
touch libexfat/config.h
for source in libexfat/*.c; do
  gcc $exfat_flags -Dopen=exfat_device_open -ffunction-sections -fdata-sections -c "$source" \
    -o "/tmp/exfat/$(basename "$source").o"
done
gcc $exfat_flags -ffunction-sections -fdata-sections -c /v/freetvbox-media/exfat_mount.c \
  -o /tmp/exfat/exfat_mount.o
cd /v/freetvbox-media
gcc -std=gnu11 -Wall -Wextra -Werror $FREETVBOX_MEDIA_CFLAGS -ffunction-sections -fdata-sections \
  -I/v/$1/include -static -Wl,--gc-sections -Wl,--wrap=connect -Wl,--wrap=getaddrinfo \
  -Wl,--wrap=mbedtls_platform_entropy_poll -o /v/$2 $media_sources \
  /tmp/exfat/*.o /usr/lib/libfuse.a \
  /v/$1/lib/libavformat.a /v/$1/lib/libavcodec.a /v/$1/lib/libswscale.a /v/$1/lib/libswresample.a /v/$1/lib/libavutil.a \
  -lmbedtls -lmbedx509 -lmbedcrypto -lz -lm
NM=nm sh /v/tools/check-box-program.sh /v/$2
strip /v/$2
ls -l /v/$2 | awk "{print \"SIZE\", \$5}"
' sh "$libraries" "$program" "$exfat_tarball"
}

case $platform in
  linux/arm/v7)
    cpu="--arch=arm --cpu=armv7-a --enable-neon"
    cflags="-Os -marm -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard" ;;
  *)
    cpu="--disable-asm"
    cflags="-O1 -g" ;;
esac
main

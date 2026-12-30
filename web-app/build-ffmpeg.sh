#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
. tools/build-cache.sh
version=7.1.6
sha256=d1406dea139dba8b99409d78222272fe25fe30cc5dad7e11c70874f45e4ed17f
tarball=third-party/ffmpeg-$version.tar.xz
out=build/arm/ffmpeg
[ -f $out/lib/libavformat.a ] && [ $out/lib/libavformat.a -nt web-app/build-ffmpeg.sh ] && exit 0
mkdir -p third-party
if [ ! -f $tarball ]; then
  curl -sSfL -o $tarball.part https://ffmpeg.org/releases/ffmpeg-$version.tar.xz
  mv $tarball.part $tarball
fi
echo "$sha256  $tarball" | shasum -a 256 -c - > /dev/null
docker build -q -t freetvbox-ffmpeg-build web-app/scan > /dev/null
key=$({ image_id freetvbox-ffmpeg-build; cat web-app/build-ffmpeg.sh; } | cache_key)
if cache_fetch ffmpeg $key build/arm; then
  ls $out/lib
  exit 0
fi
docker run --rm -v "$PWD":/v freetvbox-ffmpeg-build sh -c "
set -eu
rm -rf /tmp/ffmpeg /v/$out
mkdir -p /tmp/ffmpeg
tar xJf /v/$tarball -C /tmp/ffmpeg --strip-components 1
cd /tmp/ffmpeg
./configure --prefix=/v/$out --enable-cross-compile --cross-prefix=arm-linux-gnueabihf- \
  --arch=arm --cpu=armv7-a --target-os=linux --disable-asm --disable-runtime-cpudetect \
  --extra-cflags='-marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -fno-pie -U_FILE_OFFSET_BITS' \
  --extra-ldflags=-no-pie --enable-static --disable-shared --disable-everything --disable-programs --disable-doc \
  --disable-network --disable-autodetect --disable-pthreads --disable-protocols \
  --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-postproc \
  --disable-debug --enable-small \
  --enable-demuxer=mpegts --enable-parser=h264,mpegvideo,ac3,mpegaudio,aac,aac_latm --enable-encoder=mjpeg \
  --enable-decoder=h264,mpeg2video,ac3,eac3,mp2,mp2float,mp3,aac,aac_latm > /tmp/configure.log
make -j8 > /dev/null 2>&1 || make
make install > /dev/null
"
cache_store ffmpeg $key build/arm ffmpeg
ls $out/lib

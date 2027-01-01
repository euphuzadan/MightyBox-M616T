#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
. tools/build-cache.sh
commit=5abbcda4d8c82d2d4889452a7056a7bfcd728fc6
sha256=f3c311c2bed4de5b0312286f5b1a0307edf502fa0ed360855eedb044d4247674
tarball=third-party/tvheadend-$commit.tar.gz
image=freetvbox-recorder:$(cache_key < recorder/Dockerfile)
out=build/recorder
program=recorder/freetvbox-recorder

main() {
  fetch_source
  local key
  key=$({ cat recorder/Dockerfile recorder/APKBUILD recorder/*.patch recorder/patches/*.patch recorder/package.sh; echo $sha256; } | cache_key)
  mkdir -p $out
  if [ ! -f $out/$key ] && ! cache_fetch recorder "$key" build; then
    build_package
    touch $out/$key
    cache_store recorder "$key" build recorder
  fi
  cp $out/tvheadend $program
  chmod 755 $program
  docker run --rm -v "$PWD":/v freetvbox-re sh /v/tools/check-box-program.sh "/v/$program"
  ls -l $program | awk '{print "SIZE", $5}'
}

fetch_source() {
  mkdir -p third-party
  if [ ! -f $tarball ]; then
    curl -sSfL -o $tarball.part https://github.com/tvheadend/tvheadend/archive/$commit.tar.gz
    mv $tarball.part $tarball
  fi
  echo "$sha256  $tarball" | shasum -a 256 -c - > /dev/null
}

build_package() {
  rm -rf $out
  mkdir -p $out
  docker build -q --platform linux/arm/v7 -t "$image" recorder > /dev/null
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v "$image" \
    sh /v/recorder/package.sh "/v/$tarball" "/v/$out"
}

main

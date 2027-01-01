#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
platform=${FREETVBOX_MEDIA_PLATFORM:-linux/arm/v7}
program=${FREETVBOX_MEDIA_OUT:-freetvbox-media/freetvbox-media}
network=freetvbox-media-$$
server=freetvbox-media-server-$$
trap 'docker rm -f $server > /dev/null 2>&1; docker network rm $network > /dev/null 2>&1' EXIT
alpine_with() {
  printf 'FROM alpine:3.23\nRUN apk add --no-cache %s\n' "$1"
}
tools=$(alpine_with "ffmpeg python3 exfatprogs openssl" | docker build -q -)
box=$(alpine_with "ffmpeg losetup fuse-exfat exfatprogs python3 iproute2" | docker build -q --platform "$platform" -)
docker run --rm -v "$PWD":/v "$tools" sh /v/freetvbox-media/tests/make-clips.sh /v/build/media/clips
docker run --rm -v "$PWD":/v freetvbox-re sh -c 'cd /v/freetvboxd &&
  arm-linux-gnueabihf-gcc -static -std=gnu11 -Wall -Wextra -Werror -O2 -I. -I/v/ui \
    -o /v/build/media/session-test /v/freetvbox-media/tests/session_test.c media_session.c player_connection.c \
    media_facts.c media_choice.c ts_tracks.c media_picture.c picture.c media_helper.c media_files.c folder_reader.c games_runner.c sha256.c child_limits.c \
    child_output.c apart.c monotonic.c disk_flush.c cjson/cJSON.c -lpthread
  arm-linux-gnueabihf-gcc -static -std=gnu11 -Wall -Wextra -Werror -O2 -I. \
    -o /v/build/media/disk-flush-test tests/disk_flush_test.c monotonic.c -lpthread
  arm-linux-gnueabihf-gcc -static -std=gnu11 -Wall -Wextra -Werror -O2 -I. \
    -o /v/build/media/stick-test /v/freetvbox-media/tests/stick_test.c game_sticks.c game_files.c \
    game_times.c usb_mounts.c media_files.c folder_reader.c mount_watch.c apart.c monotonic.c -lpthread'
cc -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Werror -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Ifreetvbox-media -I"build/media/$(echo "$platform" | tr / -)/include" -o build/media/parsers-test \
  freetvbox-media/tests/parsers_test.c freetvbox-media/home_servers.c freetvbox-media/fetch_client.c \
  freetvbox-media/channel_io.c freetvbox-media/xml_reader.c freetvbox-media/text_lines.c \
  freetvbox-media/web_address.c -lpthread
build/media/parsers-test
docker run --rm -v "$PWD":/v freetvbox-re arm-linux-gnueabihf-gcc -static -std=gnu11 -Wall -Wextra \
  -Werror -O2 -I/v/freetvbox-media -o /v/build/media/address-test \
  /v/freetvbox-media/tests/address_test.c /v/freetvbox-media/address_rules.c
docker run --rm --platform "$platform" -v "$PWD":/v "$(docker images -q "freetvbox-media-$(echo "$platform" | tr / -)" | head -1)" \
  sh -c 'cd /v/freetvbox-media && lib=/v/build/media/$1 && gcc -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Werror -O1 -static \
    -I. -I$lib/include -o /tmp/tail-test tests/tail_test.c text_lines.c web_address.c part_cipher.c \
    $lib/lib/libavformat.a $lib/lib/libavcodec.a $lib/lib/libswresample.a $lib/lib/libavutil.a \
    -lmbedtls -lmbedx509 -lmbedcrypto -lz -lm && /tmp/tail-test' sh "$(echo "$platform" | tr / -)"
docker network create "$network" > /dev/null
docker run -d --privileged --name "$server" --network "$network" -w /v/build/media/clips -v "$PWD":/v \
  "$tools" sleep 3600 > /dev/null
address=$(docker inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' "$server")
public=45.10.10.10
public6=2a0f:9a00::10
home6=2a0e:1c00:0:2a2a::9
own6=2a0e:1c00:0:2a2b::5
own=${address%.*}.$((${address##*.} + 1))
docker exec "$server" sh -c "echo 0 > /proc/sys/net/ipv6/conf/all/disable_ipv6
  echo 0 > /proc/sys/net/ipv6/conf/eth0/disable_ipv6
  echo 0 > /proc/sys/net/ipv6/conf/eth0/accept_dad
  ip addr add $public/32 dev eth0
  ip -6 addr add $public6/64 dev eth0
  ip -6 addr add $home6/64 dev eth0
  ip -6 route add 2a0e:1c00:0:2a00::/56 dev eth0"
docker exec "$server" sh /v/freetvbox-media/tests/make-certificate.sh /v/build/media/secure
docker exec -d "$server" python3 -B /v/freetvbox-media/tests/stream_server.py \
  "$address" "$own" "$public" "$public6" "$home6" \
  /v/build/media/secure/server.pem /v/build/media/secure/server.key
docker exec -d "$server" python3 -B /v/freetvbox-media/tests/server.py "$own"
docker exec -d "$server" python3 -B /v/freetvbox-media/tests/home_server.py "$address"
in_box() {
  docker run --rm --init --privileged --network "$network" --ip "$own" --platform "$platform" -v "$PWD":/v \
    -e SERVER="$address" -e OWN="$own" -e PUBLIC="$public" -e PUBLIC6="$public6" -e HOME6="$home6" -e OWN6="$own6" -e PROGRAM="$program" -e ROUNDS="${ROUNDS:-40}" \
    "$box" sh "/v/freetvbox-media/tests/$1.sh"
}
without_random() {
  docker run --rm --init --privileged --security-opt seccomp=freetvbox-media/tests/no-getrandom.json \
    --network "$network" --platform "$platform" -v "$PWD":/v -e SERVER="$address" -e PUBLIC="$public" \
    -e PROGRAM="$program" "$box" sh /v/freetvbox-media/tests/secure.sh
}
for part in ${PARTS:-secure inside redirects playlists locked}; do
  if [ "$part" = secure ]; then without_random; else in_box "$part"; fi
done

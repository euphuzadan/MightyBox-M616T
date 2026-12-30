#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
platform=${FREETVBOX_MEDIA_PLATFORM:-linux/arm/v7}
program=${FREETVBOX_MEDIA_OUT:-freetvbox-media/freetvbox-media}
network=freetvbox-streams-$$
server=freetvbox-streams-server-$$
public=45.10.10.10
trap 'docker rm -f $server > /dev/null 2>&1; docker network rm $network > /dev/null 2>&1' EXIT
alpine_with() {
  printf 'FROM alpine:3.23\nRUN apk add --no-cache %s\n' "$1"
}
tools=$(alpine_with "ffmpeg python3 exfatprogs openssl" | docker build -q -)
box=$(alpine_with "iproute2" | docker build -q --platform "$platform" -)
mkdir -p build/media
docker run --rm -v "$PWD":/v "$tools" sh /v/freetvbox-media/tests/make-clips.sh /v/build/media/clips
docker run --rm -v "$PWD":/v freetvbox-re sh -c 'cd /v/freetvboxd &&
  arm-linux-gnueabihf-gcc -static -std=gnu11 -Wall -Wextra -Werror -O2 -I. -I/v/ui \
    -o /v/build/media/own-stream-test tests/own_stream_engine_test.c own_stream_engine.c \
    own_stream_session.c player_connection.c own_stream_player.c own_stream_retry.c own_streams.c own_stream_rules.c \
    own_stream_facts.c own_stream_check.c durable_file.c picture.c media_helper.c games_runner.c \
    sha256.c child_limits.c child_output.c monotonic.c disk_flush.c cjson/cJSON.c -lpthread -lm'
docker network create "$network" > /dev/null
docker run -d --privileged --name "$server" --network "$network" -w /v/build/media/clips \
  -v "$PWD":/v "$tools" sleep 900 > /dev/null
address=$(docker inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' "$server")
docker exec "$server" ip addr add $public/32 dev eth0
docker exec -d "$server" python3 -B /v/freetvbox-media/tests/stream_server.py \
  "$address" "$address" $public ::1 ::1
docker run --rm --init --privileged --network "$network" --platform "$platform" -v "$PWD":/v \
  "$box" sh -c "ip route add $public/32 dev eth0 && cp /v/$program /tmp/media-program &&
    until wget -q -T 2 -O /dev/null http://$address:8098/hits; do sleep 1; done &&
    /v/build/media/own-stream-test http://$public:8098 http://$address:8098"

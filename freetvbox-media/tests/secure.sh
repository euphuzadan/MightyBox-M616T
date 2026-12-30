#!/bin/sh
root=/tmp/empty
network=/tmp/network
secure=https://public.test:8443
plain=http://public.test:8098
failures=0
mkdir -p $root $network/etc
chmod 0555 $root
cp "/v/$PROGRAM" /tmp/media-program
cp /v/build/media/secure/authority.pem $network/etc/ca.pem
echo "nameserver $SERVER" > $network/etc/resolv.conf
ip route add $PUBLIC/32 dev eth0

has() {
  case "$3" in *"$2"*) echo "ok $1" ;; *)
    echo "FAIL $1: no [$2] in [$3]"
    failures=$((failures + 1)) ;;
  esac
}
probe() { /tmp/media-program probe --root $root --network-root $network --public-only 1 --address "$1" 2> /dev/null; }

number=0
until wget -q -T 2 -O /dev/null http://$SERVER:8098/hits || [ $number -ge 30 ]; do number=$((number + 1)); sleep 1; done
has "this kernel has no getrandom" "Function not implemented" "$(python3 -c 'import os; os.getrandom(8)' 2>&1)"
has "the network folder has no device files" "none" "$(find $network ! -type d ! -type f | grep . || echo none)"
has "an https address plays" '"kind":"music","plays":true' "$(probe $secure/file/song.mp3)"
has "an https playlist plays" '"plays":true' "$(probe $secure/whole.m3u8)"
has "a redirect to https plays" '"plays":true' "$(probe "$plain/to?$secure/file/song.mp3")"
/tmp/media-program play --root $root --network-root $network --public-only 1 --address $secure/file/song.mp3 3> /dev/null 2> /dev/null | wc -c > /tmp/size
has "the stream arrives" yes "$([ "$(cat /tmp/size)" -gt 100000 ] && echo yes)"
cp /v/build/media/secure/other.pem $network/etc/ca.pem
has "a certificate from an unknown authority" '"plays":false,"refusal":"certificate"' "$(probe $secure/file/song.mp3)"
cp /v/build/media/secure/authority.pem $network/etc/ca.pem
mount --bind /dev/zero /dev/urandom
has "a wrong device is no random source" '"plays":false,"refusal":"no_random"' "$(probe $secure/file/song.mp3)"
has "http needs no random source" '"plays":true' "$(probe $plain/file/song.mp3)"
umount -l /dev/urandom
mount --bind /dev/zero /dev/random
has "a source that may not be ready is refused" '"refusal":"no_random"' "$(probe $secure/file/song.mp3)"
umount -l /dev/random
has "it plays again" '"plays":true' "$(probe $secure/file/song.mp3)"
echo "secure streams: $failures failed"
[ $failures -eq 0 ]

clips=/v/build/media/clips
out=/tmp/out
root=/tmp/empty
network=/tmp/network
failures=0
passed=0
mkdir -p $out $root $network/etc
cp /etc/resolv.conf $network/etc/resolv.conf
cp /etc/ssl/certs/ca-certificates.crt $network/etc/ca.pem
chmod 0555 $root
cp "/v/$PROGRAM" /tmp/media-program
media=/tmp/media-program
groups=/v/freetvbox-media/tests/ac3_groups.py

expect() {
  if [ "$2" = "$3" ]; then passed=$((passed + 1)); else
    echo "FAIL $1: wanted [$2], got [$3]"
    failures=$((failures + 1))
  fi
}

has() {
  case "$3" in *"$2"*) passed=$((passed + 1)) ;; *)
    echo "FAIL $1: no [$2] in [$3]"
    failures=$((failures + 1)) ;;
  esac
}

probe() { $media probe --root $root < "$clips/$1" 2> /dev/null; }
play() {
  local clip=$1
  shift
  piped $media play --root $root "$@" < "$clips/$clip"
}
address() {
  mode=$1
  shift
  $media $mode --root $root --network-root $network "$@" 2> /dev/null
}
piped() {
  rm -f $out/a $out/b
  mkfifo $out/a $out/b
  cat $out/a > $out/play.ts &
  local stream=$!
  cat $out/b > $out/lines &
  local text=$!
  "$@" > $out/a 3> $out/b 2> /dev/null
  local code=$?
  wait $stream $text
  return $code
}
frames() { ffprobe -v error -count_packets -select_streams v -show_entries stream=nb_read_packets -of csv=p=0 $out/play.ts | head -1 | tr -d ','; }
first_time() { ffprobe -v error -select_streams "$1" -show_entries packet=pts_time -of csv=p=0 $out/play.ts | sort -n | head -1 | cut -d. -f1 | tr -d ','; }
decode_errors() { ffmpeg -v error -i $out/play.ts -f null - 2>&1 | grep -vc 'zzz'; }

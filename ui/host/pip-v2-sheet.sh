#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
captures=build/host-1080
out=${1:?Use: pip-v2-sheet.sh <sheet path without -N.png>}
work=build/pip-v2-sheet
font=ui/fonts/Figtree-Bold.ttf
bg=0x0b1117
rm -rf "$work" && mkdir -p "$work"

text_file() {
  printf '%s' "$2" > "$work/$1.txt"
  echo "$work/$1.txt"
}

frame() {
  local name=$1 file=$2 label=$3
  local text=$(text_file "$name" "$label")
  ffmpeg -loglevel error -y -i "$captures/$file.png" -vf "scale=940:529:flags=lanczos,\
pad=940:599:0:70:color=$bg,drawtext=fontfile=$font:textfile=$text:fontsize=30:fontcolor=white:x=0:y=20" \
    "$work/$name.png"
}

tile() {
  local name=$1 file=$2 x=$3 y=$4 label=$5
  local text=$(text_file "$name" "$label")
  ffmpeg -loglevel error -y -i "$captures/$file.png" -vf "crop=135:84:$x:$y,\
scale=360:224:flags=neighbor,pad=384:270:0:46:color=$bg,\
drawtext=fontfile=$font:textfile=$text:fontsize=24:fontcolor=0xa9b4be:x=0:y=10" "$work/$name.png"
}

row() {
  local name=$1
  shift
  local inputs=() joined="" i=0
  for tile in "$@"; do
    inputs+=(-i "$work/$tile.png")
    joined="$joined[$i]"
    i=$((i + 1))
  done
  ffmpeg -loglevel error -y "${inputs[@]}" -filter_complex "${joined}hstack=inputs=$i" \
    "$work/$name.png"
}

strip() {
  local name=$1 label=$2
  shift 2
  local inputs=() joined="" i=0
  for part in "$@"; do
    inputs+=(-i "$work/$part.png")
    joined="$joined[$i]"
    i=$((i + 1))
  done
  local text=$(text_file "$name" "$label")
  ffmpeg -loglevel error -y "${inputs[@]}" -filter_complex "${joined}vstack=inputs=$i,\
pad=1900:ih+70:0:70:color=$bg,drawtext=fontfile=$font:textfile=$text:fontsize=30:fontcolor=white:x=0:y=20" \
    "$work/$name.png"
}

pair() {
  ffmpeg -loglevel error -y -i "$work/$2.png" -i "$work/$3.png" \
    -filter_complex "[0]pad=960:599:0:0:color=$bg[a];[a][1]hstack" "$work/$1.png"
}

sheet() {
  local file=$1
  shift
  local inputs=() filters="" joined="" i=0
  for part in "$@"; do
    inputs+=(-i "$work/$part.png")
    filters="$filters[$i]pad=1980:ih+40:40:40:color=$bg[p$i];"
    joined="$joined[p$i]"
    i=$((i + 1))
  done
  ffmpeg -loglevel error -y "${inputs[@]}" \
    -filter_complex "${filters}${joined}vstack=inputs=$i,pad=iw:ih+40:0:0:color=$bg" "$file"
}

edge_tiles() {
  local kind pic focus name sound
  for kind in bare shadow light dark; do
    for pic in bright dark; do
      for focus in big window; do
        case $kind in
          bare) name=Bare ;;
          shadow) name=Shadow ;;
          light) name="Light frame" ;;
          dark) name="Dark frame" ;;
        esac
        [ $focus = window ] && sound="sound in window" || sound="sound on big"
        tile e-$kind-$pic-$focus pv2-13-$kind-$pic-$focus 1218 918 "$name, $sound"
      done
    done
  done
  for pic in bright dark; do
    for focus in big window; do
      row r13-$pic-$focus e-bare-$pic-$focus e-shadow-$pic-$focus e-light-$pic-$focus \
        e-dark-$pic-$focus
    done
  done
}

frame f01 pv2-01-bottom-right-big-focused "1 - Sound on the big picture: bare window (recommended)"
frame f02 pv2-02-bottom-left-window-focused "2 - Sound in the window: teal outline, speaker (recommended)"
frame f04 pv2-04-banner-bottom-left "4 - Banner beside a bottom-left window, label above it"
frame f05 pv2-05-banner-four-hints-bottom-right "5 - Banner with four hints, bottom-right window"
frame f06 pv2-06-details-narrow-bottom-left "6 - Details: narrow panel beside the window (recommended)"
frame f07 pv2-07b-details-full-top-left-four-hints "7 - Details: window moved up, full panel, 3 synopsis lines"
frame f08 pv2-08-top-right-volume-and-message "8 - Top-right window: volume and message move left"
frame f08b pv2-08b-top-right-message-alone "8b - Top-right window: a message centres in the free space"
frame f09 pv2-09-subtitles-bottom-right "9 - Subtitles beside a bottom-right window"
frame f09b pv2-09b-subtitles-four-rows-large-bottom-right "9b - Four rows of large subtitles"
frame f10 pv2-10-voice-bottom-left "10 - Voice card beside a bottom-left window"
frame f11 pv2-11-live-list-window-row "11 - Live TV list: window mark on ABC NEWS"
frame f11b pv2-11b-live-list-on-window-row "11b - On the window's own row: no picture in picture hint"
frame f12 pv2-12-radio-top-right "12 - Radio: station details move clear of the window"
edge_tiles
strip f13 "13 - Window edge at 4x, bright pictures, then dark pictures: bare (recommended)" \
  r13-bright-big r13-bright-window r13-dark-big r13-dark-window
pair p0102 f01 f02
pair p0405 f04 f05
pair p0607 f06 f07
pair p0808b f08 f08b
pair p0909b f09 f09b
pair p1011 f10 f11
pair p11b12 f11b f12
sheet "$out-1.png" p0102 p0405
sheet "$out-2.png" p0607 p0808b p0909b
sheet "$out-3.png" p1011 p11b12 f13

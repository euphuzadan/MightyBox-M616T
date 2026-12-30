#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/golf-review
tiles=$out/tiles
font=ui/fonts/Figtree-SemiBold.ttf
lvgl=${1:?"Use: freetvbox-games/build-golf-review.sh <LVGL clip folder from FREETVBOX_GOLF_LVGL_CLIP>"}
board=build/board-host
holes="07 13 16 17 18"
mkdir -p $out
label() {
  echo "pad=900:600:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$1':fontcolor=white:fontsize=30:x=20:y=16"
}
label_tile() {
  ffmpeg -v error -y -i "$1" -vf "scale=450:270:force_original_aspect_ratio=decrease,pad=450:270:(ow-iw)/2:(oh-ih)/2:color=0x26323e,pad=450:330:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$2':fontcolor=white:fontsize=19:x=10:y=8,drawtext=fontfile=$font:text='$3':fontcolor=0xa9b4be:fontsize=17:x=10:y=34,format=rgb24" \
    $tiles/tile-$(printf '%03d' $n).png
  n=$((n + 1))
}
cut_cell() {
  top=$(head -1 $1.txt | cut -d' ' -f2)
  set -- $(grep "^$2 " $1.txt) "$1" "$3"
  ffmpeg -v error -y -i $6.jpg -filter_complex "[0:v]crop=$4:$5:$2:$3[c];[0:v]crop=$4:$5:$2:$(($3 + top)),format=gray[a];[c][a]alphamerge[s];color=c=0x26323e:s=$4x$5[bg];[bg][s]overlay=shortest=1" \
    -frames:v 1 $tiles/cell.png
  label_tile $tiles/cell.png "$1" "$7"
}
zoom_tile() {
  ffmpeg -v error -y -i $2 -vf "crop=$3,scale=iw*4:ih*4:flags=neighbor" $tiles/zoom.png
  label_tile $tiles/zoom.png "$1" "$4"
}
reference() {
  rm -rf $tiles && mkdir -p $tiles
  n=0
  golf=ui/art/sprites/golf-1080
  objects="r3-golf-objects-1.png (round 3)"
  effects="r3-golf-effects-1.png (round 3)"
  for name in tee ball cup flag coin bumper post mouth; do cut_cell $golf $name "$objects"; done
  for degrees in 0 45 90 135 180 225 270 315; do
    cut_cell $golf exit-$degrees "$objects, turned by 45 degrees"
  done
  cut_cell $golf windmill-hub "$objects, hub of the windmill"
  cut_cell $golf windmill-sail "$objects, one sail, sized to the bar"
  for length in 40 50 55; do cut_cell $golf gate-$length "$objects, sized to the gate"; done
  cut_cell $golf mound-120 "$effects"
  cut_cell $golf bowl-120 "$effects"
  cut_cell $golf bowl-130 "$effects"
  cut_cell $golf ramp "$effects, cut to the ramp area"
  cut_cell $golf ball-smooth "r15-golf-ball-1.png, dimples drawn over it"
  cut_cell $golf rail-109 "r15-golf-rail-1.png, cut to the rail hitbox"
  for name in dust splash ripple wake; do cut_cell $golf $name "r15-golf-tracks-1.png"; done
  cut_cell $golf confetti "$effects"
  label_tile ui/art/fields/golf-1080-felt.jpg "felt tile" "r15-golf-turf-2.png, tiled in the lane"
  label_tile ui/art/fields/golf-1080-sand.jpg "sand tile" "r5-golf-sand-1.png (round 5), tiled and clipped"
  label_tile ui/art/fields/golf-1080-water.jpg "water tile" "r5-golf-water-1.png (round 5), tiled and clipped"
  label_tile ui/art/fields/golf.jpg "carpet" "fields/golf.jpg, behind the course"
  marks=ui/art/sprites/golf
  cut_cell $marks golf-star "hud-marks/raw/golf-1.png"
  cut_cell $marks golf-star-used "hud-marks/raw/golf-1.png"
  for name in golf-gauge-frame golf-gauge-fill golf-gauge-marker; do
    cut_cell $marks $name "hud-marks/raw/golf-gauge-felt-1.png, LVGL HUD"
  done
  for name in hole-in-one eagle birdie par bogey; do
    cut_cell ui/art/end-titles/titles $name "end-titles/titles.jpg, hole card title"
  done
  shots=$board/golf
  label_tile $shots/golf-sprites-art-720p-hole-17-aim.png "Aim - hole 17" "aim dots drawn, mound r3-golf-effects"
  label_tile $shots/golf-sprites-art-720p-hole-07-roll.png "Putt - hole 7" "bumpers r3-golf-objects"
  label_tile $shots/golf-sprites-art-720p-hole-16-holed.png "Sink - hole in one" "confetti r3-golf-effects, title end-titles"
  label_tile $shots/golf-sprites-art-720p-hole-18-roll.png "Windmill - hole 18" "hub and sails r3-golf-objects, bar drawn"
  label_tile $shots/golf-sprites-art-720p-hole-13-roll.png "Tunnel - hole 13" "mouth and exit $objects"
  label_tile $shots/golf-sprites-art-720p-hole-17-round-scorecard.png "Scorecard after hole 17" "stars hud-marks golf-1.png, card drawn"
  label_tile $shots/golf-sprites-plain-720p-hole-17-aim.png "Simple look, same scene" "drawn shapes, no art"
  hud=${GOLF_REVIEW_HUD:-build/gauge}
  for p in 0 50 100; do
    zoom_tile "Power gauge ${p} percent, 4x" $hud-1/hud-art-golf-gauge-$p.bmp 80:120:1118:470 \
      "golf-gauge-felt-1.png, fill clipped to the channel"
  done
  for hole in $(seq -w 1 18); do
    for look in art plain; do
      label_tile $shots/golf-sprites-$look-720p-hole-$hole-aim.png "Hole $hole, $look, 720p" \
        "$([ $look = art ] && echo 'final/golf art, felt B, drawn rim' || echo 'drawn shapes, no art')"
    done
  done
  ffmpeg -v error -y -i $tiles/tile-%03d.png -vf "tile=4x$(((n + 3) / 4)):padding=6:color=0x0b1117" \
    -frames:v 1 -q:v 3 $out/golf-sheet.jpg
  rm -rf $tiles
}
clip() {
  graph="[0:v]crop=900:540:190:120,$(label 'LVGL Mini golf, plain')[a];[1:v]$(label 'Sprite Mini golf, plain')[b]"
  graph="$graph;[2:v]$(label 'Sprite Mini golf, painted art')[c];[a][b]hstack[top]"
  graph="$graph;[c]pad=1800:600:450:0:color=0x0b1117[bottom];[top][bottom]vstack,format=yuv420p"
  ffmpeg -v error -y -framerate 50 -i $lvgl/golf-lvgl-clip-%04d.bmp \
    -framerate 50 -i $board/golf-clip/golf-clip-plain-%04d.png \
    -framerate 50 -i $board/golf-clip/golf-clip-art-%04d.png \
    -filter_complex "$graph" -c:v libx264 -crf 20 $out/golf-side-by-side.mp4
}
tile() {
  ffmpeg -v error -y -i $board/golf/$1 \
    -vf "scale=450:270,pad=450:310:0:40:color=0x0b1117,drawtext=fontfile=$font:text='$2':fontcolor=white:fontsize=20:x=10:y=10" \
    $tiles/tile-$3.png
}
gauge() {
  hud=${GOLF_REVIEW_HUD:-build/gauge}
  for p in 0 3 50 100; do
    ffmpeg -v error -y -i $hud-1/hud-art-golf-gauge-$p.bmp \
      -vf "crop=80:90:1118:500,scale=320:360:flags=neighbor" $tiles/g720-$p.png
    ffmpeg -v error -y -i $hud-1.5/hud-art-golf-gauge-$p.bmp \
      -vf "crop=120:120:1677:770,scale=480:480:flags=neighbor" $tiles/g1080-$p.png
  done
  for size in 720 1080; do
    ffmpeg -v error -y -i $tiles/g$size-0.png -i $tiles/g$size-3.png -i $tiles/g$size-50.png \
      -i $tiles/g$size-100.png -filter_complex "hstack=4,pad=iw:ih+60:0:60:color=0x0b1117,drawtext=fontfile=$font:text='Gauge base x4, ${size}p, 0, 3, 50 and 100 percent':fontcolor=white:fontsize=30:x=16:y=14" \
      $tiles/gauge-$size.png
  done
  ffmpeg -v error -y -i $tiles/gauge-720.png -i $tiles/gauge-1080.png \
    -filter_complex "[0:v]pad=1920:ih:0:0:color=0x0b1117[a];[a][1:v]vstack" $tiles/gauge.png
}
objects() {
  [ -s $out/objects.txt ] && return
  $board/golf-capture $out 1350 810 art holes | grep '^GOLF OBJECT' > $out/objects.txt
  rm -f $out/*.png
}
labelled() {
  hole=$(echo $1 | sed 's/^0//')
  marks=$(grep "HOLE=$hole " $out/objects.txt | sed -E 's/.* X=([0-9]+) Y=([0-9]+) SOURCE=(.*)/\1 \2 \3/' |
    while read -r x y source; do
      printf "drawbox=x=%d:y=%d:w=7:h=7:color=0xff3060@1:t=fill," $((x - 3)) $((y - 3))
      printf "drawtext=fontfile=%s:text='%s':fontcolor=white:fontsize=24:box=1:boxcolor=0x0b1117@0.8:boxborderw=4:x=%d:y=%d," \
        "$font" "$source" $((x + 8)) $((y - 12))
    done)
  ffmpeg -v error -y -i $board/golf/golf-sprites-art-1080p-hole-$1-aim.png \
    -vf "${marks}scale=900:540,pad=900:580:0:40:color=0x0b1117,drawtext=fontfile=$font:text='Hole $hole, painted, 1080p, each object labelled with its source art':fontcolor=white:fontsize=20:x=10:y=10" \
    $tiles/big-$1.png
}
sheet() {
  rm -rf $tiles && mkdir -p $tiles
  n=0
  for hole in $holes; do
    for size in 720 1080; do
      for look in art plain; do
        tile golf-sprites-$look-${size}p-hole-$hole-aim.png "Hole $hole, $look, ${size}p" $(printf '%03d' $n)
        n=$((n + 1))
      done
    done
  done
  for moment in roll holed scorecard; do
    for look in art plain; do
      tile golf-sprites-$look-720p-hole-17-$moment.png "Hole 17 $moment, $look, 720p" $(printf '%03d' $n)
      n=$((n + 1))
    done
  done
  for hole in 16 18; do
    tile golf-sprites-art-1080p-hole-$hole-holed.png "Hole $hole holed, art, 1080p" $(printf '%03d' $n)
    n=$((n + 1))
  done
  ffmpeg -v error -y -i $tiles/tile-%03d.png -vf "tile=4x7:padding=6:color=0x0b1117" \
    -frames:v 1 $tiles/grid.png
  objects
  for hole in $holes; do labelled $hole; done
  ffmpeg -v error -y -f lavfi -i color=0x0b1117:s=900x580:d=1 -frames:v 1 \
    -vf "drawtext=fontfile=$font:textfile=freetvbox-games/golf-review-legend.txt:fontcolor=white:fontsize=19:line_spacing=12:x=16:y=16" \
    $tiles/legend.png
  ffmpeg -v error -y -i $tiles/big-07.png -i $tiles/big-13.png -i $tiles/big-16.png \
    -i $tiles/big-17.png -i $tiles/big-18.png -i $tiles/legend.png \
    -filter_complex "[0:v][1:v]hstack[a];[2:v][3:v]hstack[b];[4:v][5:v]hstack[c];[a][b][c]vstack=3" \
    $tiles/labelled.png
  gauge
  width=$(ffprobe -v error -show_entries stream=width -of csv=p=0 $tiles/grid.png)
  ffmpeg -v error -y -i $tiles/grid.png -i $tiles/labelled.png -i $tiles/gauge.png \
    -filter_complex "[1:v]pad=$width:ih:(ow-iw)/2:0:color=0x0b1117[b];[2:v]scale=$width:-2,pad=$width:ih:0:0:color=0x0b1117[c];[0:v][b][c]vstack=3" \
    -q:v 3 $out/golf-sprites-sheet.jpg
  rm -rf $tiles
}
objects
[ "${GOLF_REVIEW_OBJECTS_ONLY:-}" ] && exit 0
clip
sheet
reference
echo $out

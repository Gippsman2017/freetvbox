#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/racer-review
tiles=$out/tiles
font=ui/fonts/Figtree-SemiBold.ttf
lvgl=${1:?"Use - freetvbox-games/build-racer-review.sh <LVGL clip folder from FREETVBOX_RACER_LVGL_CLIP>"}
board=build/board-host
mkdir -p $out
label() {
  echo "pad=900:600:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$1':fontcolor=white:fontsize=30:x=20:y=16"
}
clip() {
  graph="[0:v]crop=900:540:190:120,$(label 'LVGL Racer, plain')[a];[1:v]$(label 'Sprite Racer, plain')[b]"
  graph="$graph;[2:v]$(label 'Sprite Racer, painted art')[c];[a][b]hstack[top]"
  graph="$graph;[c]pad=1800:600:450:0:color=0x0b1117[bottom];[top][bottom]vstack,format=yuv420p"
  ffmpeg -v error -y -framerate 50 -i $lvgl/racer-lvgl-clip-%04d.png \
    -framerate 50 -i $board/racer-clip/racer-clip-plain-%04d.png \
    -framerate 50 -i $board/racer-clip/racer-clip-art-%04d.png \
    -filter_complex "$graph" -c:v libx264 -crf 20 $out/racer-side-by-side.mp4
}
label_tile() {
  ffmpeg -v error -y -i "$1" -vf "scale=450:270:force_original_aspect_ratio=decrease,pad=450:270:(ow-iw)/2:(oh-ih)/2:color=0x26323e,pad=450:330:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$2':fontcolor=white:fontsize=19:x=10:y=8,drawtext=fontfile=$font:text='$3':fontcolor=0xa9b4be:fontsize=17:x=10:y=34,format=rgb24" \
    $tiles/tile-$(printf '%03d' $n).png
  n=$((n + 1))
}
pad_row() {
  while [ $((n % 4)) -ne 0 ]; do
    ffmpeg -v error -y -f lavfi -i color=c=0x0b1117:s=450x330 -frames:v 1 \
      $tiles/tile-$(printf '%03d' $n).png
    n=$((n + 1))
  done
}
cell() {
  atlas=ui/art/sprites/racer-1080-objects
  top=$(head -1 $atlas.txt | cut -d' ' -f2)
  set -- $(grep "^$1 " $atlas.txt) "$2"
  ffmpeg -v error -y -i $atlas.jpg -filter_complex "[0:v]crop=$4:$5:$2:$3[c];[0:v]crop=$4:$5:$2:$(($3 + top)),format=gray[a];[c][a]alphamerge[s];color=c=0x26323e:s=$4x$5[bg];[bg][s]overlay=shortest=1" \
    -frames:v 1 $tiles/cell.png
  label_tile $tiles/cell.png "$1" "$6"
}
sheet() {
  rm -rf $tiles && mkdir -p $tiles
  n=0
  cars="racer-cars-1.png (batch1)"
  kit="racer-kit-1.png (batch1)"
  cell car-player "$cars"
  cell car-player-left-4 "$cars, turned 4 degrees"
  cell car-player-right-4 "$cars, turned 4 degrees"
  cell flame-burn-1 "r10-racer-flames-1.png (round 10)"
  cell car-blue-1 "$cars"
  cell car-orange-1 "$cars"
  cell chip-1 "$kit"
  cell cone-1 "$kit"
  cell barrier-1 "$kit"
  cell log-1 "$kit"
  cell sand-1 "$kit"
  cell ice-1 "$kit"
  cell ramp-1 "$kit"
  cell chevron-1 "$kit, cut from the ramp"
  for star in 1 2 3; do
    cell star-$star "r2-racer-sky-items-1.png (round 2), night glint"
  done
  for look in spin skid flip; do
    for frame in 1 2 3 4 5; do
      cell crash-$look-$frame "r2-racer-crash-$look-1.png (round 2)"
    done
  done
  boards=${FREETVBOX_MEDIA:-$HOME/code/furey/freetvbox-media}/game-art/boards/raw
  for land in coast forest city snow; do
    label_tile $boards/r8-racer-ground-$land-1.png "$land ground tile" "r8-racer-ground-$land-1.png (round 8, new)"
  done
  scenes=$board/racer-objects
  label_tile $scenes/racer-objects-art-720p-cars-chips-boost.png "Coast day - cars, chips, boost" "$cars, $kit, final/racer"
  label_tile $scenes/racer-objects-art-720p-log-sand-ice.png "Desert dusk - log, sand" "$kit, final/racer"
  label_tile $scenes/racer-objects-art-720p-road-works.png "City day - road works, cones" "$kit, final/racer"
  label_tile $scenes/racer-objects-art-720p-ramps-gap.png "Forest - ramps, chevrons, gap cones" "$kit, final/racer"
  label_tile $scenes/racer-objects-art-720p-brake.png "Snow - brake glow, ice" "$cars, $kit, glow drawn"
  label_tile $scenes/racer-objects-art-720p-signal-night.png "City night - cars, signal, glints" "$cars, r2-racer-sky-items-1.png, signal drawn"
  label_tile $scenes/racer-objects-art-720p-crash-car-12.png "Crash into a car - spin" "r2-racer-crash-spin-1.png, shards drawn"
  label_tile $scenes/racer-objects-art-720p-crash-log-12.png "Crash into a log - skid" "r2-racer-crash-skid-1.png, shards drawn"
  label_tile $scenes/racer-objects-art-720p-crash-gap-12.png "Fall into a gap - flip" "r2-racer-crash-flip-1.png, shards drawn"
  label_tile $scenes/racer-objects-art-720p-crash-car-again-12.png "Next car crash - skid" "crashes take turns"
  label_tile $scenes/racer-objects-art-720p-crash-car-third-12.png "Third car crash - flip" "crashes take turns"
  label_tile $scenes/racer-objects-plain-720p-cars-chips-boost.png "Simple look, same scene" "drawn shapes, no art"
  pad_row
  for light in day dusk night dawn; do
    ffmpeg -v error -y -i $scenes/racer-lights-art-720p-$light-cars.png \
      -i $scenes/racer-lights-art-720p-$light-crash.png \
      -filter_complex "[0:v]crop=300:225:300:315[a];[1:v]crop=420:225:240:315[b];[a][b]hstack" \
      $tiles/light.png
    label_tile $tiles/light.png "Player car and crash at $light" "lit at load, skid crash, lamp glow at night"
  done
  for land in coast desert forest city snow; do
    for light in day dusk night dawn; do
      ground="r8-racer-ground-$land-1.png ground"
      [ $land = desert ] && ground="r5-golf-sand-1.png ground"
      label_tile $board/racer/racer-sprites-art-720p-$land-$light.png "$land $light, 720p" \
        "final/racer skies, road, props, $ground"
    done
  done
  ffmpeg -v error -y -i $tiles/tile-%03d.png -vf "tile=4x$(((n + 3) / 4)):padding=6:color=0x0b1117" \
    -frames:v 1 -q:v 3 $out/racer-sprites-sheet.jpg
  rm -rf $tiles
}
approach() {
  zoom="scale=900:600:flags=neighbor,pad=900:660:0:60:color=0x0b1117"
  graph="[0:v]split[a][b];[a]crop=225:150:470:160,$zoom,drawtext=fontfile=$font:text='Palm, 4x zoom, every frame':fontcolor=white:fontsize=30:x=20:y=16[p]"
  graph="$graph;[b]crop=225:150:300:170,$zoom,drawtext=fontfile=$font:text='Blue car, 4x zoom, every frame':fontcolor=white:fontsize=30:x=20:y=16[c]"
  graph="$graph;[p][c]hstack,format=yuv420p"
  ffmpeg -v error -y -framerate 12.5 -i $board/racer-approach/racer-approach-art-%04d.png \
    -filter_complex "$graph" -r 25 -c:v libx264 -crf 18 $out/racer-approach-slow.mp4
}
clip
sheet
approach
echo $out

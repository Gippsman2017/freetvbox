#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/tennis-review
tiles=$out/tiles
font=ui/fonts/Figtree-SemiBold.ttf
lvgl=${1:?"Use: freetvbox-games/build-tennis-review.sh <LVGL clip folder> <sprite capture folder>"}
captures=${2:?"Use: freetvbox-games/build-tennis-review.sh <LVGL clip folder> <sprite capture folder>"}
board=build/board-host
mkdir -p $out
label() {
  echo "pad=900:600:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$1':fontcolor=white:fontsize=30:x=20:y=16"
}
clip() {
  graph="[0:v]crop=900:540:190:120,$(label 'LVGL Tennis, plain')[a];[1:v]$(label 'Sprite Tennis, plain')[b]"
  graph="$graph;[2:v]$(label 'Sprite Tennis, painted art')[c];[a][b]hstack[top]"
  graph="$graph;[c]pad=1800:600:450:0:color=0x0b1117[bottom];[top][bottom]vstack,format=yuv420p"
  ffmpeg -v error -y -framerate 50 -i $lvgl/tennis-lvgl-clip-%04d.png \
    -framerate 50 -i $board/tennis-clip/tennis-clip-plain-%04d.png \
    -framerate 50 -i $board/tennis-clip/tennis-clip-art-%04d.png \
    -filter_complex "$graph" -c:v libx264 -crf 20 $out/tennis-side-by-side.mp4
}
label_tile() {
  ffmpeg -v error -y -i "$1" -vf "scale=450:270:force_original_aspect_ratio=decrease,pad=450:270:(ow-iw)/2:(oh-ih)/2:color=0x26323e,pad=450:330:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$2':fontcolor=white:fontsize=19:x=10:y=8,drawtext=fontfile=$font:text='$3':fontcolor=0xa9b4be:fontsize=17:x=10:y=34,format=rgb24" \
    $tiles/tile-$(printf '%03d' $n).png
  n=$((n + 1))
}
cell() {
  atlas=ui/art/sprites/tennis-kit
  top=$(head -1 $atlas.txt | cut -d' ' -f2)
  set -- $(grep "^$1 " $atlas.txt) "$2"
  ffmpeg -v error -y -i $atlas.jpg -filter_complex "[0:v]crop=$4:$5:$2:$3[c];[0:v]crop=$4:$5:$2:$(($3 + top)),format=gray[a];[c][a]alphamerge[s];color=c=0x26323e:s=$4x$5[bg];[bg][s]overlay=shortest=1" \
    -frames:v 1 $tiles/cell.png
  label_tile $tiles/cell.png "$1" "$6"
}
sheet() {
  rm -rf $tiles && mkdir -p $tiles
  n=0
  kit="tennis-kit-1.png (boards raw)"
  for name in paddle-player paddle-computer ball dust; do
    cell $name "$kit"
  done
  for name in ball-slice ball-smash point-flash point-burst; do
    cell $name "r8-tennis-shots-1.png (boards raw)"
  done
  cell net "r7-tennis-net-2.png (boards raw), chosen"
  raws="tennis-a tennis-b tennis-c r2-tennis-grass r2-tennis-indoor r2-tennis-roof"
  match=1
  for raw in $raws; do
    label_tile ui/art/fields/tennis-court-$match.jpg "court-$match" "$raw-court-1.png, final/tennis"
    label_tile ui/art/fields/tennis-stand-$match.jpg "stand-$match" "$raw-surround-1.png, final/tennis"
    match=$((match + 1))
  done
  scenes=$board/tennis
  label_tile $scenes/tennis-objects-art-720p-slice.png "Slice ball and ghosts" "ball-slice, r8-tennis-shots-1.png"
  label_tile $scenes/tennis-objects-art-720p-smash.png "Smash glow on the paddle" "paddle-player, orange glow drawn on the art"
  label_tile $scenes/tennis-objects-art-720p-point.png "Point won - back line flash" "point-flash, point-burst, r8-tennis-shots-1.png"
  label_tile $scenes/tennis-objects-art-720p-dust.png "Serve - dust" "dust, tennis-kit-1.png, new effect"
  label_tile $captures/tennis-sprites-game-over.png "Match lost - game over card" "TV app card over the board still"
  for match in 1 2 3 4 5 6; do
    label_tile $captures/tennis-sprites-art-720p-match-$match.png "Match $match, 720p, painted" \
      "court-$match, stand-$match, kit, net; lines, shadow, ring drawn"
    label_tile $captures/tennis-sprites-plain-720p-match-$match.png "Match $match, 720p, simple" \
      "drawn shapes, no art"
  done
  ffmpeg -v error -y -i $tiles/tile-%03d.png -vf "tile=4x$(((n + 3) / 4)):padding=6:color=0x0b1117" \
    -frames:v 1 -q:v 3 $out/tennis-sheet.jpg
  rm -rf $tiles
}
clip
sheet
echo $out

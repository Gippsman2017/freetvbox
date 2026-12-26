#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/runner-review
tiles=$out/tiles
work=$out/work
font=ui/fonts/Figtree-SemiBold.ttf
atlas=ui/art/sprites/runner
board=build/board-host/runner-sheet
rm -rf $tiles $work && mkdir -p $tiles $work
n=0
label_tile() {
  ffmpeg -v error -y -i "$1" -vf "scale=450:270:force_original_aspect_ratio=decrease,pad=450:270:(ow-iw)/2:(oh-ih)/2:color=0x26323e,pad=450:330:0:60:color=0x0b1117,drawtext=fontfile=$font:text='$2':fontcolor=white:fontsize=19:x=10:y=8,drawtext=fontfile=$font:text='$3':fontcolor=0xa9b4be:fontsize=17:x=10:y=34,format=rgb24" \
    $tiles/tile-$(printf '%03d' $n).png
  n=$((n + 1))
}
source_of() {
  case $1 in
    shield-mark) echo "shield crest (game-art/runner/shield-marks)" ;;
    runner-life*) echo "hearts (game-art/hud-marks)" ;;
    shield) echo "bubble (runner-art-full, recoloured teal)" ;;
    beam|beam-base|hero-white|shimmer|shock) echo "beam-in (runner-art-full arrive, beam)" ;;
    sparkle|impact|shatter|death|dust|debris-*) echo "effects (runner-art-full glow, death, debris, dust)" ;;
    *) echo "runner-art-full" ;;
  esac
}
cell_png() {
  set -- $(grep "^$1 " $atlas.txt) "$2"
  ffmpeg -v error -y -i $atlas.jpg -filter_complex "[0:v]crop=$4:$5:$2:$3[c];[0:v]crop=$4:$5:$2:$(($3 + top)),format=gray[a];[c][a]alphamerge[s];color=c=0x26323e:s=$4x$5[bg];[bg][s]overlay=shortest=1,format=rgb24" \
    -frames:v 1 $6
}
group_tile() {
  cells=$(awk -v g="$1" '$1 == g || $1 ~ "^"g"-[0-9]+$" {print $1}' $atlas.txt)
  count=$(echo "$cells" | wc -l | tr -d ' ')
  tall=$(awk -v g="$1" '($1 == g || $1 ~ "^"g"-[0-9]+$") && $5 > m {m = $5} END {print m}' $atlas.txt)
  inputs=""
  graph=""
  i=0
  for cell in $cells; do
    cell_png $cell $work/$cell.png
    inputs="$inputs -i $work/$cell.png"
    graph="$graph[$i:v]pad=iw+8:$tall+8:4:(oh-ih)/2:color=0x26323e[p$i];"
    i=$((i + 1))
  done
  if [ $count -gt 1 ]; then
    links=$(i=0; while [ $i -lt $count ]; do printf "[p$i]"; i=$((i + 1)); done)
    ffmpeg -v error -y $inputs -filter_complex "$graph${links}hstack=inputs=$count" $work/group.png
  else
    cp $work/$cells.png $work/group.png
  fi
  frames=$([ $count -gt 1 ] && echo ", $count frames" || echo "")
  label_tile $work/group.png "$1$frames" "$(source_of $1)"
}
top=$(head -1 $atlas.txt | cut -d' ' -f2)
label_tile ui/art/fields/runner.jpg "field backdrop" "runner-art-full (field)"
for group in $(awk 'NR > 1 {print $1}' $atlas.txt | sed -E 's/-[0-9]+$//' | awk '!seen[$0]++'); do
  group_tile $group
done
label_tile $board/runner-sheet-art-beam-11.png "Beam-in" "beam-in cells"
label_tile $board/runner-sheet-art-zone01.png "Run, zone 1" "runner-art-full"
label_tile $board/effects-shield-020.png "Shield breaks" "bubble, effects"
label_tile $board/effects-death-012.png "Knock-out" "effects, debris"
label_tile $board/runner-sheet-art-portal.png "Portal" "runner-art-full portal"
label_tile $board/effects-pop-010.png "Score pop" "Figtree text, effects sparkle"
for look in art plain; do
  for zone in 01 02 03 04 05 06 07 08 09 10; do
    label_tile $board/runner-sheet-$look-zone$zone.png "Zone $zone, $look, 720p" "$([ $look = art ] && echo runner-art-full || echo drawn shapes)"
  done
done
ffmpeg -v error -y -i $tiles/tile-%03d.png -vf "tile=4x$(((n + 3) / 4)):padding=6:color=0x0b1117" \
  -frames:v 1 -q:v 3 $out/runner-sheet.jpg
rm -rf $tiles $work
echo $out/runner-sheet.jpg

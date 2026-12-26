#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/snake-bricks-review
tiles=$out/tiles
font=ui/fonts/Figtree-SemiBold.ttf
board=build/board-host
lvgl=${1:?"Use: freetvbox-games/build-snake-bricks-review.sh <folder with snake-lvgl-clip.mp4 and bricks-lvgl-clip.mp4>"}
mkdir -p $out
label() {
  echo "pad=$1:$(($2 + 60)):0:60:color=0x0b1117,drawtext=fontfile=$font:text='$3':fontcolor=white:fontsize=30:x=20:y=16"
}
clip() {
  game=$1
  width=$2
  height=$3
  x=$4
  name=$5
  graph="[0:v]crop=$width:$height:$x:120,$(label $width $height "LVGL $name, plain")[a]"
  graph="$graph;[1:v]$(label $width $height "Sprite $name, plain")[b]"
  graph="$graph;[2:v]$(label $width $height "Sprite $name, painted art")[c];[a][b]hstack[top]"
  graph="$graph;[c]pad=$((2 * width)):$((height + 60)):$((width / 2)):0:color=0x0b1117[bottom]"
  graph="$graph;[top][bottom]vstack,format=yuv420p"
  ffmpeg -v error -y -i $lvgl/$game-lvgl-clip.mp4 \
    -framerate 50 -i $board/$game-clip/$game-clip-plain-%04d.png \
    -framerate 50 -i $board/$game-clip/$game-clip-art-%04d.png \
    -filter_complex "$graph" -c:v libx264 -crf 20 $out/$game-side-by-side.mp4
}
tile() {
  printf '%s' "$3" > $tiles/title.txt
  printf '%s' "$4" > $tiles/source.txt
  ffmpeg -v error -y -i $board/$1/$2.png \
    -vf "scale=640:-2,pad=640:ih+76:0:76:color=0x0b1117,drawtext=fontfile=$font:textfile=$tiles/title.txt:fontcolor=white:fontsize=20:x=12:y=8,drawtext=fontfile=$font:textfile=$tiles/source.txt:fontcolor=0xa9b4be:fontsize=15:x=12:y=42" \
    $tiles/$1-$(printf '%02d' $5).png
}
sheet() {
  game=$1
  shift
  rm -rf $tiles && mkdir -p $tiles
  n=0
  while [ $# -ge 3 ]; do
    tile $game "$1" "$2" "$3" $n
    n=$((n + 1))
    shift 3
  done
  ffmpeg -v error -y -pattern_type glob -i "$tiles/$game-*.png" \
    -vf "tile=2x$(((n + 1) / 2)):padding=8:color=0x0b1117" -frames:v 1 -q:v 3 $out/$game-sheet.jpg
}
snake_sheet() {
  bodies='Heads, blocks, tails: r4-snake-keyed.png (rb-p-head-0, rb-p-block, rb-p-tail)'
  jaws='Jaws: cut from the r4b head plates (chomp-jaws.mjs), painted mouth from r13-chomp-interior-1.png'
  items='Shards, spark: r2-snake-items-keyed.png'
  gems='Gems, pellets, gem shards: snake-items/raw/si-c-1.png in 6 colours'
  sheet snake \
    snake-sprites-art-720p-board1-150 'Board 1, levels 1-7, 720p: raw snake-a-1.png (neon circuit)' "$bodies" \
    snake-sprites-art-720p-board2-300 'Board 2, levels 8-15, 720p: raw r2-snake-maze-1.png' "$gems" \
    snake-sprites-art-720p-board3-150 'Board 3, levels 16-29, 720p: raw snake-b-1.png (jungle floor)' 'Rival head, block, tail: r4-snake-keyed.png (rb-r-head-0..2, rb-r-block)' \
    snake-sprites-art-1080p-board5-300 'Board 5, levels 50+, 1080p: raw snake-c-1.png (blacklight carpet)' "$bodies" \
    snake-sprites-art-720p-details-jaws-1 'Gem pellets; rival; ringed bonus gem' 'Entry warning ring: drawn, no approved art' \
    snake-sprites-art-720p-details-chomp-020 'Chomp E, 20 ms: jaws opening one cell from the gem' "$jaws" \
    snake-sprites-art-720p-details-chomp-090 'Chomp E, 90 ms: jaws open, head gliding onto the gem' "$jaws" \
    snake-sprites-art-720p-details-chomp-165 'Chomp E, 165 ms: jaws closing as the head arrives' "$jaws" \
    snake-sprites-art-720p-details-chomp-260 'Chomp E, 260 ms: head spring, swallow bulge' 'Bulge moves down 4 segments' \
    snake-sprites-art-720p-details-eat 'Chomp E on a ringed bonus gem, 80 ms in, jaws opening' "$jaws" \
    snake-sprites-art-720p-details-bonus 'Gem pellet reached: star sparkle and shards, 80 ms after arrival' 'Bonus star: snake-fx-1.png (four-pointed star)' \
    snake-sprites-art-720p-burst-08 'Life lost: player shards and spark, 160 ms in' "$items" \
    snake-sprites-art-1080p-burst-16 'Life lost, 1080p, 320 ms in' 'Shards fade with opacity and shrink as the LVGL chips do' \
    snake-sprites-plain-720p-board2-300 'Plain look, 720p (no pack or Disable hi-res assets)' 'Drawn chips and round gems, as LVGL' \
    snake-sprites-plain-720p-details-jaws-1 'Plain look: gems in 6 colours, none shared' 'Ringed gem is the bonus food' \
    snake-sprites-plain-720p-details-chomp-090 'Plain look: head chip glides over the gem' 'Drawn chips, as LVGL' \
    snake-sprites-plain-720p-details-chomp-260 'Plain look: head spring, swallow bulge' 'Drawn chips, as LVGL' \
    snake-sprites-plain-720p-burst-08 'Plain look, life lost' 'Drawn burst chips, as LVGL'
}
bricks_sheet() {
  pieces='Paddle, ball: r2-bricks-paddle-1.png; bricks: bricks-sprites-1.png skins'
  sheet bricks \
    bricks-sprites-art-720p-wall1-150 'Wall 1, 720p: raw bricks-a-1.png (space station window)' "$pieces" \
    bricks-sprites-art-720p-wall2-150 'Wall 2: raw bricks-b-1.png (synthwave sunset)' "$pieces" \
    bricks-sprites-art-720p-wall3-150 'Wall 3: raw r2-bricks-ringed-1.png' "$pieces" \
    bricks-sprites-art-720p-wall4-013 'Wall 4: raw r2-bricks-aurora-1.png, wall springing in' "$pieces" \
    bricks-sprites-art-1080p-wall5-150 'Wall 5, 1080p: raw r2-bricks-galaxy-1.png' "$pieces" \
    bricks-sprites-art-1080p-wall6-150 'Wall 6, 1080p: raw r2-bricks-moonbase-1.png' "$pieces" \
    bricks-sprites-art-720p-details-wide-paddle 'Wide paddle after an orange brick: bp-wide-raw.png' 'Orange glow paddle, as approved' \
    bricks-sprites-art-720p-details-pop 'Brick break 40 ms in, gold crack' 'Break burst and hit ring: bricks-fx-1.png; gold skins new, cracked, broken' \
    bricks-sprites-art-1080p-details-burst 'Brick break 160 ms in, 1080p' 'Break burst: bricks-fx-1.png (blue, gold, orange bursts)' \
    bricks-sprites-plain-720p-wall1-150 'Plain look, 720p' 'Drawn chips, as LVGL' \
    bricks-sprites-plain-1080p-details-next-round 'Plain look, 1080p, next round springing in' 'Drawn chips, as LVGL'
}
reference_tile() {
  printf '%s' "$2" > $tiles/title.txt
  printf '%s' "$3" > $tiles/source.txt
  ffmpeg -v error -y -i "$1" -vf "scale=450:270:force_original_aspect_ratio=decrease,pad=450:270:(ow-iw)/2:(oh-ih)/2:color=0x26323e,pad=450:330:0:60:color=0x0b1117,drawtext=fontfile=$font:textfile=$tiles/title.txt:fontcolor=white:fontsize=19:x=10:y=8,drawtext=fontfile=$font:textfile=$tiles/source.txt:fontcolor=0xa9b4be:fontsize=17:x=10:y=34,format=rgb24" \
    $tiles/tile-$(printf '%03d' $n).png
  n=$((n + 1))
}
reference_cell() {
  atlas=ui/art/sprites/$1-1080
  top=$(head -1 $atlas.txt | cut -d' ' -f2)
  set -- $(grep "^$2 " $atlas.txt) "$3"
  ffmpeg -v error -y -i $atlas.jpg -filter_complex "[0:v]crop=$4:$5:$2:$3[c];[0:v]crop=$4:$5:$2:$(($3 + top)),format=gray[a];[c][a]alphamerge[s];color=c=0x26323e:s=$4x$5[bg];[bg][s]overlay=shortest=1" \
    -frames:v 1 $tiles/cell.png
  reference_tile $tiles/cell.png "$1" "$6"
}
blank_tile() {
  ffmpeg -v error -y -f lavfi -i color=c=0x0b1117:s=450x330 -frames:v 1 -pix_fmt rgb24 \
    $tiles/tile-$(printf '%03d' $n).png
  n=$((n + 1))
}
reference_sheet() {
  ffmpeg -v error -y -i $tiles/tile-%03d.png -vf "tile=4x$(((n + 3) / 4)):padding=6:color=0x0b1117" \
    -frames:v 1 -q:v 3 $out/$1-reference-sheet.jpg
}
snake_reference() {
  rm -rf $tiles && mkdir -p $tiles
  n=0
  robot='r4b-snake-robot-1.png (round 4b)'
  items='r2-snake-items-1.png (round 2)'
  fx='snake-fx-1.png (batch1)'
  mockup=../freetvbox-media/game-art/final/snake/chomp-mockup
  for snake in player rival; do
    reference_cell snake $snake-head-0-up "$robot, resting head"
    reference_cell snake $snake-head-0-right "$robot, turned"
    reference_cell snake $snake-block "$robot"
    reference_cell snake $snake-tail-up "$robot"
    reference_cell snake $snake-tail-left "$robot, turned"
    for shard in 1 2 3 4; do reference_cell snake $snake-shard-$shard "$items"; done
  done
  jaws='r4b plates cut along their own lines, chomp-jaws.mjs'
  for snake in player rival; do
    reference_cell snake $snake-jaw3-under-up "$jaws, mouth layer, open"
    reference_cell snake $snake-jaw3-over-up "$jaws, plate layer, open"
  done
  reference_tile $mockup/chomp-e-sheet.jpg "Chomp E mock-up sheet" "chomp-jaws.mjs"
  gems='si-c-1.png (golden data-core nugget), recoloured'
  for colour in gold ruby amethyst rose emerald diamond; do
    reference_cell snake gem-$colour "$gems, food"
    reference_cell snake gem-bonus-$colour "$gems, bonus food"
    reference_cell snake pellet-$colour "$gems, bonus pellet"
    reference_cell snake shard-$colour-1 "$gems, eat shard 1 of 4"
  done
  reference_cell snake spark "$items, life lost"
  reference_cell snake bonus-star "$fx, bonus eaten"
  scenes=$board/snake
  reference_tile $scenes/snake-sprites-art-720p-details-jaws-1.png "Rival, gem pellets" "$robot, $gems"
  for moment in 020 050 090 130 165 200 260 320; do
    reference_tile $scenes/snake-sprites-art-720p-details-chomp-$moment.png "Chomp E, $moment ms" "$jaws"
  done
  reference_tile $scenes/snake-sprites-art-720p-details-bonus.png "Bonus eaten - star" "$fx"
  reference_tile $scenes/snake-sprites-art-720p-burst-08.png "Life lost - shards, spark" "$items"
  reference_tile $scenes/snake-sprites-art-720p-burst-24.png "Life lost - shards fade" "$items"
  reference_tile $scenes/snake-sprites-art-720p-board1-007.png "Start - snake springs in" "$robot"
  boards='snake-a-1.png r2-snake-maze-1.png snake-b-1.png r2-snake-hull-1.png snake-c-1.png'
  bands='1-7 8-15 16-29 30-49 50+'
  for number in 1 2 3 4 5; do
    raw=$(echo $boards | cut -d' ' -f$number)
    band=$(echo $bands | cut -d' ' -f$number)
    reference_tile $scenes/snake-sprites-art-720p-board$number-150.png \
      "Board $number, levels $band, 720p" "$raw"
  done
  while [ $((n % 4)) -ne 0 ]; do blank_tile; done
  reference_tile $scenes/snake-sprites-plain-720p-details-jaws-1.png "Simple look, gems in 6 colours" \
    "drawn round gems, ringed bonus food"
  reference_tile $scenes/snake-sprites-plain-720p-details-chomp-090.png "Simple look, head glides onto the gem" \
    "drawn chips, as LVGL"
  reference_tile $scenes/snake-sprites-plain-720p-details-chomp-260.png "Simple look, swallow bulge" \
    "drawn chips, as LVGL"
  reference_tile $scenes/snake-sprites-plain-720p-details-bonus.png "Simple look, pellet eaten" \
    "drawn shards in the pellet colour"
  reference_tile $scenes/snake-sprites-plain-720p-burst-08.png "Simple look, life lost" "drawn chips, no art"
  for number in 1 2 3 4 5; do
    band=$(echo $bands | cut -d' ' -f$number)
    reference_tile $scenes/snake-sprites-plain-720p-board$number-150.png \
      "Board $number, levels $band, simple" "drawn chips and gems, no art"
  done
  reference_sheet snake
}
bricks_reference() {
  rm -rf $tiles && mkdir -p $tiles
  n=0
  paddle='r2-bricks-paddle-1.png (round 2)'
  skins='bricks-sprites-1.png (batch1)'
  fx='bricks-fx-1.png (batch1)'
  reference_cell bricks paddle "$paddle"
  reference_cell bricks paddle-wide "$paddle, wide power-up"
  reference_cell bricks ball "$paddle"
  for skin in brick-blue brick-orange brick-gold brick-gold-cracked brick-gold-broken; do
    reference_cell bricks $skin "$skins"
  done
  for burst in burst-blue burst-gold burst-orange; do reference_cell bricks $burst "$fx, break"; done
  reference_cell bricks hit-ring "$fx, brick hit"
  reference_tile ui/art/fields/bricks.jpg "bezel" "bricks-c-1.png (batch1), widened at the middle"
  scenes=$board/bricks
  reference_tile build/host-sprites/BRICKS/bricks-sprites-bezel.bmp "Arcade bezel around the board" \
    "bricks-c-1.png (batch1), edge tile and band replaced"
  reference_tile $board/bricks-breaks/bricks-breaks-art-0016.png "Blue break, 80 ms in" "$fx burst, $skins fragments, flash"
  reference_tile $board/bricks-breaks/bricks-breaks-art-0216.png "Orange break, 80 ms in" "random count, spin and speed each time"
  reference_tile $board/bricks-breaks/bricks-breaks-art-0440.png "Gold break, 200 ms in" "fragments tumble and fall"
  reference_tile $scenes/bricks-sprites-art-720p-details-pop.png "Brick break and gold crack" "$fx, $skins"
  reference_tile $scenes/bricks-sprites-art-720p-details-burst.png "Brick break, 160 ms in" "$fx"
  reference_tile $scenes/bricks-sprites-art-720p-details-wide-paddle.png "Wide paddle" "$paddle"
  reference_tile $scenes/bricks-sprites-art-720p-wall4-013.png "New wall springs in" "$skins"
  reference_tile $scenes/bricks-sprites-art-720p-details-next-round.png "Next round" "$skins"
  reference_tile $scenes/bricks-sprites-plain-720p-details-pop.png "Simple look, brick break" "drawn chips, no art"
  walls='bricks-a-1.png bricks-b-1.png r2-bricks-ringed-1.png r2-bricks-aurora-1.png r2-bricks-galaxy-1.png r2-bricks-moonbase-1.png'
  for wall in 1 2 3 4 5 6; do
    raw=$(echo $walls | cut -d' ' -f$wall)
    reference_tile $scenes/bricks-sprites-art-720p-wall$wall-150.png "Wall $wall, 720p" "$raw"
    reference_tile $scenes/bricks-sprites-plain-720p-wall$wall-150.png "Wall $wall, simple" "drawn chips, no art"
  done
  reference_sheet bricks
}
slow_breaks() {
  ffmpeg -v error -y -framerate 50 -i $board/bricks-breaks/bricks-breaks-art-%04d.png \
    -vf "crop=450:200:0:0,scale=900:400:flags=lanczos,format=yuv420p" -c:v libx264 -crf 18 \
    $out/bricks-breaks-slow.mp4
}
chomp_clip() {
  frames=$board/snake-clip/snake-chomp
  view="crop=380:200:330:170,scale=iw*4:ih*4:flags=neighbor"
  graph="[0:v]$view,$(label 1520 800 'Chomp E, painted art, 4x')[a];[1:v]$view,$(label 1520 800 'Chomp E, plain look, 4x')[b];[a][b]vstack,fps=50,format=yuv420p"
  for speed in 100 25; do
    ffmpeg -v error -y -framerate $speed -i $frames-art-%04d.png -framerate $speed -i $frames-plain-%04d.png \
      -filter_complex "$graph" -c:v libx264 -crf 18 $out/snake-chomp-$speed.mp4
  done
  printf "file '%s'\n" snake-chomp-100.mp4 snake-chomp-100.mp4 snake-chomp-100.mp4 snake-chomp-25.mp4 > $out/chomp.txt
  ffmpeg -v error -y -f concat -safe 0 -i $out/chomp.txt -c copy $out/snake-chomp-4x.mp4
  rm -f $out/chomp.txt $out/snake-chomp-100.mp4 $out/snake-chomp-25.mp4
}
clip snake 960 520 160 Snake
chomp_clip
slow_breaks
clip bricks 900 540 190 Bricks
snake_sheet
bricks_sheet
ffmpeg -v error -y -i $out/snake-sheet.jpg -i $out/bricks-sheet.jpg \
  -filter_complex "[0][1]vstack=inputs=2" -q:v 3 $out/snake-bricks-sheet.jpg
snake_reference
bricks_reference
rm -rf $tiles
echo $out

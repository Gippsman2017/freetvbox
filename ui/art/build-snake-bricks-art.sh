#!/bin/sh
set -eu
cd "$(dirname "$0")"
source=${1:?"Use: ui/art/build-snake-bricks-art.sh <freetvbox-media/game-art/final>"}
for board in 1 2 3 4 5 6; do
  cp $source/snake/1080/fields/snake-$board.jpg fields/snake-1080-$board.jpg
done
for wall in 1 2 3 4 5 6; do
  cp $source/bricks/1080/fields/bricks-$wall.jpg fields/bricks-1080-$wall.jpg
done
cp $source/bricks/1080/fields/bricks-bezel.jpg fields/bricks.jpg
for game in snake bricks; do
  cp $source/$game/1080/sprites/$game.jpg sprites/$game-1080.jpg
  cp $source/$game/1080/sprites/$game.txt sprites/$game-1080.txt
done

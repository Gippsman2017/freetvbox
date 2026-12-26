#!/bin/sh
set -eu
cd "$(dirname "$0")"
source=${1:?"Use: ui/art/build-racer-art.sh <freetvbox-media/game-art/final/racer>"}
lands="coast desert forest city snow"
quality=90
for size in 720 1080; do
  fields=$source/$size/fields
  for land in $lands; do
    ffmpeg -v error -y -i $fields/racer-$land-day.jpg -i $fields/racer-$land-dusk.jpg \
      -i $fields/racer-$land-night.jpg -i $fields/racer-$land-dawn.jpg \
      -filter_complex vstack=inputs=4 -f image2pipe -vcodec ppm - |
      cjpeg -quality $quality -optimize -outfile fields/racer-$size-$land.jpg
  done
  cp $fields/racer-road.jpg fields/racer-$size-road.jpg
done
node split-racer-atlas.mjs $source 720 1080

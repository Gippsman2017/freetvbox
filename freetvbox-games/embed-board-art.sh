#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/generated/board_art_files.c
mkdir -p build/generated
./ui/embed-game-art.sh > /dev/null
racer_lands="coast desert forest city snow"
embed_text() {
  echo "const char $1[] = {"
  [ -f "$2" ] && od -An -v -tx1 "$2" | sed -E 's/ ([0-9a-f]{2})/0x\1,/g'
  echo '0};'
}
{
  echo '#include "board_art.h"'
  embed_text board_art_runner_cells ui/art/sprites/runner.txt
  embed_text board_art_tennis_kit_cells ui/art/sprites/tennis-kit.txt
  embed_text board_art_golf_cells ui/art/sprites/golf-1080.txt
  embed_text board_art_golf_mark_cells ui/art/sprites/golf.txt
  embed_text board_art_title_cells ui/art/end-titles/titles.txt
  embed_text board_art_snake_cells ui/art/sprites/snake-1080.txt
  embed_text board_art_bricks_cells ui/art/sprites/bricks-1080.txt
  for size in 720 1080; do
    for land in $racer_lands; do
      embed_text board_art_racer_cells_${size}_$land ui/art/sprites/racer-$size-$land.txt
    done
    embed_text board_art_racer_objects_$size ui/art/sprites/racer-$size-objects.txt
    embed_text board_art_racer_effects_$size ui/art/sprites/racer-$size-effects.txt
    embed_text board_art_racer_damage_$size ui/art/sprites/racer-$size-damage.txt
    echo "const char *const board_art_racer_cells_$size[RACER_LANDS] = {"
    for land in $racer_lands; do echo "  board_art_racer_cells_${size}_$land,"; done
    echo '};'
  done
} > "$out.$$"
mv "$out.$$" "$out"
echo $out

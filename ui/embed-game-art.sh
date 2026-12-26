#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/generated/game_art_files.c
table=build/generated/game_art_pack_table.c
tag_header=build/generated/game_art_pack_tag.h
list=ui/art/pack.txt
packs=build/game-art
games="snake tennis bricks runner golf racer"
file_count_limit=160
file_bytes_limit=2097152
mkdir -p build/generated
pack_name() {
  echo "$1" | tr / -
}
sha256_of() {
  shasum -a 256 "$1" | cut -d' ' -f1
}
bytes_of() {
  wc -c < "$1" | tr -d ' '
}
check_list() {
  [ "$(grep -c . $list)" -le $file_count_limit ] ||
    { echo "$list: a pack has at most $file_count_limit files" >&2; exit 1; }
  for path in $(cat $list); do
    [ -f ui/art/$path ] || { echo "$list names ui/art/$path, which is missing" >&2; exit 1; }
    [ ${#path} -lt 32 ] || { echo "ui/art/$path: a pack name has at most 31 characters" >&2; exit 1; }
    [ "$(bytes_of ui/art/$path)" -le $file_bytes_limit ] ||
      { echo "ui/art/$path: a pack file has at most $file_bytes_limit bytes" >&2; exit 1; }
  done
  for path in $(cd ui/art && find . -name '*.jpg' | sed 's|^\./||'); do
    grep -qx "$path" $list || { echo "ui/art/$path is not in $list" >&2; exit 1; }
  done
}
pack_tag() {
  for path in $(cat $list); do echo "$(sha256_of ui/art/$path) $(pack_name $path)"; done |
    shasum -a 256 | cut -c1-8 | sed 's/^/game-art-/'
}
stage_pack() {
  local folder=$packs/$1
  mkdir -p $packs
  for old in $packs/*; do [ "$old" = "$folder" ] || rm -rf "$old"; done
  mkdir -p $folder
  for path in $(cat $list); do
    local target=$folder/$(pack_name $path)
    cmp -s ui/art/$path $target || { cp ui/art/$path $target.$$ && mv $target.$$ $target; }
  done
}
pack_files() {
  echo "const struct game_art_pack_file game_art_pack_files[GAME_ART_PACK_FILE_COUNT] = {"
  for path in $(cat $list); do
    echo "  {\"$(pack_name $path)\", \"$(sha256_of ui/art/$path)\", $(bytes_of ui/art/$path)},"
  done
  echo '};'
  echo "const char *const game_art_pack_names[GAME_ART_PACK_FILE_COUNT] = {"
  for path in $(cat $list); do echo "  \"$(pack_name $path)\","; done
  echo '};'
}
layouts() {
  echo 'const struct game_art_layout game_art_layouts[GAME_ART_GAMES] = {'
  for game in $games; do
    awk -v game="$game" '
      $1 == game && $2 == "alpha" { alpha = $3 }
      $1 == game && $2 != "alpha" { cells = cells sprintf("{%s, %s, %s, %s}, ", $3, $4, $5, $6) }
      END { printf "  {%s, {%s}},\n", alpha, cells }' ui/art/covers/layers.txt
  done
  echo '};'
}
sprite_layouts() {
  echo 'const struct game_art_sprites game_art_sprite_layouts[GAME_ART_GAMES] = {'
  for game in $games; do
    file=ui/art/sprites/$game.txt
    if [ ! -f $file ]; then echo '  {0, 0, {{0, 0, 0, 0}}},'; continue; fi
    awk '
      $1 == "alpha" { alpha = $2 }
      $1 != "alpha" { count++; cells = cells sprintf("{%s, %s, %s, %s}, ", $2, $3, $4, $5) }
      END { printf "  {%s, %d, {%s}},\n", alpha, count, cells }' $file
  done
  echo '};'
}
title_layout() {
  awk '
    $1 == "alpha" { alpha = $2 }
    $1 != "alpha" { cells = cells sprintf("{%s, %s, %s, %s}, ", $2, $3, $4, $5) }
    END {
      printf "const struct game_art_titles game_art_title_layout = {%s, {%s}};\n", alpha, cells
    }' \
    ui/art/end-titles/titles.txt
}
simple_thumbs() {
  for game in $games; do
    echo "static const unsigned char simple_thumb_$game[] = {"
    [ -f ui/art/thumbs-simple/$game.png ] &&
      od -An -v -tx1 ui/art/thumbs-simple/$game.png | sed -E 's/ ([0-9a-f]{2})/0x\1,/g'
    echo '0};'
  done
  echo 'const struct game_art_blob game_art_simple_thumbs[GAME_ART_GAMES] = {'
  for game in $games; do
    size=0
    [ -f ui/art/thumbs-simple/$game.png ] && size=$(bytes_of ui/art/thumbs-simple/$game.png)
    echo "  {simple_thumb_$game, $size},"
  done
  echo '};'
}
kids_cards() {
  for game in $games; do
    echo "static const unsigned char kids_card_$game[] = {"
    od -An -v -tx1 ui/kids-cards/$game.jpg | sed -E 's/ ([0-9a-f]{2})/0x\1,/g'
    echo '0};'
  done
  echo 'const struct game_art_blob game_art_kids_cards[GAME_ART_GAMES] = {'
  for game in $games; do
    echo "  {kids_card_$game, $(bytes_of ui/kids-cards/$game.jpg)},"
  done
  echo '};'
}
write_if_changed() {
  if cmp -s "$1.$$" "$1"; then rm "$1.$$"; else mv "$1.$$" "$1"; fi
}
check_list
tag=$(pack_tag)
stage_pack $tag
{
  echo "#define GAME_ART_PACK_TAG \"$tag\""
  echo "#define GAME_ART_PACK_FILE_COUNT $(grep -c . $list)"
} > $tag_header.$$
write_if_changed $tag_header
{
  echo '#include "game_art_pack_files.h"'
  pack_files
} > $table.$$
mv $table.$$ $table
{
  echo '#include "game_art.h"'
  sprite_layouts
  title_layout
  layouts
  simple_thumbs
  kids_cards
} > $out.$$
mv $out.$$ $out
echo "$out"

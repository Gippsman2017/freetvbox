#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

work=build/docs-media
captures=$work/host
clips=${DOCS_CLIPS:-}
scene=$work/scene.rgb
pip_scene=$work/pip-scene.rgb
window_scene=$work/window-scene.rgb
subtitle_scene=$work/subtitle-scene.rgb
film_scene=$work/film-scene.rgb
screens=docs/public/screens
media=docs/public/media
manifest_dir=scripts/docs
samples=$work/samples

usage() {
  echo "Usage: scripts/docs/media.sh [--skip-build | --pictures | --small]"
  echo "Builds the host preview, then writes $screens/*.png and the hero video in $media."
  echo "--pictures writes the TV and web pictures only, with no video and no upload."
  echo "--small makes the small WebP copies and the game strip from the pictures."
  echo "DOCS_CLIPS names the folder with the video clips that stand for the TV picture. The clips are not in git."
  echo "THIRD-PARTY-NOTICES.md names the source and licence of each clip."
}

require() {
  command -v "$1" > /dev/null || { echo "Missing $1: $2" >&2; exit 1; }
}

check_clips() {
  [ -n "$clips" ] || { echo "Set DOCS_CLIPS to the folder with the video clips" >&2; exit 1; }
  missing=0
  for clip in mixkit/1074-1080.mp4 mixkit/1076-1080.mp4 mixkit/1127-1080.mp4 mixkit/1128-1080.mp4 \
    mixkit/1479-720.mp4 mixkit/486-720.mp4 sintel/trailer-1080p.ogv; do
    [ -f "$clips/$clip" ] && continue
    echo "Missing clip: $clips/$clip" >&2
    missing=1
  done
  [ "$missing" = 0 ] || exit 1
}

make_scenes() {
  check_clips
  write_scene "$scene" mixkit/1128-1080.mp4 6.29 crop=1440:810:300:100
  write_scene "$pip_scene" mixkit/1479-720.mp4 7.49 null
  write_scene "$window_scene" mixkit/1127-1080.mp4 10.01 crop=1100:619:610:300
  write_scene "$subtitle_scene" mixkit/486-720.mp4 3.66 null
  write_scene "$film_scene" sintel/trailer-1080p.ogv 29.3 crop=1454:818:0:131
}

write_scene() {
  output=$1 clip=$2 second=$3 filter=$4
  ffmpeg -nostdin -loglevel error -y -i "$clips/$clip" -ss "$second" -frames:v 1 \
    -vf "$filter,scale=1280:720:flags=lanczos" -f rawvideo -pix_fmt rgb24 "$output"
}

build_captures() {
  [ -d third-party/lvgl ] || {
    echo "third-party/lvgl is missing. In a worktree, link it: ln -s ../freetvbox/third-party third-party" >&2
    exit 1
  }
  scripts/docs/fetch-logos.sh "$PWD/$samples"
  scripts/docs/surf-picture.sh "$PWD/$samples"
  scripts/docs/media-photos.sh "$PWD/$samples/photos"
  rm -rf "$captures"
  mkdir -p "$captures"
  scripts/docs/docs-host.sh "$work/host-build"
  FREETVBOX_MEDIA_PHOTOS="$PWD/$samples/photos" FREETVBOX_DOCS_LOGOS="$PWD/$samples" PREVIEW_FRAME="$PWD/$scene" PREVIEW_SUBTITLE_FRAME="$PWD/$subtitle_scene" \
    PREVIEW_FILM_FRAME="$PWD/$film_scene" \
    "$work/host-build/preview" "$captures" | tee "$captures/captures.txt" | grep '\.bmp$' | tr '\n' '\0' |
    xargs -0 -n 1 -P 4 sh -c 'sips -s format png "$1" --out "${1%.bmp}.png" > /dev/null && rm "$1"' sh
  [ -s "$captures/captures.txt" ] || { echo "The host preview wrote no captures" >&2; exit 1; }
  capture_pip
  capture_game_covers
  capture_detailed_games
}

to_png() {
  grep '\.bmp$' | tr '\n' '\0' |
    xargs -0 -n 1 -P 4 sh -c 'sips -s format png "$1" --out "${1%.bmp}.png" > /dev/null && rm "$1"' sh
}

capture_pip() {
  stills=$work/pip-stills
  mkdir -p "$stills"
  raw="-f rawvideo -pix_fmt rgb24 -s 1280x720 -i $pip_scene"
  window_raw="-f rawvideo -pix_fmt rgb24 -s 1280x720 -i $window_scene"
  subject_clear_of_corner=hflip
  ffmpeg -loglevel error -y $raw -vf $subject_clear_of_corner -f rawvideo -pix_fmt rgb24 "$stills/big-bright.rgb"
  ffmpeg -loglevel error -y $raw -vf $subject_clear_of_corner,eq=brightness=-0.35 -f rawvideo -pix_fmt rgb24 \
    "$stills/big-dark.rgb"
  ffmpeg -loglevel error -y $window_raw -vf scale=384:216 -f rawvideo -pix_fmt rgb24 "$stills/window-bright.rgb"
  ffmpeg -loglevel error -y $window_raw -vf scale=384:216,eq=brightness=-0.35 -f rawvideo -pix_fmt rgb24 \
    "$stills/window-dark.rgb"
  cp "$samples/picture.ppm" "$stills/picture.ppm"
  FREETVBOX_PIP_V2="$PWD/$stills" "$work/host-build/preview" "$captures" | to_png
}

capture_game_covers() {
  [ -d build/game-art ] || { echo "build/game-art is missing: no game shots" >&2; return 0; }
  FREETVBOX_GAMES_ART=1 "$work/host-build/preview" "$captures" 2> "$work/games-art.log" | to_png || :
}

capture_detailed_games() {
  FREETVBOX_GAMES_ART=1 FREETVBOX_MODE_THUMBS=1 "$work/host-build/preview" "$captures" \
    2> "$work/detailed-games.log" | to_png || :
  FREETVBOX_GAMES_ART=1 FREETVBOX_MODE_THUMBS=simple "$work/host-build/preview" "$captures" \
    2> "$work/simple-games.log" | to_png || :
}

check_captures() {
  missing=0
  for name in $(cut -d ' ' -f 1 "$manifest_dir/screens.txt" "$manifest_dir/hero.txt"); do
    [ -f "$captures/$name.png" ] && continue
    echo "Missing capture: $name" >&2
    missing=1
  done
  [ "$missing" = 0 ] || exit 1
}

copy_screens() {
  mkdir -p "$screens"
  while read -r capture published; do
    [ -n "$capture" ] || continue
    cp "$captures/$capture.png" "$screens/$published.png"
  done < "$manifest_dir/screens.txt"
}

can_write_webp() {
  ffmpeg -hide_banner -encoders 2> /dev/null | grep -q libwebp
}

make_small_copies() {
  mkdir -p "$screens/small"
  while read -r capture published; do
    [ -n "$capture" ] || continue
    ffmpeg -nostdin -loglevel error -y -i "$screens/$published.png" -vf scale=640:-1:flags=lanczos \
      -q:v 82 "$screens/small/$published.webp"
  done < "$manifest_dir/screens.txt"
}

make_webp_pictures() {
  can_write_webp || {
    echo "No WebP encoder here. On another computer, run: scripts/docs/media.sh --small" >&2
    return 0
  }
  make_small_copies
  make_game_strip
  make_remote_and_game_pad
}

make_pictures() {
  make_scenes
  build_captures
  check_captures
  copy_screens
  make_webp_pictures
  DOCS_MEDIA_UPLOAD=0 scripts/docs/web-shots.sh "$work/web"
}

make_remote_and_game_pad() {
  ffmpeg -nostdin -loglevel error -y -i "$screens/web-remote.png" -i "$screens/web-game-pad.png" \
    -f lavfi -i color=c=0x0b1117:s=1280x720 -frames:v 1 -q:v 90 -filter_complex \
    "[0]crop=512:512:146:307,scale=560:560:flags=lanczos[remote];[1]crop=788:548:8:554,scale=584:-2:flags=lanczos[pad];[2][remote]overlay=40:80[left];[left][pad]overlay=668:(H-h)/2,drawbox=x=639:y=0:w=2:h=720:color=0x26323e:t=fill,scale=640:360:flags=lanczos" \
    "$screens/small/remote-and-game-pad.webp"
}

make_game_strip() {
  inputs=
  for game in snake tennis bricks runner golf racer; do
    inputs="$inputs -i $screens/game-$game-detailed.png"
  done
  ffmpeg -nostdin -loglevel error -y $inputs -filter_complex \
    "$(for i in 0 1 2 3 4 5; do printf '[%d:v]scale=632:-2:flags=lanczos,pad=640:364:4:4:0x0b1117[g%d];' $i $i; done)[g0][g1][g2][g3][g4][g5]xstack=inputs=6:layout=0_0|w0_0|w0+w1_0|0_h0|w0_h0|w0+w1_h0" \
    -q:v 85 "$screens/game-strip.webp"
}

write_hero_list() {
  list=$work/hero-list.txt
  : > "$list"
  last=
  while read -r capture seconds; do
    [ -n "$capture" ] || continue
    last=$capture
    printf "file '%s'\nduration %s\n" "$PWD/$captures/$capture.png" "$seconds" >> "$list"
  done < "$manifest_dir/hero.txt"
  printf "file '%s'\n" "$PWD/$captures/$last.png" >> "$list"
}

encode_hero() {
  mkdir -p "$media"
  frames="-f concat -safe 0 -i $work/hero-list.txt"
  ffmpeg -loglevel error -y $frames -vf "fps=25,format=yuv420p" \
    -c:v libx264 -preset slow -crf 24 -tune stillimage -movflags +faststart -an "$media/hero.mp4"
  ffmpeg -loglevel error -y $frames -vf "fps=25,format=yuv420p" \
    -c:v libvpx-vp9 -crf 38 -b:v 0 -row-mt 1 -an "$media/hero.webm"
  ffmpeg -loglevel error -y -i "$captures/02-home.png" -q:v 3 "$media/hero.jpg"
  ffmpeg -loglevel error -y $frames -vf "fps=12,scale=800:-1:flags=lanczos" \
    -c:v libwebp_anim -lossless 0 -q:v 70 -loop 0 -an "$media/hero.webp"
}

case "${1:-}" in
  -h|--help) usage; exit 0 ;;
  --small) require ffmpeg "install it with Homebrew: brew install ffmpeg"; make_webp_pictures; exit 0 ;;
esac

require ffmpeg "install it with Homebrew: brew install ffmpeg"
require cc "install the Xcode command line tools"
require sips "run this on macOS"
export DOCS_CLIPS="$clips"
mkdir -p "$work"
if [ "${1:-}" = --pictures ]; then
  make_pictures
  exit 0
fi
make_scenes
[ "${1:-}" = --skip-build ] || build_captures
check_captures
copy_screens
make_small_copies
make_game_strip
write_hero_list
encode_hero
du -h "$media"/hero.* | sed 's/^/  /'
echo "Wrote $(wc -l < "$manifest_dir/screens.txt" | tr -d ' ') screens to $screens"

scripts/upload-docs-media.sh

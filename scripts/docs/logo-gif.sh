#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

work=${1:?Usage: scripts/docs/logo-gif.sh <work-dir>}
mkdir -p "$work"
work=$(cd "$work" && pwd)
media=docs/public/media
chrome="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
width=1600
height=400
total_frames=140
chunk_frames=35

render_chunk() {
  theme=$1
  first=$2
  dir=$work/logo-$theme
  node scripts/docs/logo-frames.mjs "$theme" "$first" "$chunk_frames" "$dir/chunk-$first.html"
  "$chrome" --headless=new --use-mock-keychain --password-store=basic --disable-gpu \
    --hide-scrollbars --force-device-scale-factor=1 \
    --window-size=$width,$((height * chunk_frames)) \
    --screenshot="$dir/chunk-$first.png" "file://$dir/chunk-$first.html" > /dev/null 2>&1 || true
  [ -s "$dir/chunk-$first.png" ] || { echo "Chrome wrote no screenshot for chunk $first" >&2; exit 1; }
  split_chunk "$dir" "$first"
}

split_chunk() {
  dir=$1
  first=$2
  i=0
  while [ "$i" -lt "$chunk_frames" ]; do
    ffmpeg -loglevel error -y -i "$dir/chunk-$first.png" \
      -vf "crop=$width:$height:0:$((i * height))" -frames:v 1 \
      "$dir/frame-$(printf '%03d' $((first + i))).png"
    i=$((i + 1))
  done
}

render_variant() {
  theme=$1
  dir=$work/logo-$theme
  rm -rf "$dir"
  mkdir -p "$dir"
  first=0
  while [ "$first" -lt "$total_frames" ]; do
    render_chunk "$theme" "$first"
    first=$((first + chunk_frames))
  done
  ffmpeg -loglevel error -y -framerate 25 -i "$dir/frame-%03d.png" \
    -filter_complex "split[s0][s1];[s0]palettegen=stats_mode=full[p];[s1][p]paletteuse=dither=none" \
    -loop 0 "$media/freetvbox-logo-$theme.gif"
}

mkdir -p "$media"
render_variant dark
render_variant light
ls -la "$media"/freetvbox-logo-*.gif

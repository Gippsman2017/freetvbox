#!/bin/sh
set -eu

photos=${1:?Usage: scripts/docs/media-photos.sh <photos-dir>}
clips=${DOCS_CLIPS:?Set DOCS_CLIPS to the folder with the video clips}/mixkit
mkdir -p "$photos"

number=0
for second in 1 4 8 12; do
  for name in 1074 1127 1076 1128; do
    [ "$number" -lt 15 ] || break
    clip=$clips/$name-1080.mp4
    [ -f "$clip" ] || { echo "Missing clip: $clip" >&2; exit 1; }
    ffmpeg -nostdin -loglevel error -y -ss "$second" -i "$clip" -frames:v 1 \
      -vf scale=640:360:flags=lanczos -pix_fmt rgb24 "$photos/$number.ppm"
    number=$((number + 1))
  done
done

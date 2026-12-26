#!/bin/sh
set -eu

samples=${1:?Usage: scripts/docs/surf-picture.sh <samples-dir>}
clip=${DOCS_CLIPS:?Set DOCS_CLIPS to the folder with the video clips}/mixkit/1074-1080.mp4
frame_second=7.26
[ -f "$clip" ] || { echo "Missing clip: $clip" >&2; exit 1; }
mkdir -p "$samples"
ffmpeg -loglevel error -y -ss "$frame_second" -i "$clip" -frames:v 1 -vf "crop=1920:674:0:330,scale=960:-1:flags=lanczos" \
  -pix_fmt rgb24 "$samples/picture.ppm"

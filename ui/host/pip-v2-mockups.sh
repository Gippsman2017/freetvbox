#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
stills=${1:?Use: pip-v2-mockups.sh <folder of PNG channel stills>}
scene=build/pip-v2-stills
mkdir -p "$scene"
still() {
  ffmpeg -loglevel error -y -i "$stills/$1.png" -vf "scale=$2:$3:flags=lanczos" \
    -f rawvideo -pix_fmt rgb24 "$scene/$4"
}
still 7-9 1280 720 big-bright.rgb
still 9gem-3 1280 720 big-dark.rgb
still abcnews-3 576 324 window-bright.rgb
still 9gem-9 576 324 window-dark.rgb
ffmpeg -loglevel error -y -i "$stills/7two-3.png" -vf scale=640:360 "$scene/picture.ppm"
FREETVBOX_PIP_V2="$PWD/$scene" FREETVBOX_HOST_SCALE=1.5 ./ui/host/build-host.sh

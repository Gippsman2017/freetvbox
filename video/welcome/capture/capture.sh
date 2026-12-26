#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
work=${FREETVBOX_WELCOME_WORK:?Set FREETVBOX_WELCOME_WORK to the work folder}
voice=${1:-eleven}
mkdir -p "$work/clips" "$work/phone"
node video/welcome/capture/prepare.mjs "$work" "$voice"
FREETVBOX_HOST_BUILD_ONLY=1 HOST_OUT="$work/host" FREETVBOX_HOST_SCALE=1.5 ./ui/host/build-host.sh > /dev/null
cc -O2 -DLV_CONF_INCLUDE_SIMPLE -I"$work/tour" -Iui -Iui/host -Ithird-party/lvgl -Ithird-party -w -Ibuild/generated \
  -Ifreetvboxd -include "$work/tour/tour-timing.h" -o "$work/tour/preview-tour" "$work/tour/host-tour.c" ui/ui*.c \
  freetvboxd/picture.c freetvboxd/recording_rules.c freetvboxd/disk_notice.c freetvboxd/live_clash_notice.c freetvboxd/clock_text.c freetvboxd/player_stopped_message.c \
  freetvboxd/lodepng/lodepng.c build/generated/fonts.c build/host/liblvgl.a -lm
FREETVBOX_WELCOME_TOUR="$work/samples" FREETVBOX_HOST_SCALE=1.5 PREVIEW_FRAME="$work/samples/tv-hills.rgb" \
  "$work/tour/preview-tour" "$work/clips"
node video/welcome/capture/mock-server.mjs & server=$!
trap 'kill $server' EXIT
until curl -s -o /dev/null http://localhost:8091/; do sleep 1; done
chrome="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
shoot() {
  profile=$(mktemp -d "$work/chrome-XXXX")
  "$chrome" --headless=new --use-mock-keychain --password-store=basic --user-data-dir="$profile" \
    --window-size=700,1000 --force-device-scale-factor=3 --hide-scrollbars --virtual-time-budget=5000 \
    --screenshot="$profile/shot.png" "$2" > /dev/null 2>&1
  ffmpeg -hide_banner -loglevel error -y -i "$profile/shot.png" -vf crop=1206:2622:0:0 "$work/phone/$1.png"
  rm -rf "$profile"
}
for view in remote guide recordings; do shoot "$view" "http://localhost:8091/frame?%23$view"; done
shoot pair "http://localhost:8092/frame?"

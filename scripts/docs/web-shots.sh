#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

work=${1:?Usage: scripts/docs/web-shots.sh <work-dir>}
screens=docs/public/screens
chrome="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
mkdir -p "$work" "$screens"

export TZ=Australia/Sydney
DOCS_SAMPLES=1 node video/welcome/capture/mock-server.mjs & server=$!
trap 'kill $server' EXIT
until curl -s -o /dev/null http://localhost:8091/; do kill -0 $server || exit 1; sleep 1; done

shoot() {
  profile=$(mktemp -d "$work/chrome-XXXX")
  "$chrome" --headless=new --use-mock-keychain --password-store=basic --user-data-dir="$profile" \
    --window-size=700,1000 --force-device-scale-factor=3 --hide-scrollbars \
    --blink-settings=primaryHoverType=1,availableHoverTypes=1,primaryPointerType=2,availablePointerTypes=2 \
    --virtual-time-budget=5000 \
    --screenshot="$profile/shot.png" "http://localhost:8091/frame?${2:-}%23$1" > /dev/null 2>&1
  ffmpeg -hide_banner -loglevel error -y -i "$profile/shot.png" \
    -vf "crop=1206:2622:0:0,scale=804:-1:flags=lanczos" "$screens/web-${3:-$1}.png"
  rm -rf "$profile"
}

for view in ${VIEWS:-remote on-now guide recordings settings status games}; do shoot "$view"; done
shoot remote "%3Fplaying=snes" game-pad
for page in system kids-menu mcp-server developer; do shoot "settings/$page" "" "settings-$page"; done
shoot settings "%3Fpin=ask" settings-pin
ffmpeg -loglevel error -y -i "$screens/web-settings-pin.png" -vf crop=804:880:0:434 "$screens/pin-question.png"
mv "$screens/pin-question.png" "$screens/web-settings-pin.png"
shoot settings/kids-menu "%3Fkids=locked%26scrollTo=Lock" settings-kids-lock
ls -la "$screens"/web-*.png

scripts/upload-docs-media.sh

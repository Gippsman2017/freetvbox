#!/bin/sh
set -eu
cd "$(dirname "$0")/.."/..

samples=${1:?Usage: scripts/docs/fetch-logos.sh <samples-dir>}
logos=$samples/logos
api=https://fvau-api-prod.switch.tv/content/v1
region=region_nsw_sydney
logo_channels="1 2 3 7 9 10 11 20 22 30 31 72 74 92"
mkdir -p "$logos"

missing=
for number in $logo_channels; do
  [ -s "$logos/$number.png" ] || missing="$missing $number"
done
[ -n "$missing" ] || exit 0

curl -sf "$api/channels/region/$region?limit=100&offset=0&related_entity_types=images&include_related=1&expand_related=full" \
  -o "$samples/channels.json"
python3 -I - "$samples/channels.json" $missing > "$samples/logo-urls.txt" <<'PY'
import json, sys
wanted = {int(number) for number in sys.argv[2:]}
for channel in json.load(open(sys.argv[1]))['data']:
    if channel['lcn'] not in wanted:
        continue
    for image in channel.get('related', {}).get('images', []):
        if 'channel-logo-dark-bg' in image['tags']:
            print(channel['lcn'], image['url'].replace('http:', 'https:'))
            break
PY
while read -r number url; do
  curl -sf "$url" -o "$logos/$number.png"
done < "$samples/logo-urls.txt"

for number in $logo_channels; do
  [ -s "$logos/$number.png" ] || { echo "No logo downloaded for channel $number" >&2; exit 1; }
done

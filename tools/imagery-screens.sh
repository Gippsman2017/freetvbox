#!/bin/sh
set -eu

usage() {
  cat <<'EOF'
Usage: tools/imagery-screens.sh <download-dir> <sheet.png>

Downloads Freeview channel logos and one programme picture into
<download-dir> (must be empty or missing), runs the host preview with
them, and saves one labelled sheet of the Live TV, Guide, details and
Settings screens with logos and pictures turned on.

Needs curl, python3, djpeg, ffmpeg, and sips.
EOF
  exit 2
}

[ $# -eq 2 ] || usage
downloads=$1
sheet=$2
[ ! -d "$downloads" ] || [ -z "$(ls -A "$downloads")" ] || usage
mkdir -p "$downloads/logos" "$downloads/screens" "$(dirname "$sheet")"
cd "$(dirname "$0")/.."
root=$(pwd)
api=https://fvau-api-prod.switch.tv/content/v1
region=region_nsw_sydney
picture_url=https://img-store-prod.switch.tv/images/9b3c91ad-92d6-4694-9ec4-ed979759d3d2/p19432252_e_h10_aa.jpg
logo_channels="1 2 3 7 9 10 11 20 22 30 31 72 74 92"
font=$root/ui/fonts/Figtree-Bold.ttf

curl -sf "$api/channels/region/$region?limit=100&offset=0&related_entity_types=images&include_related=1&expand_related=full" \
  -o "$downloads/channels.json"
python3 -I - "$downloads/channels.json" $logo_channels > "$downloads/logo-urls.txt" <<'EOF'
import json, sys
wanted = {int(number) for number in sys.argv[2:]}
for channel in json.load(open(sys.argv[1]))['data']:
    if channel['lcn'] not in wanted:
        continue
    for image in channel.get('related', {}).get('images', []):
        if 'channel-logo-dark-bg' in image['tags']:
            print(channel['lcn'], image['url'].replace('http:', 'https:'))
            break
EOF
while read -r number url; do
  curl -sf "$url" -o "$downloads/logos/$number.png"
done < "$downloads/logo-urls.txt"
curl -sf "$picture_url" -o "$downloads/picture.jpg"
djpeg -scale 1/2 -pnm -outfile "$downloads/picture.ppm" "$downloads/picture.jpg"

FREETVBOX_HOST_BUILD_ONLY=1 ./ui/host/build-host.sh > /dev/null
FREETVBOX_IMAGERY_SAMPLES=$downloads ./build/host/preview "$downloads/screens" > /dev/null

labelled() {
  sips -s format png "$downloads/screens/$1.bmp" --out "$downloads/screens/$1.png" > /dev/null
  ffmpeg -v error -y -i "$downloads/screens/$1.png" \
    -vf "pad=iw:ih+72:0:72:color=0x05080b,drawtext=fontfile=$font:text='$2':fontcolor=white:fontsize=36:x=24:y=20" \
    "$downloads/label-$1.png"
}

labelled imagery-details-waiting "A3  Loading with the picture area reserved"
labelled imagery-details "A3  Loaded with the picture faded in"
labelled imagery-details-fallback "A3  No picture so the channel logo shows"
labelled imagery-details-pictures-off "A3  Pictures turned off"
labelled imagery-guide "B2  Guide with number and logo"
labelled imagery-live "B3  Live TV with logos and a one-colour focused row"
labelled imagery-settings-online-info "Settings  Logos and pictures page"
ffmpeg -v error -y -i "$downloads/label-imagery-details-waiting.png" \
  -i "$downloads/label-imagery-details.png" -i "$downloads/label-imagery-details-fallback.png" \
  -i "$downloads/label-imagery-details-pictures-off.png" -i "$downloads/label-imagery-guide.png" \
  -i "$downloads/label-imagery-live.png" -i "$downloads/label-imagery-settings-online-info.png" \
  -filter_complex "vstack=inputs=7" "$sheet"
echo "$sheet"

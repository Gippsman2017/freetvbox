#!/bin/sh
set -eu

usage() {
  cat <<'EOF'
Usage: tools/screen-walk.sh -o <dir> [-d <seconds>] [-g] <key>...

Presses each remote key on the box in order and saves a numbered PNG
of the screen before the first key and after each key.

Keys: up down left right ok back exit guide red green yellow blue,
a raw code such as 0xc400, or any other learned key name.

  -o <dir>      folder for the PNG files (created if missing)
  -d <seconds>  wait after each key before the screenshot (default 1.5)
  -g            graphics plane only (/screenshot.bmp), no video picture

FREETVBOX_SSH sets the ssh host (default freetvbox).
EOF
  exit 2
}

ssh_host=${FREETVBOX_SSH:-freetvbox}
out_dir=
settle=1.5
screenshot_path=/screenshot-video.bmp

while getopts "o:d:g" option; do
  case $option in
    o) out_dir=$OPTARG ;;
    d) settle=$OPTARG ;;
    g) screenshot_path=/screenshot.bmp ;;
    *) usage ;;
  esac
done
shift $((OPTIND - 1))
[ -n "$out_dir" ] || usage

key_path() {
  case $1 in
    up) echo /key/0xc200 ;;
    down) echo /key/0xc400 ;;
    left) echo /key/0xc100 ;;
    right) echo /key/0xc300 ;;
    ok) echo /key/0x1004 ;;
    back) echo /key/0xd500 ;;
    exit) echo /key/0xcb00 ;;
    guide) echo /key/0xe0 ;;
    red) echo /key/0xce00 ;;
    green) echo /key/0xc900 ;;
    yellow) echo /key/0xc700 ;;
    blue) echo /key/0xc800 ;;
    *) echo "/key/$1" ;;
  esac
}

press() {
  url=http://127.0.0.1:9990$(key_path "$1")
  status=$(ssh "$ssh_host" "curl -s -o /dev/null -w '%{http_code}' $url")
  [ "$status" = 200 ] || { echo "Key $1 failed with HTTP $status" >&2; exit 1; }
}

capture() {
  bmp=$work_dir/screen.bmp
  ssh "$ssh_host" "curl -s http://127.0.0.1:9990$screenshot_path" > "$bmp"
  if [ "$(head -c 2 "$bmp")" != BM ]; then
    echo "Screenshot $1 failed: $(head -c 200 "$bmp")" >&2
    exit 1
  fi
  sips -s format png "$bmp" --out "$out_dir/$1.png" > /dev/null
  echo "$out_dir/$1.png"
}

mkdir -p "$out_dir"
work_dir=$(mktemp -d)
trap 'rm -rf "$work_dir"' EXIT
capture 00-start
step=0
for key in "$@"; do
  step=$((step + 1))
  press "$key"
  sleep "$settle"
  capture "$(printf '%02d' "$step")-$key"
done

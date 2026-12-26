#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
release=v3.25
mirror=https://dl-cdn.alpinelinux.org/alpine/$release/main/armv7
apk_tools=apk-tools-static-3.0.12-r0.apk
apk_tools_sha256=08a2cb5d7d1882eed9c975a95b74e3c8c4bc56d7e87892fb3e2f7729f5d0eca5
keys=alpine-keys-2.6-r0.apk
keys_sha256=738709d842f67fefa7a0b03b4b80b7de9143071837b4fe1baf0a4847a5b29027
ca_bundle=ca-certificates-bundle-20261020-r0.apk
ca_bundle_sha256=23f06acb1c1528886ac176b06632b3602876e9b1fccdd733b717c192ff62377f
published=https://github.com/furey/freetvbox/releases/download/v1.0.0/freetvbox-installer-payload.js
published_sha256=389ac44c5f2a47823c5c4cf20eb8b64b09a6dc04085436f99562b45359185344
out=third-party/alpine-$release
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' INT TERM

main() {
  mkdir -p $out
  fetch $apk_tools $apk_tools_sha256 apk-tools-static.apk
  fetch $keys $keys_sha256 alpine-keys.apk
  fetch $ca_bundle $ca_bundle_sha256 ca-certificates-bundle.apk
  echo "$out/$apk_tools $out/$keys $out/$ca_bundle"
}

fetch() {
  if [ ! -f $out/$1 ]; then
    download $mirror/$1 "$work/$1" || take_from_published $3 "$work/$1"
    require_sha256 $2 "$work/$1"
    mv "$work/$1" $out/$1
  fi
  require_sha256 $2 $out/$1
}

take_from_published() {
  local payload="$work/freetvbox-installer-payload.js"
  echo "The Alpine mirror does not have $1 at the pinned version; reading it from $published" >&2
  [ -f "$payload" ] || download $published "$payload" || stop "could not download $published"
  require_sha256 $published_sha256 "$payload"
  node -e '
const fs = require("fs")
const [payload, name, out] = process.argv.slice(1)
const text = fs.readFileSync(payload, "utf8")
const {files} = JSON.parse(text.slice(text.indexOf("{")))
fs.writeFileSync(out, Buffer.from(files[`data/${name}`], "base64"))
' "$payload" $1 "$2"
}

download() { curl -sSfL --proto '=https' --tlsv1.2 -o "$2" $1; }

require_sha256() {
  echo "$1  $2" | shasum -a 256 -c - > /dev/null 2>&1 ||
    stop "$2 does not match its pinned SHA-256; delete it, check Alpine $release, and update $0"
}

stop() { echo "$1" >&2; exit 1; }

main

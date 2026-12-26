#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
release=v3.25
source=https://dl-cdn.alpinelinux.org/alpine/$release/main/armv7
apk_tools=apk-tools-static-3.0.12-r0.apk
apk_tools_sha256=08a2cb5d7d1882eed9c975a95b74e3c8c4bc56d7e87892fb3e2f7729f5d0eca5
keys=alpine-keys-2.6-r0.apk
keys_sha256=738709d842f67fefa7a0b03b4b80b7de9143071837b4fe1baf0a4847a5b29027
ca_bundle=ca-certificates-bundle-20261020-r0.apk
ca_bundle_sha256=23f06acb1c1528886ac176b06632b3602876e9b1fccdd733b717c192ff62377f
out=third-party/alpine-$release

main() {
  mkdir -p $out
  fetch $apk_tools $apk_tools_sha256
  fetch $keys $keys_sha256
  fetch $ca_bundle $ca_bundle_sha256
  echo "$out/$apk_tools $out/$keys $out/$ca_bundle"
}

fetch() {
  [ -f $out/$1 ] || {
    curl -sSfL --proto '=https' --tlsv1.2 -o $out/$1.part $source/$1
    mv $out/$1.part $out/$1
  }
  echo "$2  $out/$1" | shasum -a 256 -c - > /dev/null || {
    echo "$out/$1 does not match its pinned SHA-256; delete it, check Alpine $release, and update $0" >&2
    exit 1
  }
}

main

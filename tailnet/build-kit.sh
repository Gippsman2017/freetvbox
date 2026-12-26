#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tag=tailnet-kit-3
kit=build/tailnet-kit/$tag
./tailnet/build.sh
rm -rf "$kit"
mkdir -p "$kit"
cp tailnet/freetvbox-tailnet "$kit/"
sh tailnet/notices.sh tailnet/freetvbox-tailnet > "$kit/NOTICES.txt"
chmod 755 "$kit"/*
du -sh "$kit"
echo "Sign: FREETVBOX_SIGNING_KEY=<key> node tools/release.mjs tailnet-kit $kit $tag"

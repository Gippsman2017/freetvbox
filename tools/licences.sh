#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=${1:?usage: tools/licences.sh <output-folder>}
version=$(sed -n 's/^#define FREETVBOXD_VERSION "\(.*\)"$/\1/p' freetvboxd/freetvboxd.c)
[ -n "$version" ] || { echo "No FREETVBOXD_VERSION in freetvboxd/freetvboxd.c" >&2; exit 1; }
rm -rf "$out"
mkdir -p "$out"
cp LICENSE THIRD-PARTY-NOTICES.md "$out/"
cp voice/NOTICES.txt "$out/VOICE-KIT-NOTICES.txt"
cp licences/texts/*.txt "$out/"
printf '%s\n' \
  "The complete corresponding source for this release is published with it at https://github.com/furey/freetvbox/releases/tag/v$version. For three years from this release, the same source is also available on request through the issue tracker at https://github.com/furey/freetvbox/issues." \
  > "$out/SOURCE-OFFER.txt"

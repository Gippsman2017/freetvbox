#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
image=freetvbox-reach-windows-test
docker build -q -t "$image" "$here" > /dev/null
docker run --rm --init --cap-add NET_ADMIN -v "$repo/installer:/installer:ro" "$image" \
  node --test --test-reporter=spec /installer/test/containers/windows/helper.container.mjs

#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
docker build -q -t freetvbox-box-shell "$repo/tools/box-shell" > /dev/null
docker build -q -t freetvbox-restore-test "$here" > /dev/null
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --tmpfs /small:size=24m -v "$repo:/v:ro" freetvbox-restore-test \
  node --test --test-reporter=spec --test-name-pattern="${1:-.}" /v/installer/test/containers/restore/restore.container.mjs

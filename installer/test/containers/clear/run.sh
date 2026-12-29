#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
docker build -q -t freetvbox-box-shell "$repo/tools/box-shell" > /dev/null
docker build -q --build-arg BOX_SHELL=freetvbox-box-shell -t freetvbox-clear-test "$repo/installer/test/containers/drive" > /dev/null
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --privileged -v "$repo:/v:ro" freetvbox-clear-test \
  node --test --test-concurrency=1 --test-reporter=spec --test-name-pattern="${1:-.}" /v/installer/test/containers/clear/clear.container.mjs

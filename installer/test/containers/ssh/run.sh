#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../../.." && pwd)
image=freetvbox-ssh-test
docker build -q -t freetvbox-box-shell "$repo/tools/box-shell" > /dev/null
docker build -q -t $image "$here" > /dev/null
docker run --rm --init -e FREETVBOX_TEST_CONTAINER=1 --privileged -v "$repo:/v:ro" \
  ${START_SCRIPT:+-v "$START_SCRIPT:/start-alpine.sh:ro" -e START_SCRIPT=/start-alpine.sh} $image \
  node --test --test-force-exit --test-concurrency=1 --test-reporter=spec --test-name-pattern="${1:-.}" \
  /v/installer/test/containers/ssh/ssh.container.mjs

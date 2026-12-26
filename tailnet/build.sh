#!/bin/sh
set -eu
cd "$(dirname "$0")"
CGO_ENABLED=0 GOOS=linux GOARCH=arm GOARM=7 go build -trimpath -ldflags '-s -w -buildid=' \
  -o freetvbox-tailnet .
ls -l freetvbox-tailnet

#!/bin/sh
set -eu
cd "$(dirname "$0")"
docker rm -f freetvbox-alpine-build >/dev/null 2>&1 || true
docker run --platform linux/arm/v7 --name freetvbox-alpine-build alpine:latest sh -c '
set -eu
apk add --no-cache tvheadend dropbear tzdata ca-certificates curl libjpeg-turbo-utils >/dev/null
cp /usr/share/zoneinfo/Australia/Sydney /etc/localtime
echo Australia/Sydney > /etc/timezone
mkdir -p /etc/dropbear /var/lib/tvheadend /recordings
cat /etc/alpine-release
tvheadend --version 2>&1 | head -1 || true
'
docker export freetvbox-alpine-build | gzip -1 > alpine-rootfs.tar.gz
docker rm freetvbox-alpine-build >/dev/null
ls -l alpine-rootfs.tar.gz

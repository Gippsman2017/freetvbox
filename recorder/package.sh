#!/bin/sh
set -eu
source=$1
out=$2
work=/home/builder/tvheadend
mkdir -p $work /var/cache/distfiles
cp /v/recorder/APKBUILD /v/recorder/tvheadend.initd /v/recorder/tvheadend.pre-install \
  /v/recorder/ffmpeg9.patch /v/recorder/patches/*.patch $work/
cp "$source" /var/cache/distfiles/tvheadend-4.3_git20260214.tar.gz
chown -R builder $work
chgrp abuild /var/cache/distfiles
chmod 775 /var/cache/distfiles
run() { su builder -c "cd $work && export JOBS=$(nproc) MAKEFLAGS=-j$(nproc) && $*"; }
run "abuild-keygen -a -n -q"
run "abuild checksum && abuild -d unpack prepare build"
program=$(find $work/src -path '*/build.linux/tvheadend' -type f)
strip -o "$out/tvheadend" "$program"
cp "$program" "$out/tvheadend.debug"
"$out/tvheadend" --version
readelf -d "$out/tvheadend" | grep NEEDED | sed 's/.*\[\(.*\)\]/\1/' | sort > "$out/needed.txt"
apk info -v | sort > "$out/packages.txt"

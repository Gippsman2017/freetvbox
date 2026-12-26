#!/bin/sh
release=${ALPINE_RELEASE:-v3.25}
timezone=${TIMEZONE:-Australia/Sydney}
root=${ALPINE_ROOT:-/tmp/sda1/freetvbox/alpine}
work=${BOOTSTRAP_WORK:-/tmp/sda1/freetvbox/bootstrap}
shipped=${BOOTSTRAP_PACKAGES:-/tmp/sda1/freetvbox}
packages="alpine-base tvheadend minidlna dropbear openssh-sftp-server curl libjpeg-turbo-utils tzdata ca-certificates"
mirrors="https://dl-cdn.alpinelinux.org/alpine https://mirror.aarnet.edu.au/pub/alpine https://mirrors.dotsrc.org/alpine"
ca_bundle=$work/etc/ssl/certs/ca-certificates.crt
day_seconds=86400

main() {
  mkdir -p $work/cache && cd $work || stop "cannot use $work"
  set_clock_from_computer
  unpack_package apk-tools-static || stop "apk-tools-static.apk missing from the installer copy"
  unpack_package alpine-keys || stop "alpine-keys.apk missing from the installer copy"
  unpack_package ca-certificates-bundle || stop "ca-certificates-bundle.apk missing from the installer copy"
  [ -s $ca_bundle ] || stop "no certificate bundle in ca-certificates-bundle.apk"
  ./sbin/apk.static --version > /dev/null 2>&1 || stop "apk.static does not run on this kernel"
  mkdir -p $root/etc/apk/keys
  cp $work/etc/apk/keys/*.pub $root/etc/apk/keys/
  for mirror in $mirrors; do
    use_mirror $mirror
    install_packages && break
    say "MIRROR $mirror failed"
    mirror=""
  done
  [ -n "$mirror" ] || stop "no Alpine mirror worked over HTTPS (is the box online, with the right date?)"
  configure
  [ -x $root/usr/bin/tvheadend ] || stop "tvheadend missing after install"
  say "DONE $(cat $root/etc/alpine-release)"
}

set_clock_from_computer() {
  case "${COMPUTER_EPOCH:-}" in ''|*[!0-9]*) return 0 ;; esac
  clock_matches_computer && return 0
  date -u -s "$COMPUTER_UTC" > /dev/null 2>&1
  clock_matches_computer || date -u "$COMPUTER_STAMP" > /dev/null 2>&1
  clock_matches_computer || stop "the box clock is wrong and could not be set from the computer"
  say "CLOCK set from the computer: $COMPUTER_UTC UTC"
}

clock_matches_computer() {
  local offset=$(($(date +%s) - COMPUTER_EPOCH))
  [ $offset -lt $day_seconds ] && [ $offset -gt $((0 - day_seconds)) ]
}

use_mirror() {
  say "MIRROR $1"
  printf '%s\n%s\n' "$1/$release/main" "$1/$release/community" > $root/etc/apk/repositories
}

install_packages() {
  if [ -f $root/lib/apk/db/installed ]; then
    say "UPGRADE existing Alpine"
    apk update && apk upgrade && apk add $packages
  else
    say "INSTALL fresh Alpine $release"
    apk add --initdb --update-cache $packages
  fi
}

apk() {
  SSL_CERT_FILE=$ca_bundle ./sbin/apk.static --root $root --arch armv7 \
    --repositories-file $root/etc/apk/repositories --keys-dir $root/etc/apk/keys \
    --cache-dir $work/cache --no-progress "$@" > $work/apk.log 2>&1
  local rc=$?
  tail -3 $work/apk.log
  return $rc
}

unpack_package() {
  local file=$shipped/$1.apk
  [ -s $file ] || return 1
  gzip -dc $file 2> /dev/null | tar xf - 2> /dev/null
  say "UNPACKED $1"
}

configure() {
  mkdir -p $root/etc/dropbear $root/var/lib/tvheadend $root/recordings $root/root/.ssh $root/host
  chmod 700 $root/root/.ssh
  cp $root/usr/share/zoneinfo/$timezone $root/etc/localtime 2> /dev/null
  echo $timezone > $root/etc/timezone
  hostname > $root/etc/hostname 2> /dev/null || echo freetvbox > $root/etc/hostname
}

say() { echo "BOOTSTRAP $*"; }
stop() { say "STOP $1"; exit 1; }

main

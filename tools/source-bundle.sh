#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
usage='usage: tools/source-bundle.sh <version> <output-folder> [all|freetvbox|third-party|voice-kit]'
version=${1:?$usage}
out=${2:?$usage}
part=${3:-all}
cores_script=freetvbox-games/fetch-cores.sh
ffmpeg_script=web-app/build-ffmpeg.sh
lvgl_script=ui/patch-lvgl.sh
alpine_script=alpine/fetch-bootstrap-packages.sh
alpine_distfiles=https://distfiles.alpinelinux.org/distfiles/v3.25
debian_snapshot=https://snapshot.debian.org/file
debian_sources='c881cbd530e617b7d41922241fa22d8279e9dcdc glibc_2.36-8.dsc
d034128a6116dcf9e76c92f898ec63f4f4e65786 glibc_2.36.orig.tar.xz
65089d72119c89796b9ad0d222f82478065b8773 glibc_2.36-8.debian.tar.xz
6e2c15db22fd47f3e3ad0e19f7bb6f231d5ee20b gcc-12_12.2.0-14.dsc
c67d8293ff2f0298cc233b1055f92b531fd64873 gcc-12_12.2.0.orig.tar.gz
066886004444669f63e66438fe85dd779a0914b1 gcc-12_12.2.0-14.debian.tar.xz'
media_script=freetvbox-media/build.sh
media_distfiles=https://distfiles.alpinelinux.org/distfiles/v3.23
media_sources='3d82fafd04f2924299bb09d2bb144935fa004a43fb9a6568e2e1cc5a60fded2efa1711029a0d7f12b3e6e4501f7217f2ee3545646d89da8dece083cb390f23e2 fuse-2.9.9.tar.gz
3d306b704a1bc95497e40998678a99c8a68aee79997092cd43f844ac02933c1ca164ac8d81976a36b607f7905d1d71d29eb062533c57ea6d77e1aec8956dc3a1 mbedtls-3.6.8.tar.bz2
13f02285da85956ff722d814695b96807aff7a511ebf4b6d98cf708c353920666093cc18b6653cd7992c8e75c103f7b4baf2de3a105c2db9dcd62bab2c940859 zlib-1.4.tar.gz
7bb7f7833923cd69c7a1a9b8a5f1784bfd5289663eb6061dcd43d583e45987df8a68a1be05d75cc1c88a3f5b610653d1a70f4a9cff4d8f7fd41ae73ee058c17c musl-1.2.5.tar.gz'
fuse_patch_sha512=6f2234d3a049f9df6d2dfa00c962239f4684ba0c3a4931d697bde5a250795e0a4b057c9342f4668cd81a855222814fbe49a99b5a1274199d37599d59543eff5c
fuse_patch_url=https://gitlab.alpinelinux.org/alpine/aports/-/raw/3.23-stable/community/fuse/fix-realpath.patch
recorder_script=recorder/build.sh
cache=build/source-cache

main() {
  case "$part" in
    all) start_bundle; archive_freetvbox; archive_third_party; archive_voice_kit ;;
    freetvbox) mkdir -p "$out"; archive_freetvbox ;;
    third-party) start_bundle; archive_third_party ;;
    voice-kit) start_bundle; archive_voice_kit ;;
    *) echo "$usage" >&2; exit 2 ;;
  esac
  ls -l "$out"
}

start_bundle() {
  rm -rf "$out"
  mkdir -p "$out" "$cache"
}

archive_third_party() {
  archive_cores
  archive_lvgl
  archive_ffmpeg
  archive_alpine_tools
  archive_exfat
  archive_media_libraries
  archive_recorder
}

archive_voice_kit() {
  printf '%s\n' "$debian_sources" | while read -r sha1 name; do
    download "$debian_snapshot/$sha1" "$name"
    echo "$sha1  $cache/$name" | shasum -a 1 -c - > /dev/null
    cp "$cache/$name" "$out/"
  done
}

archive_freetvbox() {
  local ref=HEAD
  git rev-parse -q --verify "refs/tags/v$version" > /dev/null && ref=v$version
  git archive --format=tar.gz --prefix="freetvbox-$version/" -o "$out/freetvbox-$version.tar.gz" $ref
  echo "$ref $(git rev-parse $ref)" > "$out/freetvbox-$version.ref.txt"
}

archive_cores() {
  eval "$(grep -E '^[a-z_]+_commit=[0-9a-f]+$' $cores_script)"
  grep -E '^fetch ' $cores_script | while read -r _ name url ref; do
    local commit
    commit=$(eval "echo $ref")
    archive_core "$name" "$url" "$commit"
  done
}

archive_core() {
  local name=$1 url=$2 commit=$3 work=$cache/$1
  if [ -d "third-party/$name/.git" ] && case "$(git -C "third-party/$name" rev-parse HEAD)" in
    "$commit"*) true ;; *) false ;; esac; then
    work=third-party/$name
  else
    [ -d "$work/.git" ] || git clone -q "$url" "$work"
    git -C "$work" fetch -q origin "$commit" 2> /dev/null || git -C "$work" fetch -q origin
    git -C "$work" checkout -q "$commit"
    git -C "$work" submodule update -q --init --recursive
  fi
  local staging
  staging=$(mktemp -d)
  ln -s "$PWD/$work" "$staging/$name-$commit"
  tar -czhf "$out/$name-$commit.tar.gz" --exclude=.git -C "$staging" "$name-$commit"
  rm -rf "$staging"
}

archive_lvgl() {
  local lvgl_commit
  lvgl_commit=$(sed -n 's/^lvgl_commit=//p' $lvgl_script)
  archive_core lvgl https://github.com/lvgl/lvgl.git "$lvgl_commit"
}

archive_alpine_tools() {
  local apk_tools ca_bundle
  apk_tools=$(sed -n 's/^apk_tools=apk-tools-static-\(.*\)-r[0-9]*\.apk$/\1/p' $alpine_script)
  ca_bundle=$(sed -n 's/^ca_bundle=ca-certificates-bundle-\(.*\)-r[0-9]*\.apk$/\1/p' $alpine_script)
  copy_alpine_source "apk-tools-v$apk_tools.tar.gz"
  copy_alpine_source "ca-certificates-$ca_bundle.tar.bz2"
}

copy_alpine_source() {
  download "$alpine_distfiles/$1" "$1"
  cp "$cache/$1" "$out/"
}

download() {
  mkdir -p "$cache"
  [ -s "$cache/$2" ] || {
    curl -sSfL --proto '=https' --retry 3 -o "$cache/$2.part" "$1"
    mv "$cache/$2.part" "$cache/$2"
  }
}

archive_ffmpeg() {
  local ffmpeg_version sha256 tarball
  ffmpeg_version=$(sed -n 's/^version=//p' $ffmpeg_script)
  sha256=$(sed -n 's/^sha256=//p' $ffmpeg_script)
  tarball=$out/ffmpeg-$ffmpeg_version.tar.xz
  if [ -f "third-party/ffmpeg-$ffmpeg_version.tar.xz" ]; then
    cp "third-party/ffmpeg-$ffmpeg_version.tar.xz" "$tarball"
  else
    curl -sSfL -o "$tarball" "https://ffmpeg.org/releases/ffmpeg-$ffmpeg_version.tar.xz"
  fi
  echo "$sha256  $tarball" | shasum -a 256 -c - > /dev/null
}

archive_exfat() {
  local exfat_version sha256 tarball
  exfat_version=$(sed -n 's/^exfat_version=//p' $media_script)
  sha256=$(sed -n 's/^exfat_sha256=//p' $media_script)
  tarball=fuse-exfat-$exfat_version.tar.gz
  if [ -f "third-party/$tarball" ]; then cp "third-party/$tarball" "$out/$tarball"
  else
    curl -sSfL -o "$out/$tarball" \
      "https://github.com/relan/exfat/releases/download/v$exfat_version/$tarball"
  fi
  echo "$sha256  $out/$tarball" | shasum -a 256 -c - > /dev/null
}

archive_media_libraries() {
  printf '%s\n' "$media_sources" | while read -r sha512 name; do
    download "$media_distfiles/$name" "$name"
    copy_checked "$sha512" "$name"
  done
  download "$fuse_patch_url" fuse-2.9.9-fix-realpath.patch
  copy_checked "$fuse_patch_sha512" fuse-2.9.9-fix-realpath.patch
}

copy_checked() {
  echo "$1  $cache/$2" | shasum -a 512 -c - > /dev/null
  cp "$cache/$2" "$out/"
}

archive_recorder() {
  local commit sha256 tarball
  commit=$(sed -n 's/^commit=//p' $recorder_script)
  sha256=$(sed -n 's/^sha256=//p' $recorder_script)
  tarball=tvheadend-$commit.tar.gz
  if [ -f "third-party/$tarball" ]; then cp "third-party/$tarball" "$out/$tarball"
  else
    curl -sSfL -o "$out/$tarball" "https://github.com/tvheadend/tvheadend/archive/$commit.tar.gz"
  fi
  echo "$sha256  $out/$tarball" | shasum -a 256 -c - > /dev/null
  tar -czf "$out/freetvbox-recorder-build.tar.gz" recorder/APKBUILD recorder/Dockerfile \
    recorder/build.sh recorder/package.sh recorder/ffmpeg9.patch recorder/tvheadend.initd \
    recorder/tvheadend.pre-install recorder/patches
}

main

#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
lvgl_commit=c016f72d4c125098287be5e83c0f1abed4706ee5
lvgl_tag=v9.4.0
if [ ! -d third-party/lvgl/src ]; then
  git -c advice.detachedHead=false clone -q --depth 1 --branch $lvgl_tag \
    https://github.com/lvgl/lvgl.git third-party/lvgl
  [ "$(git -C third-party/lvgl rev-parse HEAD)" = $lvgl_commit ] || {
    echo "third-party/lvgl is not at $lvgl_commit" >&2
    exit 1
  }
fi
for patch in ui/patches/*.patch; do
  if git -C third-party/lvgl apply --reverse --check "../../$patch" 2>/dev/null; then continue; fi
  git -C third-party/lvgl apply "../../$patch"
  echo "Applied $patch"
done

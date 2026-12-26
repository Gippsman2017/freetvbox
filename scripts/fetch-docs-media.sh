#!/usr/bin/env bash
set -euo pipefail

# Download the generated docs media (screenshots, hero, logo GIFs) from the
# `docs-media` GitHub release into docs/public.
#
# The files are not in git. scripts/docs-media.txt lists each one as a path
# under docs/public. A release asset name has no folders, so screens/home.png
# is the asset screens__home.png. Files that already exist are skipped unless
# --force is passed. A missing asset fails the run.
#
# When gh is signed in (GH_TOKEN in CI), the download uses `gh release download`,
# which a private repository needs; otherwise it uses curl on the public URL.
# The site serves the files at https://furey.github.io/freetvbox/<path>, which
# the README uses because GitHub's image proxy rejects release asset URLs.
#
#   ./scripts/fetch-docs-media.sh
#   ./scripts/fetch-docs-media.sh --force

REPO_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
MANIFEST="${REPO_ROOT}/scripts/docs-media.txt"
REPOSITORY="${REPOSITORY:-furey/freetvbox}"
BASE_URL="https://github.com/${REPOSITORY}/releases/download/docs-media"
FORCE=0
[ "${1:-}" = "--force" ] && FORCE=1

use_gh() {
  command -v gh > /dev/null && gh auth status > /dev/null 2>&1
}

BULK_DIR=""

download_all_with_gh() {
  BULK_DIR=$(mktemp -d)
  trap 'rm -rf "$BULK_DIR"' EXIT
  gh release download docs-media --repo "$REPOSITORY" --pattern '*' --dir "$BULK_DIR"
}

download() {
  local asset=$1 destination=$2
  if use_gh; then
    [ -n "$BULK_DIR" ] || download_all_with_gh
    cp "${BULK_DIR}/${asset}" "$destination"
  else
    curl -fsSL --retry 3 -o "$destination" "${BASE_URL}/${asset}"
  fi
}

fetched=0
skipped=0
while read -r path; do
  [ -n "${path:-}" ] || continue
  target="${REPO_ROOT}/docs/public/${path}"
  asset="${path//\//__}"
  if [ "$FORCE" -eq 0 ] && [ -s "$target" ]; then
    skipped=$((skipped + 1))
    continue
  fi
  mkdir -p "$(dirname "$target")"
  echo "[docs-media] fetching ${asset}"
  download "$asset" "${target}.part" \
    || { rm -f "${target}.part"; echo "[docs-media] failed to download ${asset}" >&2; exit 1; }
  mv "${target}.part" "$target"
  fetched=$((fetched + 1))
done < "$MANIFEST"

echo "[docs-media] done: ${fetched} fetched, ${skipped} already present"

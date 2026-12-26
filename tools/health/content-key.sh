#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

versioned_file=freetvboxd/freetvboxd.c

main() {
  local revision=${1:-HEAD} blob
  blob=$(git show "$revision:$versioned_file" | without_version | git hash-object --stdin)
  git ls-tree -r "$revision" | awk -F '\t' -v file="$versioned_file" -v blob="$blob" '
    $2 == file { sub(/[0-9a-f]+$/, blob, $1) }
    { print $1 "\t" $2 }' | git hash-object --stdin
}

without_version() {
  sed 's/^#define FREETVBOXD_VERSION .*$/#define FREETVBOXD_VERSION/'
}

main "$@"

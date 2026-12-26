#!/bin/sh
set -eu

fail() { printf 'make-uninstall-scripts: %s\n' "$*" >&2; exit 1; }

make_script() {
  [ "$(grep -cxF -- "$3" "$1")" = 1 ] || fail "$1 needs exactly one line: $3"
  awk -v from="$3" -v to="$4" '$0 == from { print to; next } { print }' "$1" > "$2"
  changed=$(diff "$1" "$2" | grep -c '^[<>]' || true)
  [ "$changed" = 2 ] || fail "$2 differs from $1 in more than one line."
}

[ $# = 2 ] || fail "Use: make-uninstall-scripts.sh <folder with install.sh and install.ps1> <output folder>"
make_script "$1/install.sh" "$2/uninstall.sh" 'DEFAULT_COMMAND=install' 'DEFAULT_COMMAND=uninstall'
make_script "$1/install.ps1" "$2/uninstall.ps1" "\$FreetvboxDefaultCommand = 'install'" \
  "\$FreetvboxDefaultCommand = 'uninstall'"

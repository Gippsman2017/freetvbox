#!/bin/sh
set -eu
tailnet=$(cd "$(dirname "$0")" && pwd)
cat <<'TEXT'
Freetvbox Away from home kit (tailnet-kit-3)

freetvbox-tailnet joins the box to your own Tailscale network and passes
requests for port 80 on that network to the Freetvbox web app. Nothing else
on the box is reachable through it.

freetvbox-tailnet
  Part of Freetvbox. GPL-3.0.

Tailscale (tailscale.com, tsnet)
  Copyright Tailscale Inc and AUTHORS. BSD 3-Clause License.
  https://github.com/tailscale/tailscale

The Go standard library and runtime
  Copyright The Go Authors. BSD 3-Clause License.
  https://go.dev/LICENSE

Go modules built into freetvbox-tailnet, each under the licence in its source:
TEXT
go version -m "$1" | awk '$1 == "dep" { print "  " $2 " " $3 }'
print_licence() {
  printf '\n%s\n\n%s\n\n' "----------------------------------------" "Licence of $1"
  cat "$2"
}
go_licence=$(go env GOROOT)/LICENSE
[ -f "$go_licence" ] || go_licence=$(go env GOROOT)/../LICENSE
print_licence "the Go standard library and runtime" "$go_licence"
go version -m "$1" | awk '$1 == "dep" { print $2 }' | while read -r module; do
  folder=$(cd "$tailnet" && go list -m -f '{{.Dir}}' "$module")
  licence=$(find "$folder" -maxdepth 1 -type f \( -iname 'licen[cs]e*' -o -iname 'copying*' \) | sort | head -n 1)
  [ -n "$licence" ] || { echo "No licence file in $folder" >&2; exit 1; }
  print_licence "$module" "$licence"
done

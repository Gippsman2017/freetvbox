#!/bin/sh
set -eu
repo=$(cd "$(dirname "$0")/.." && pwd)
image=freetvbox-powershell-tests
docker build -q --platform linux/amd64 -t "$image" - > /dev/null <<'DOCKERFILE'
FROM node:24-bookworm-slim AS node
FROM mcr.microsoft.com/powershell:lts-debian-12
COPY --from=node /usr/local/bin/node /usr/local/bin/node
DOCKERFILE
docker run --rm --platform linux/amd64 --network none -v "$repo":/repo:ro -w /repo/installer "$image" sh -c \
  'command -v pwsh > /dev/null && node --test test/uninstall-script-windows.test.js'

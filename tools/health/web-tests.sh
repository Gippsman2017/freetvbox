#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

playwright=${PLAYWRIGHT_DIR:-$HOME/code/repos/furey/.pw-ios}
if [ -d "$playwright/node_modules/playwright" ]; then
  export PLAYWRIGHT_DIR="$playwright"
else
  unset PLAYWRIGHT_DIR
  echo "WEB BROWSER TESTS SKIPPED: Playwright is not in $playwright"
fi
exec node --test --test-concurrency="${WEB_TESTS_AT_ONCE:-6}" web-app/tests/*.test.mjs

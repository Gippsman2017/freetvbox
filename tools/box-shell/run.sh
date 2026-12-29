#!/bin/sh
set -eu
repo=$(cd "$(dirname "$0")/../.." && pwd)
image=freetvbox-box-shell
shell_tests="disk_retry hostname network_guard update_runner update_script_restore watchdog wifi_network"
installer_tests="boot-splash clear-fetch disk-message drive-setup failed-drive follow-uninstall kept-settings round-trip uninstall
  uninstall-cuts uninstall-installer uninstall-state"

docker build -q -t $image "$repo/tools/box-shell" > /dev/null
for name in $shell_tests; do
  docker run --rm --tmpfs /tmp:exec -v "$repo:/v:ro" $image sh /v/freetvboxd/tests/${name}_test.sh
done
files=
for name in $installer_tests; do
  [ -f "$repo/installer/test/$name.test.js" ] && files="$files /v/installer/test/$name.test.js"
done
docker run --rm --user node --tmpfs /var/tmp:exec,mode=1777 -e TMPDIR=/var/tmp -e CUT_EVERY=${CUT_EVERY:-7} -v "$repo:/v:ro" $image node --test --test-reporter=dot $files
echo "box_shell: all passed under BusyBox 1.21.1"

#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

out=build/health/plain-look

main() {
  local failed=0
  rm -rf $out
  mkdir -p $out
  trap 'rm -f $out/preview' EXIT
  FREETVBOX_HOST_BUILD_ONLY=1 HOST_OUT=$out ./ui/host/build-host.sh
  run covers FREETVBOX_GAMES_ART=1 || failed=1
  run end-screens FREETVBOX_END_SCREEN_CAPTURES=all || failed=1
  [ $failed = 0 ] || { echo "PLAIN LOOK FAILED"; exit 1; }
  echo "PLAIN LOOK PASSED"
}

run() {
  local name=$1 mode=$2 log=$out/$1.log
  mkdir -p $out/$name
  env FREETVBOX_GAME_PACK=off FREETVBOX_HOST_DISCARD_CAPTURES=1 "$mode" $out/preview $out/$name \
    > "$log" 2>&1 || {
    tail -n 20 "$log"
    echo "$name: the preview failed with the game art off; see $log"
    return 1
  }
}

main "$@"

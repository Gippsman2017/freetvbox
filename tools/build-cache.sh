cache_root=${FREETVBOX_CACHE:-$HOME/.cache/freetvbox}
cache_kept_per_name=4
arm_ccache="-v $cache_root/ccache-arm:/ccache -e CCACHE_DIR=/ccache -e CCACHE_MAXSIZE=8G"
mkdir -p "$cache_root/ccache-arm" "$cache_root/ccache-host" "$cache_root/outputs"
host_cc=cc
if command -v ccache > /dev/null; then
  host_cc="ccache cc"
  export CCACHE_DIR=$cache_root/ccache-host CCACHE_MAXSIZE=2G CCACHE_BASEDIR=$PWD
fi

image_id() {
  docker image inspect -f '{{.Id}}' "$1"
}

cache_key() {
  shasum -a 256 | cut -c 1-16
}

cache_fetch() {
  local entry=$cache_root/outputs/$1.$2.tar
  [ -f "$entry" ] || return 1
  mkdir -p "$3"
  tar -xmf "$entry" -C "$3" && touch "$entry"
}

cache_store() {
  local name=$1 entry=$cache_root/outputs/$1.$2.tar folder=$3
  shift 3
  tar -cf "$entry.$$" -C "$folder" "$@"
  mv "$entry.$$" "$entry"
  ls -t "$cache_root/outputs/$name".*.tar | tail -n +$((cache_kept_per_name + 1)) | xargs rm -f
}

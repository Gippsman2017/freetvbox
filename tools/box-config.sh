config_file=$HOME/.config/freetvbox/tools.env

box_setting() {
  name=$1 value=$2 example=$3
  [ -n "$value" ] || value=$(sed -n "s/^$name=//p" "$config_file" 2> /dev/null | tail -n 1)
  [ -n "$value" ] && { printf '%s' "$value"; return 0; }
  echo "Set $name (for example $name=$example), or add that line to $config_file." >&2
  return 1
}

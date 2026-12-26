#!/bin/sh
set -eu
tp=/v/third-party
out=/v/build/arm/cores
jobs=$(nproc)
target=arm-linux-gnueabihf
old_flags="-O2 -w -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -fno-pie -marm \
  -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard"
neon_flags="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -fno-pie -marm \
  -march=armv7-a -mtune=cortex-a15 -mfpu=neon-vfpv4 -mfloat-abi=hard -ffunction-sections \
  -fdata-sections"
cross="CC=$target-gcc CXX=$target-g++ AR=$target-ar AS=$target-as"

pack() {
  name=$1
  shift
  $target-ld -r -o "$out/$name.joined.o" "$@"
  $target-nm -g --defined-only "$out/$name.joined.o" | awk '$3 ~ /^retro_/ {print $3}' \
    > "$out/$name.keep"
  awk -v core="$name" '{print $1, core "_" $1}' "$out/$name.keep" > "$out/$name.rename"
  $target-objcopy --remove-section=.group --keep-global-symbols="$out/$name.keep" \
    "$out/$name.joined.o" "$out/$name.local.o"
  $target-objcopy --redefine-syms="$out/$name.rename" "$out/$name.local.o" "$out/$name.o"
  rm -f "$out/$name.joined.o" "$out/$name.local.o"
  echo "CORE $name $(stat -c %s "$out/$name.o")"
}

pack_archive() {
  name=$1
  archive=$2
  $target-ld -r -o "$out/$name.whole.o" --whole-archive "$archive"
  pack "$name" "$out/$name.whole.o"
  rm -f "$out/$name.whole.o"
}

build_fceumm() {
  f=$tp/fceumm/src
  comm=$f/drivers/libretro/libretro-common
  mkdir -p "$out/fceumm"
  for source in $(ls $f/boards/*.c $f/input/*.c) $f/drivers/libretro/libretro.c \
    $f/drivers/libretro/libretro_dipswitch.c $f/cart.c $f/cheat.c $f/crc32.c $f/fceu-endian.c \
    $f/fceu-memory.c $f/fceu.c $f/fds.c $f/fds_apu.c $f/file.c $f/filter.c $f/general.c \
    $f/input.c $f/md5.c $f/nsf.c $f/palette.c $f/ppu.c $f/sound.c $f/state.c $f/video.c \
    $f/vsuni.c $f/ines.c $f/unif.c $f/x6502.c $comm/compat/compat_posix_string.c \
    $comm/compat/compat_snprintf.c $comm/compat/compat_strcasestr.c $comm/compat/compat_strl.c \
    $comm/compat/fopen_utf8.c $comm/encodings/encoding_utf.c $comm/file/file_path.c \
    $comm/file/file_path_io.c $comm/streams/file_stream.c $comm/streams/file_stream_transforms.c \
    $comm/string/stdstring.c $comm/time/rtime.c $comm/vfs/vfs_implementation.c; do
    echo "$source"
  done | xargs -P "$jobs" -I{} sh -c "$target-gcc $old_flags -std=gnu99 -D__LIBRETRO__ \
    -DPATH_MAX=1024 -DFCEU_VERSION_NUMERIC=9900 -DFRONTEND_SUPPORTS_RGB888 \
    -I$f/drivers/libretro -I$comm/include -I$f -I$f/input -I$f/boards -c {} \
    -o $out/fceumm/\$(echo {} | tr / _).o"
  pack fceumm "$out"/fceumm/*.o
}

build_sameboy() {
  s=$tp/sameboy
  mkdir -p "$out/sameboy"
  for name in gb sgb apu memory mbc timing display camera sm83_cpu joypad save_state random rumble; do
    $target-gcc $old_flags -std=gnu11 -D_GNU_SOURCE -DGB_INTERNAL -DGB_VERSION=\"1.0.5\" \
      -DGB_COPYRIGHT_YEAR=\"2026\" -D_USE_MATH_DEFINES -DGB_DISABLE_TIMEKEEPING -DGB_DISABLE_REWIND \
      -DGB_DISABLE_DEBUGGER -DGB_DISABLE_CHEATS -DGB_DISABLE_CHEAT_SEARCH -I$s \
      -c $s/Core/$name.c -o "$out/sameboy/$name.o" &
  done
  wait
  $target-gcc $old_flags -c /v/build/generated/sameboy_boot.c -o "$out/sameboy/boot.o"
}

build_gearsystem() {
  g=$tp/Gearsystem/platforms/libretro
  cp /v/freetvbox-games/cores/silent-fm/emu2413.c /v/freetvbox-games/cores/silent-fm/emu2413.h \
    "$tp/Gearsystem/src/audio/emu2413/"
  build_make_core gearsystem "$g" gearsystem_libretro.so platform=unix LTO=0
}

build_make_core() {
  name=$1
  folder=$2
  archive=$3
  shift 3
  CFLAGS="$neon_flags" CXXFLAGS="$neon_flags" make -s -C "$folder" -j"$jobs" STATIC_LINKING=1 \
    fpic= $cross "$@" > /dev/null
  pack_archive "$name" "$folder/$archive"
}

build_supafaust() {
  build_make_core supafaust "$tp/supafaust" mednafen_supafaust_libretro.so platform=unix
}

build_stella() {
  build_make_core stella "$tp/stella2014-libretro" stella2014_libretro.so platform=unix
}

build_clownmdemu() {
  build_make_core clownmdemu "$tp/clownmdemu-libretro" clownmdemu_libretro_unix.a platform=unix
}

build_pcsx() {
  CFLAGS="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -fno-pie \
    -ffunction-sections -fdata-sections" make -s -C "$tp/pcsx_rearmed" -f Makefile.libretro \
    -j"$jobs" platform=rpi2 STATIC_LINKING=1 fpic= $cross > /dev/null
  pack_archive pcsx "$tp/pcsx_rearmed/pcsx_rearmed_libretro.so"
}

build_mgba() {
  m=$tp/mgba/src
  mkdir -p "$out/mgba"
  printf '%s\n' '#include <mgba/core/version.h>' \
    'MGBA_EXPORT const char* const gitCommit = "pinned";' \
    'MGBA_EXPORT const char* const gitCommitShort = "pinned";' \
    'MGBA_EXPORT const char* const gitBranch = "pinned";' \
    'MGBA_EXPORT const int gitRevision = -1;' \
    'MGBA_EXPORT const char* const binaryName = "mgba";' \
    'MGBA_EXPORT const char* const projectName = "mGBA";' \
    'MGBA_EXPORT const char* const projectVersion = "pinned";' > "$out/mgba/version.c"
  for source in bitmap-cache cache-set cheats config core directories interface lockstep log \
    map-cache serialize sync thread tile-cache timing; do echo "$m/core/$source.c"; done > "$out/mgba.list"
  for source in ../gb/audio audio bios cart/ereader cart/gpio cart/matrix cart/unlicensed \
    cart/vfame cheats cheats/codebreaker cheats/gameshark cheats/parv3 core dma gba hle-bios \
    input io memory overrides renderers/cache-set renderers/common renderers/software-bg \
    renderers/software-mode0 renderers/software-obj renderers/video-software savedata serialize \
    sharkport sio sio/gbp timer video; do echo "$m/gba/$source.c"; done >> "$out/mgba.list"
  for source in cheats core gb input io mbc mbc/huc-3 mbc/licensed mbc/mbc mbc/pocket-cam \
    mbc/tama5 mbc/unlicensed memory overrides serialize renderers/cache-set renderers/software \
    sio timer video; do echo "$m/gb/$source.c"; done >> "$out/mgba.list"
  for source in decoder isa-sm83 sm83; do echo "$m/sm83/$source.c"; done >> "$out/mgba.list"
  for source in arm decoder-arm decoder decoder-thumb isa-arm isa-thumb; do
    echo "$m/arm/$source.c"
  done >> "$out/mgba.list"
  for source in circle-buffer configuration crc32 formatting gbk-table hash md5 sha1 string table \
    vector vfs audio-buffer convolve geometry image patch patch-fast patch-ips patch-ups \
    ring-fifo sfo text-codec vfs/vfs-mem vfs/vfs-file vfs/vfs-dirent; do
    echo "$m/util/$source.c"
  done >> "$out/mgba.list"
  ls "$m"/platform/libretro/*.c >> "$out/mgba.list"
  echo "$m/third-party/inih/ini.c" >> "$out/mgba.list"
  echo "$m/platform/posix/memory.c" >> "$out/mgba.list"
  echo "$out/mgba/version.c" >> "$out/mgba.list"
  xargs -P "$jobs" -I{} sh -c "$target-gcc $neon_flags -O3 -std=gnu99 -w -D__LIBRETRO__ \
    -D_GNU_SOURCE -DCOLOR_16_BIT -DCOLOR_5_6_5 -DDISABLE_THREADING -DMGBA_STANDALONE \
    -DM_CORE_GBA -DM_CORE_GB -DHAVE_STRDUP -DHAVE_STRNDUP -DHAVE_LOCALTIME_R -DHAVE_LOCALE -DHAVE_STRTOF_L -DENABLE_VFS \
    -DENABLE_VFS_FILE -DENABLE_DIRECTORIES -DMINIMAL_CORE=2 -DM_PI=3.14159265358979323846 \
    -I$tp/mgba/include -I$m -I$tp/mgba/src/platform/libretro -c {} \
    -o $out/mgba/\$(echo {} | tr / _).o" < "$out/mgba.list"
  pack mgba "$out"/mgba/*.o
}

build_glue() {
  $target-gcc $old_flags -std=gnu11 -Wall -Wextra -Werror \
    -I"$tp/fceumm/src/drivers/libretro/libretro-common/include" \
    -I"$tp/sameboy" -DGB_DISABLE_TIMEKEEPING -DGB_DISABLE_REWIND -DGB_DISABLE_DEBUGGER \
    -DGB_DISABLE_CHEATS -DGB_DISABLE_CHEAT_SEARCH -c /v/freetvbox-games/cores/game_cores.c \
    -o "$out/game_cores.o"
}

mkdir -p "$out"
for core in "$@"; do build_$core; done
build_glue
rm -f /v/build/arm/game-cores.a
$target-ar rcs /v/build/arm/game-cores.a "$out"/*.o "$out"/sameboy/*.o
echo "CORES $(stat -c %s /v/build/arm/game-cores.a)"

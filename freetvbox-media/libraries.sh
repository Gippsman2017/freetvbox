#!/bin/sh
set -eu
version=$1
out=$2
rm -rf /tmp/ffmpeg "$out"
mkdir -p /tmp/ffmpeg "$out"
tar xJf "/v/third-party/ffmpeg-$version.tar.xz" -C /tmp/ffmpeg --strip-components 1
cd /tmp/ffmpeg
patch -p1 < /v/freetvbox-media/ffmpeg.patch > /dev/null
./configure --prefix="$out" --disable-everything --disable-programs --disable-doc --disable-debug \
  --enable-small --disable-autodetect --enable-static --disable-shared --disable-avdevice \
  --disable-avfilter --disable-postproc --disable-pthreads \
  --enable-zlib --enable-mbedtls --enable-version3 --enable-network $FREETVBOX_MEDIA_CPU \
  --pkg-config-flags=--static --extra-cflags="$FREETVBOX_MEDIA_CFLAGS" \
  --enable-demuxer=mov,matroska,avi,mpegts,mpegps,mp3,aac,flac,ogg,wav,hls,ac3,eac3,asf,flv,srt \
  --enable-demuxer=mpegvideo,m4v,h264,hevc,dts,loas,truehd \
  --enable-muxer=mpegts --enable-encoder=eac3,mp2 \
  --enable-decoder=mjpeg,png,h264,hevc,mpeg1video,mpeg2video,mpeg4 \
  --enable-decoder=aac,ac3,eac3,mp2float,mp3float,flac,vorbis,opus,alac,dca,truehd,wmav2 \
  --enable-decoder=pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_s16be \
  --enable-parser=h264,hevc,mpeg4video,mpegvideo,aac,aac_latm,ac3,mpegaudio,flac,opus,vorbis,dca,mlp \
  --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,mpeg4_unpack_bframes,dump_extradata,extract_extradata \
  --enable-bsf=aac_adtstoasc --enable-protocol=http,https,tcp,tls > configure.log ||
  { tail -20 configure.log ffbuild/config.log; exit 1; }
make -j"$(nproc)" > make.log 2>&1 || { tail -30 make.log; exit 1; }
make install > /dev/null
grep -E 'define FFMPEG_LICENSE' config.h

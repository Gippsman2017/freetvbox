FROM alpine:3.25@sha256:b436c30db9439eb14e01f2bc03d221ef9d0ecca4b82fa33255e84119ef9a0d29
RUN apk add --no-cache alpine-sdk bash bsd-compat-headers cmake coreutils ffmpeg-dev findutils gettext-dev git gnu-libiconv-dev libdvbcsa-dev libvpx-dev linux-headers openssl-dev opus-dev python3 uriparser-dev wget x264-dev x265-dev zlib-dev
RUN adduser -D builder && addgroup builder abuild && addgroup -S tvheadend 2>/dev/null; adduser -S -G video tvheadend 2>/dev/null; true

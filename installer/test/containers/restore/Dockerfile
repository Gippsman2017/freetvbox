FROM freetvbox-box-shell AS box
FROM alpine:edge
RUN apk add -q --no-progress tvheadend ffmpeg nodejs
COPY --from=box /box /box
RUN ln -sf /box/busybox /bin/sh
ENV PATH=/box:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

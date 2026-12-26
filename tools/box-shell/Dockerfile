FROM ubuntu:14.04 AS busybox
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev make bzip2 curl ca-certificates
RUN curl -fsSL -o /busybox.tar.bz2 https://busybox.net/downloads/busybox-1.21.1.tar.bz2 \
  && echo "cd5be0912ec856110ae12c76c3ec9cd5cba1df45b5a9da2b095b8284d1481303  /busybox.tar.bz2" | sha256sum -c \
  && tar xjf /busybox.tar.bz2 && cd /busybox-1.21.1 && make defconfig > /dev/null \
  && sed -i -e 's/.*CONFIG_STATIC[ =].*/CONFIG_STATIC=y/' -e 's/^CONFIG_FEATURE_MOUNT_NFS=y/# CONFIG_FEATURE_MOUNT_NFS is not set/' \
    -e 's/^CONFIG_INETD=y/# CONFIG_INETD is not set/' .config \
  && (yes '' | make oldconfig > /dev/null) && make -j4 > /make.log 2>&1 || { tail -30 /make.log; exit 1; }
COPY cut-power.c /cut-power.c
RUN gcc -std=gnu99 -Wall -Wextra -Werror -O2 -static -o /cut-power /cut-power.c

FROM node:22-bookworm-slim
COPY --from=busybox /busybox-1.21.1/busybox /box/busybox
COPY --from=busybox /cut-power /usr/local/bin/cut-power
RUN for name in $(/box/busybox --list); do [ "$name" = busybox ] || ln -s busybox "/box/$name"; done \
  && ln -sf /box/busybox /bin/sh
ENV PATH=/box:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

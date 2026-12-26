FROM busybox:1.36-musl AS busybox
FROM node:22-bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends iproute2 iputils-ping sudo \
  nftables procps && rm -rf /var/lib/apt/lists/*
COPY --from=busybox /bin/busybox /box/bin/busybox
RUN mkdir -p /box/sbin /box/usr/bin /box/usr/sbin /box/tmp /box/proc /box/sys /box/dev /box/etc /box/root \
  && chroot /box /bin/busybox --install -s \
  && useradd --create-home --password "$(perl -e 'print crypt("fetch", "aa")')" --shell /bin/sh person \
  && printf 'Defaults use_pty\nperson ALL=(ALL) ALL\n' > /etc/sudoers.d/person

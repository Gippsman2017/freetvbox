FROM --platform=$BUILDPLATFORM alpine:3.22 AS alpine
RUN apk add --no-cache dropbear openssh-sftp-server curl

FROM freetvbox-box-shell
RUN export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin && apt-get update \
  && apt-get install -y --no-install-recommends dropbear-bin iptables && rm -rf /var/lib/apt/lists/*
COPY --from=alpine / /alpine-image
RUN mv /usr/sbin/dropbear /factory-dropbear && mkdir -p /etc/dropbear && ln -sf /box/busybox /bin/busybox

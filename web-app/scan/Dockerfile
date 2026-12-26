FROM debian:bookworm-slim
RUN apt-get -qq update && apt-get -qq install -y gcc-arm-linux-gnueabihf libc6-dev-armhf-cross make gcc libc6-dev xz-utils >/dev/null && rm -rf /var/lib/apt/lists/*
WORKDIR /v

FROM debian:bookworm-slim
RUN apt-get -qq update && apt-get -qq install -y binutils-arm-linux-gnueabihf gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf make gdb-multiarch dwarves file >/dev/null && rm -rf /var/lib/apt/lists/*
RUN apt-get -qq update && apt-get -qq install -y ccache >/dev/null && rm -rf /var/lib/apt/lists/*
WORKDIR /v

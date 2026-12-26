FROM mcr.microsoft.com/dotnet/sdk:8.0
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev iproute2 \
  && rm -rf /var/lib/apt/lists/*
COPY iphlpapi.c /tmp/iphlpapi.c
RUN gcc -shared -fPIC -o /usr/lib/libiphlpapi.dll.so /tmp/iphlpapi.c && ldconfig
COPY --from=node:22-bookworm-slim /usr/local/bin/node /usr/local/bin/node

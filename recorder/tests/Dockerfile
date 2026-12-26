FROM alpine:3.25@sha256:b436c30db9439eb14e01f2bc03d221ef9d0ecca4b82fa33255e84119ef9a0d29
RUN apk add --no-cache tvheadend python3 gcc musl-dev
COPY junk_free.c unsafe_rename.c /tmp/
RUN gcc -shared -fPIC -o /tmp/junk_free.so /tmp/junk_free.c && gcc -shared -fPIC -o /tmp/unsafe_rename.so /tmp/unsafe_rename.c

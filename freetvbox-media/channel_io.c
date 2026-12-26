#include <errno.h>
#include <unistd.h>
#include "channel_io.h"

int channel_read(int file, void *out, size_t size) {
  char *at = out;
  while (size) {
    const ssize_t got = read(file, at, size);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return -1;
    at += got;
    size -= (size_t)got;
  }
  return 0;
}

int channel_write(int file, const void *data, size_t size) {
  const char *at = data;
  while (size) {
    const ssize_t put = write(file, at, size);
    if (put < 0 && errno == EINTR) continue;
    if (put <= 0) return -1;
    at += put;
    size -= (size_t)put;
  }
  return 0;
}

#include <stdio.h>
#include <unistd.h>
#include "durable_file.h"

FILE *durable_file_open(const char *path, char *temporary, size_t size) {
  const int length = snprintf(temporary, size, "%s.new", path);
  if (length < 0 || (size_t)length >= size) return NULL;
  return fopen(temporary, "w");
}

int durable_file_commit(FILE *file, const char *temporary, const char *path) {
  const int written = fflush(file) == 0 && !ferror(file) && fsync(fileno(file)) == 0;
  const int closed = fclose(file) == 0;
  if (written && closed && rename(temporary, path) == 0) return 0;
  unlink(temporary);
  return -1;
}

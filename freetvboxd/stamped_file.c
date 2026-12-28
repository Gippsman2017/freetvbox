#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "stamped_file.h"

#define PATH_TEXT 256

unsigned char *stamped_file_read_all(const char *path, long limit, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  unsigned char *data = malloc((size_t)limit + 1);
  *size = data ? fread(data, 1, (size_t)limit + 1, file) : 0;
  fclose(file);
  if (data && *size <= (size_t)limit) {
    data[*size] = 0;
    return data;
  }
  free(data);
  return NULL;
}

int stamped_file_write(const char *path, int64_t stamp, const void *data, size_t size) {
  char temporary[PATH_TEXT + 8];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return 1;
  const int written = fwrite(&stamp, sizeof stamp, 1, file) == 1 &&
    fwrite(data, 1, size, file) == size;
  if (fclose(file) || !written) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, path) != 0;
}

int stamped_file_read(const char *path, int64_t *stamp, void *out, size_t size) {
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  const int read = fread(stamp, sizeof *stamp, 1, file) == 1 && fread(out, 1, size, file) == size;
  const int longer = fgetc(file) != EOF;
  fclose(file);
  return !read || longer;
}

int stamped_file_read_stamp(const char *path, int64_t *stamp) {
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  const int read = fread(stamp, sizeof *stamp, 1, file) == 1;
  fclose(file);
  return !read;
}

void stamped_file_set_stamp(const char *path, int64_t stamp) {
  FILE *file = fopen(path, "r+b");
  if (!file) return;
  fwrite(&stamp, sizeof stamp, 1, file);
  fclose(file);
}

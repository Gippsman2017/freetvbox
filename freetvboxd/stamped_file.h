#ifndef FREETVBOX_STAMPED_FILE_H
#define FREETVBOX_STAMPED_FILE_H

#include <stddef.h>
#include <stdint.h>

#define STAMPED_FILE_STAMP_BYTES ((long)sizeof(int64_t))

unsigned char *stamped_file_read_all(const char *path, long limit, size_t *size);
int stamped_file_write(const char *path, int64_t stamp, const void *data, size_t size);
int stamped_file_read(const char *path, int64_t *stamp, void *out, size_t size);
int stamped_file_read_stamp(const char *path, int64_t *stamp);
void stamped_file_set_stamp(const char *path, int64_t stamp);

#endif

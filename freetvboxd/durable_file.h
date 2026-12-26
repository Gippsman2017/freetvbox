#ifndef FREETVBOX_DURABLE_FILE_H
#define FREETVBOX_DURABLE_FILE_H

#include <stddef.h>
#include <stdio.h>

#define DURABLE_FILE_TEMPORARY_LIMIT 256

FILE *durable_file_open(const char *path, char *temporary, size_t size);
int durable_file_commit(FILE *file, const char *temporary, const char *path);

#endif

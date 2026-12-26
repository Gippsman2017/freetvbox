#ifndef FREETVBOX_LICENCE_FILES_H
#define FREETVBOX_LICENCE_FILES_H

#include <stddef.h>

#define LICENCE_FILES_FAILED -1

struct licence_file {
  const char *name;
  const char *data;
  size_t size;
};

extern const struct licence_file licence_files[];
extern const size_t licence_file_count;

int licence_files_install(const char *directory, const struct licence_file *files, size_t count);
void licence_files_start(void);

#endif

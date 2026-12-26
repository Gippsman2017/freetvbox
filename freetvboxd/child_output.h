#ifndef FREETVBOX_CHILD_OUTPUT_H
#define FREETVBOX_CHILD_OUTPUT_H

#include <stddef.h>
#include <sys/types.h>

int child_output_read_bytes(pid_t child, int input, int limit_ms, void *out, size_t size,
  size_t *used);
int child_output_read(pid_t child, int input, int limit_ms, char *out, size_t size);

#endif

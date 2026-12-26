#define _GNU_SOURCE
#include <dlfcn.h>
#include <malloc.h>
#include <string.h>

void free(void *block) {
  static void (*release)(void *);
  if (!release) release = (void (*)(void *))dlsym(RTLD_NEXT, "free");
  if (block) memset(block, 0x5a, malloc_usable_size(block));
  release(block);
}

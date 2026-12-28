#ifndef FREETVBOX_WIFI_MEMORY_H
#define FREETVBOX_WIFI_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#define WIFI_MEMORY_COMMAND 256

struct wifi_memory {
  uint32_t address;
  uint32_t bytes;
};

struct wifi_memory wifi_memory_aligned(struct wifi_memory memory);
int wifi_memory_command(const char *command, char *out, size_t size);

#endif

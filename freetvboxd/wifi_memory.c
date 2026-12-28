#include <stdio.h>
#include <string.h>
#include "wifi_memory.h"

#define DRIVER_COMMAND "insmod /home/hybroad/lib/wl_pcie.ko secdma_addr="
#define DRIVER_BLOCK_BYTES 0x10000u
#define DRIVER_RING_BYTES 0x4000u
#define DRIVER_NEEDS_BYTES 0x880000u

static struct wifi_memory memory_for_driver(struct wifi_memory given);
static int ring_crosses_block(uint32_t address);

struct wifi_memory wifi_memory_aligned(struct wifi_memory memory) {
  if (!ring_crosses_block(memory.address)) return memory;
  const uint32_t skipped = DRIVER_BLOCK_BYTES - memory.address % DRIVER_BLOCK_BYTES;
  if (memory.bytes < DRIVER_NEEDS_BYTES + skipped) return memory;
  return (struct wifi_memory){memory.address + skipped, memory.bytes - skipped};
}

int wifi_memory_command(const char *command, char *out, size_t size) {
  if (strncmp(command, DRIVER_COMMAND, strlen(DRIVER_COMMAND))) return 0;
  struct wifi_memory given;
  int read = 0;
  if (sscanf(command + strlen(DRIVER_COMMAND), "%x secdma_size=%x%n", &given.address,
    &given.bytes, &read) != 2) return 0;
  const struct wifi_memory used = memory_for_driver(given);
  if (used.address == given.address) return 0;
  const int length = snprintf(out, size, "%s0x%x secdma_size=0x%x%s", DRIVER_COMMAND, used.address,
    used.bytes, command + strlen(DRIVER_COMMAND) + read);
  return length > 0 && (size_t)length < size;
}

#ifdef WIFI_MEMORY_TEST_FILE
#define TEST_BLOCK_OFFSET 0xd000u

static struct wifi_memory memory_for_driver(struct wifi_memory given) {
  FILE *file = fopen(WIFI_MEMORY_TEST_FILE, "r");
  if (!file) return wifi_memory_aligned(given);
  const int repaired = fgetc(file) == 'r';
  fclose(file);
  const uint32_t moved = DRIVER_BLOCK_BYTES - given.address % DRIVER_BLOCK_BYTES + TEST_BLOCK_OFFSET;
  const struct wifi_memory bad = {given.address + moved, given.bytes - moved};
  printf("FREETVBOXD WIFI MEMORY TEST BAD=0x%x REPAIRED=%d\n", bad.address, repaired);
  return repaired ? wifi_memory_aligned(bad) : bad;
}
#else
static struct wifi_memory memory_for_driver(struct wifi_memory given) {
  return wifi_memory_aligned(given);
}
#endif

static int ring_crosses_block(uint32_t address) {
  return address % DRIVER_BLOCK_BYTES > DRIVER_BLOCK_BYTES - DRIVER_RING_BYTES;
}

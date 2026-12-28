#include <stdio.h>
#include <string.h>
#include "wifi_memory.h"

#define PAGE 0x1000u
#define GIVEN_BYTES 0x10b0000u
#define GOOD_START 0xa47ac000u
#define BAD_START 0xa47ad000u
#define DRIVER_BLOCKS 8
#define DRIVER_RINGS 7
#define RING_BYTES 0x4000u
#define DRIVER_BYTES 0x880000u
#define INSMOD "insmod /home/hybroad/lib/wl_pcie.ko "

static int failures;

static void test_the_two_known_starts(void);
static void test_every_page_loads_and_stays_inside(void);
static void test_good_memory_is_unchanged(void);
static void test_small_memory_is_unchanged(void);
static void test_command_of_the_failed_start(void);
static void test_other_commands_are_unchanged(void);
static int driver_finds_room(uint32_t address);
static void expect(int condition, const char *what);

int main(void) {
  test_the_two_known_starts();
  test_every_page_loads_and_stays_inside();
  test_good_memory_is_unchanged();
  test_small_memory_is_unchanged();
  test_command_of_the_failed_start();
  test_other_commands_are_unchanged();
  if (failures) return 1;
  printf("WIFI MEMORY TEST OK\n");
  return 0;
}

static void test_the_two_known_starts(void) {
  expect(driver_finds_room(GOOD_START), "the driver has room at the address of the good starts");
  expect(!driver_finds_room(BAD_START), "and none at the address of start 50");
}

static void test_every_page_loads_and_stays_inside(void) {
  for (uint32_t page = 0; page < 32; page++) {
    const struct wifi_memory given = {0xa47a0000u + page * PAGE, GIVEN_BYTES};
    const struct wifi_memory used = wifi_memory_aligned(given);
    expect(driver_finds_room(used.address), "the driver has room from any page");
    expect(used.address >= given.address && used.bytes >= DRIVER_BYTES &&
      used.address + used.bytes == given.address + given.bytes, "inside the memory it was given");
  }
}

static void test_good_memory_is_unchanged(void) {
  const struct wifi_memory used = wifi_memory_aligned((struct wifi_memory){GOOD_START, GIVEN_BYTES});
  expect(used.address == GOOD_START && used.bytes == GIVEN_BYTES, "a good address stays");
}

static void test_small_memory_is_unchanged(void) {
  const struct wifi_memory used = wifi_memory_aligned((struct wifi_memory){BAD_START, DRIVER_BYTES});
  expect(used.address == BAD_START, "no move past the end of the memory");
}

static void test_command_of_the_failed_start(void) {
  char out[WIFI_MEMORY_COMMAND] = "";
  expect(wifi_memory_command(INSMOD "secdma_addr=0xa47ad000 secdma_size=0x10b0000 intf_name=wlan0",
    out, sizeof out), "the command of start 50 changes");
  expect(!strcmp(out, INSMOD "secdma_addr=0xa47b0000 secdma_size=0x10ad000 intf_name=wlan0"),
    "to the next block of 64 KB");
  expect(!wifi_memory_command(INSMOD "secdma_addr=0xa47ad000 secdma_size=0x10b0000 intf_name=wlan0",
    out, 40), "a command that does not fit is not used");
}

static void test_other_commands_are_unchanged(void) {
  char out[WIFI_MEMORY_COMMAND];
  const char *const commands[] = {"rmmod wl.ko", "", INSMOD, INSMOD "secdma_addr=what",
    INSMOD "secdma_addr=0xa47ac000 secdma_size=0x10b0000 intf_name=wlan0",
    "insmod /home/hybroad/share/wlan/43570/7250UPK/dhd.ko secdma_addr=0xa47ad000 secdma_size=0x10b0000"};
  for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++) {
    expect(!wifi_memory_command(commands[i], out, sizeof out), commands[i]);
  }
}

static int driver_finds_room(uint32_t address) {
  int blocks = 0;
  for (int ring = 0; ring < DRIVER_RINGS; ring++) {
    const int crosses = ((address ^ (address + RING_BYTES - 1)) & 0x10000u) != 0;
    blocks += crosses ? 2 : 1;
  }
  return blocks <= DRIVER_BLOCKS;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

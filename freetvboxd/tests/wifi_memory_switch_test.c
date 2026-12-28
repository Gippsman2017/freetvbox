#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "wifi_memory.h"

#define COMMAND(address, bytes) "insmod /home/hybroad/lib/wl_pcie.ko secdma_addr=" address \
  " secdma_size=" bytes " intf_name=wlan0"

static int failures;

static void choose(const char *text);
static void expect(int condition, const char *what);

int main(void) {
  char out[WIFI_MEMORY_COMMAND] = "";
  const char *const good = COMMAND("0xa47ac000", "0x10b0000");
  unlink(WIFI_MEMORY_TEST_FILE);
  expect(!wifi_memory_command(good, out, sizeof out), "no file: a good address stays");
  choose("bad");
  expect(wifi_memory_command(good, out, sizeof out) &&
    !strcmp(out, COMMAND("0xa47bd000", "0x109f000")), "bad: the driver gets a bad address");
  choose("repaired");
  expect(wifi_memory_command(good, out, sizeof out) &&
    !strcmp(out, COMMAND("0xa47c0000", "0x109c000")), "repaired: the bad address is moved");
  unlink(WIFI_MEMORY_TEST_FILE);
  if (failures) return 1;
  printf("WIFI MEMORY SWITCH TEST OK\n");
  return 0;
}

static void choose(const char *text) {
  FILE *file = fopen(WIFI_MEMORY_TEST_FILE, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

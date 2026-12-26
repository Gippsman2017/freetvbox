#include <stdio.h>
#include <string.h>
#include "ui_network_rules.h"

#define STATUS_MS 1000
#define START_MS 4294960000u

static int failures;
static struct ui_network_watch watch;
static uint32_t now_ms;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL network rules: %s\n", name);
  failures++;
}

static int see(enum ui_network_kind kind, const char *ssid, const char *address, int seconds) {
  struct ui_network network = {.kind = kind};
  snprintf(network.ssid, sizeof network.ssid, "%s", ssid);
  snprintf(network.address, sizeof network.address, "%s", address);
  int announced = 0;
  for (int i = 0; i < seconds; i++) {
    announced += ui_network_follow(&watch, &network, now_ms);
    now_ms += STATUS_MS;
  }
  return announced;
}

static int cable(const char *address, int seconds) {
  return see(UI_NETWORK_ETHERNET, "", address, seconds);
}

static int wifi(const char *ssid, const char *address, int seconds) {
  return see(UI_NETWORK_WIFI, ssid, address, seconds);
}

static int none(int seconds) {
  return see(UI_NETWORK_NONE, "", "No network connection yet", seconds);
}

static void start_on_cable(void) {
  memset(&watch, 0, sizeof watch);
  now_ms = START_MS;
  cable("192.168.1.40", 20);
}

static void check_start(void) {
  memset(&watch, 0, sizeof watch);
  now_ms = START_MS;
  expect(!none(3) && !ui_network_symbol_stays(&watch, 0), "a start shows no loss at once");
  expect(!cable("192.168.1.40", 20), "the first connection is no change");
  memset(&watch, 0, sizeof watch);
  none(20);
  expect(ui_network_symbol_stays(&watch, 0), "a start with no network shows the loss");
  expect(!wifi("Home", "", 10) && !wifi("Home", "192.168.1.50", 10),
    "the first connection is no change after a wait");
  expect(!ui_network_symbol_stays(&watch, 0), "the first connection ends the loss");
}

static void check_changes(void) {
  start_on_cable();
  expect(wifi("Home", "192.168.1.50", 20) == 1, "Ethernet to Wi-Fi is one change");
  expect(cable("192.168.1.40", 20) == 1, "Wi-Fi to Ethernet is one change");
  expect(cable("192.168.1.41", 20) == 1, "a new address on the same link is one change");
  expect(cable("", 20) == 0 && !ui_network_symbol_stays(&watch, 0), "a gap in the address is none");
  expect(cable("192.168.1.41", 20) == 0, "the same address again is none");
  wifi("Home", "192.168.1.50", 20);
  expect(wifi("Shed", "192.168.1.50", 20) == 1, "a new Wi-Fi network is one change");
}

static void check_waiting_for_the_address(void) {
  start_on_cable();
  expect(!wifi("Home", "", 20), "a new link with no address waits");
  expect(ui_network_symbol_stays(&watch, 0), "the symbol waits with it");
  expect(wifi("Home", "192.168.1.50", 20) == 1, "the address shows when it arrives");
  expect(!ui_network_symbol_stays(&watch, 0), "then the symbol goes with the address");
}

static void check_loss(void) {
  start_on_cable();
  expect(!none(20) && ui_network_symbol_stays(&watch, 0), "a loss keeps the symbol");
  expect(cable("192.168.1.40", 20) == 1, "the same connection back after a loss is one change");
  expect(!ui_network_symbol_stays(&watch, 0), "a connection ends the loss");
  expect(ui_network_symbol_stays(&watch, 1), "Always keeps the symbol");
  none(2);
  expect(wifi("Home", "192.168.1.50", 20) == 1, "a short gap between two links is one change");
}

static void check_flicker(void) {
  start_on_cable();
  int announced = 0;
  for (int i = 0; i < 10; i++) {
    announced += none(3);
    announced += cable("192.168.1.40", 3);
  }
  expect(!announced && !ui_network_symbol_stays(&watch, 0), "a link that flickers shows nothing");
}

int main(void) {
  check_start();
  check_changes();
  check_waiting_for_the_address();
  check_loss();
  check_flicker();
  if (failures) return 1;
  printf("network rules tests passed\n");
  return 0;
}

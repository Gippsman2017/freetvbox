#include <stdio.h>
#include <string.h>
#include "ui_network_rules.h"

static int same_connection(const struct ui_network *a, const struct ui_network *b);
static int connection_changed(const struct ui_network_watch *watch);
static int differs(const char *known, const char *latest);
static void remember(struct ui_network_watch *watch);
static int is_address(const char *text);

int ui_network_follow(struct ui_network_watch *watch, const struct ui_network *network,
  uint32_t now_ms) {
  if (!watch->started || !same_connection(&watch->latest, network)) {
    watch->started = 1;
    watch->latest = *network;
    watch->latest_since_ms = now_ms;
  }
  if (now_ms - watch->latest_since_ms < UI_NETWORK_SETTLE_MS) return 0;
  if (network->kind == UI_NETWORK_NONE) {
    watch->lost = 1;
    watch->address_pending = 0;
    return 0;
  }
  if (connection_changed(watch)) watch->address_pending = 1;
  remember(watch);
  if (!watch->address_pending || !is_address(network->address)) return 0;
  watch->address_pending = 0;
  return 1;
}

int ui_network_symbol_stays(const struct ui_network_watch *watch, int always) {
  return always || watch->lost || watch->address_pending;
}

static int same_connection(const struct ui_network *a, const struct ui_network *b) {
  return a->kind == b->kind && !strcmp(a->ssid, b->ssid) && !strcmp(a->address, b->address);
}

static int connection_changed(const struct ui_network_watch *watch) {
  if (!watch->connected_before) return 0;
  if (watch->lost || watch->known.kind != watch->latest.kind) return 1;
  if (differs(watch->known.ssid, watch->latest.ssid)) return 1;
  return is_address(watch->latest.address) && differs(watch->known.address, watch->latest.address);
}

static int differs(const char *known, const char *latest) {
  return known[0] && latest[0] && strcmp(known, latest) != 0;
}

static void remember(struct ui_network_watch *watch) {
  const struct ui_network *latest = &watch->latest;
  struct ui_network *known = &watch->known;
  watch->connected_before = 1;
  watch->lost = 0;
  known->kind = latest->kind;
  if (latest->ssid[0]) snprintf(known->ssid, sizeof known->ssid, "%s", latest->ssid);
  if (!is_address(latest->address)) return;
  snprintf(known->address, sizeof known->address, "%s", latest->address);
}

static int is_address(const char *text) {
  return text[0] >= '0' && text[0] <= '9';
}

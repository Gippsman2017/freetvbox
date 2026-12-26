#ifndef FREETVBOX_UI_NETWORK_RULES_H
#define FREETVBOX_UI_NETWORK_RULES_H

#include <stdint.h>
#include "ui.h"

#define UI_NETWORK_SETTLE_MS 4000

struct ui_network_watch {
  struct ui_network latest;
  struct ui_network known;
  uint32_t latest_since_ms;
  int started;
  int connected_before;
  int lost;
  int address_pending;
};

int ui_network_follow(struct ui_network_watch *watch, const struct ui_network *network,
  uint32_t now_ms);
int ui_network_symbol_stays(const struct ui_network_watch *watch, int always);

#endif

#ifndef FREETVBOX_NETWORK_H
#define FREETVBOX_NETWORK_H

#include <stddef.h>
#include "ui.h"

#define NETWORK_WL "/home/hybroad/bin/wl"
#define NETWORK_WIFI_ADDRESS "/tmp/freetvbox-dhcp/wlan0/address"

int network_start(void);
void network_copy(struct ui_network *network);
void network_describe_json(char *out, size_t size);
int network_bars(int rssi_dbm);
const char *network_kind_name(enum ui_network_kind kind);
int network_wl_ssid(const char *line, char *out, size_t size);

#endif

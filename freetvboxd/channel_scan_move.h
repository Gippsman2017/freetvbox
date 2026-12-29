#ifndef FREETVBOX_CHANNEL_SCAN_MOVE_H
#define FREETVBOX_CHANNEL_SCAN_MOVE_H

#include "channel_scan_rules.h"
#include "cjson/cJSON.h"

int channel_scan_move(const char *from_mux, const char *to_mux);
enum channel_scan_pairing channel_scan_pair_listed(const cJSON *old, const cJSON *service);

#endif

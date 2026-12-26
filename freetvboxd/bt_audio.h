#ifndef FREETVBOX_BT_AUDIO_H
#define FREETVBOX_BT_AUDIO_H

#include <stdint.h>
#include "bt_bond.h"

void bt_audio_init(const char *run_directory, const char *data_directory);
int bt_audio_is_command(const char *command);
void bt_audio_command(const char *command, int bluetooth_ready);
int bt_audio_owns_address(const uint8_t address[BT_ADDRESS_BYTES]);

#endif

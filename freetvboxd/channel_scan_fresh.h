#ifndef FREETVBOX_CHANNEL_SCAN_FRESH_H
#define FREETVBOX_CHANNEL_SCAN_FRESH_H

#include <stdint.h>

void channel_scan_fresh_open(const char *path);
void channel_scan_fresh_add(const char *path, uint32_t frequency_hz);
void channel_scan_fresh_close(const char *path);
int channel_scan_fresh_has(uint32_t frequency_hz);

#endif

#ifndef FREETVBOX_CHANNEL_SCAN_REPORT_H
#define FREETVBOX_CHANNEL_SCAN_REPORT_H

#include "channel_scan_rules.h"

void channel_scan_report_begin(void);
void channel_scan_report_reading(uint32_t frequency_hz, const struct channel_scan_reading *reading);
void channel_scan_report_muxes(const struct channel_scan_mux *muxes, int count);
void channel_scan_report_save(const char *path, int64_t now, const char *problem);

#endif

#ifndef FREETVBOX_AD_SCAN_H
#define FREETVBOX_AD_SCAN_H

#include "ad_breaks.h"

typedef int (*ad_scan_standby_fn)(void);

int ad_scan_start(ad_scan_standby_fn standing_by);
int ad_scan_working(void);
int ad_scan_read_breaks(const char *recording_path, struct ad_break *breaks, int limit);
void ad_scan_forget(const char *recording_path);

#endif

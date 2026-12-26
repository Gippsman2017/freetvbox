#ifndef FREETVBOX_VSYNC_H
#define FREETVBOX_VSYNC_H

#include <stdint.h>

int vsync_start(void);
int vsync_steady_50hz(void);
uint32_t vsync_count(void);
uint32_t vsync_since_us(void);
uint32_t vsync_period_us(void);
uint32_t vsync_wait_after(uint32_t seen, int timeout_ms);

#endif

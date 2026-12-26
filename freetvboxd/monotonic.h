#ifndef FREETVBOX_MONOTONIC_H
#define FREETVBOX_MONOTONIC_H

#include <stdint.h>

int64_t monotonic_ms(void);
int64_t monotonic_us(void);
uint32_t monotonic_lvgl_tick(void);
void monotonic_start_at_ms(int64_t ms);

#endif

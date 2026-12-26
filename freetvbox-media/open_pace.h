#ifndef FREETVBOX_MEDIA_OPEN_PACE_H
#define FREETVBOX_MEDIA_OPEN_PACE_H

#include <stdint.h>

#define OPEN_PACE_AT_ONCE 20
#define OPEN_PACE_GAP_MS 100

int open_pace_wait_ms(int64_t *due_ms, int64_t now_ms);
void open_pace_hold(void);

#endif

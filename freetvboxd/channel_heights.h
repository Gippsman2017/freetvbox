#ifndef FREETVBOX_CHANNEL_HEIGHTS_H
#define FREETVBOX_CHANNEL_HEIGHTS_H

#include "ui.h"

#define CHANNEL_HEIGHTS_FILE "/tmp/sda1/freetvbox/channel-heights.txt"

void channel_heights_load(const char *path);
int channel_heights_note(const char *service, unsigned height);
void channel_heights_apply(struct ui_channel *channels, int count);
unsigned channel_heights_of(const char *service);

#endif

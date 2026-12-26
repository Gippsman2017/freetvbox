#ifndef FREETVBOX_MEDIA_CHANNEL_IO_H
#define FREETVBOX_MEDIA_CHANNEL_IO_H

#include <stddef.h>

int channel_read(int file, void *out, size_t size);
int channel_write(int file, const void *data, size_t size);

#endif

#ifndef FREETVBOX_OWN_STREAM_LOGOS_H
#define FREETVBOX_OWN_STREAM_LOGOS_H

#include <stddef.h>
#include "own_streams.h"

void own_stream_logos_use(const char *directory);
int own_stream_logo_save(const char *id, const char *base64);
void own_stream_logo_remove(const char *id);
unsigned char *own_stream_logo_png(const char *id, size_t *size);
void own_stream_logos_show(const struct ui_channel *channels, int count);

#endif

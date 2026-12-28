#ifndef FREETVBOX_IMAGERY_H
#define FREETVBOX_IMAGERY_H

#include <stddef.h>
#include <stdint.h>
#include "picture.h"
#include "ui.h"

int imagery_start(int channel_logos, int programme_pictures);
void imagery_set_channel_logos(int enabled);
void imagery_set_programme_pictures(int enabled);
void imagery_note_channels(const struct ui_channel *channels, int count);
void imagery_request_programme(uint32_t event_id, int channel_number, int64_t start, int64_t stop,
  const char *title);
void imagery_request_series_picture(int channel_number, int64_t start, int64_t stop,
  const char *title);
void imagery_apply(void);
int imagery_decode_jpeg(const unsigned char *jpeg, size_t size, struct picture *out);

#endif

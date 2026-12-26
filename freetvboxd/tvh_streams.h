#ifndef FREETVBOX_TVH_STREAMS_H
#define FREETVBOX_TVH_STREAMS_H

#include <stdint.h>
#include "cjson/cJSON.h"
#include "ts_tracks.h"

void tvh_streams_keep_teletext(struct ts_tracks *tracks, uint16_t pid, const char *type);
void tvh_streams_settle_teletext(struct ts_tracks *tracks);
int tvh_streams_offer_subtitles(const cJSON *streams);

#endif

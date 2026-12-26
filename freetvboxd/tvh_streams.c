#include <string.h>
#include "tvh_streams.h"

#define TVH_TEXTSUB_BASE 0x2000

void tvh_streams_keep_teletext(struct ts_tracks *tracks, uint16_t pid, const char *type) {
  if (!strcmp(type, "TELETEXT") && !tracks->teletext_pid) tracks->teletext_pid = pid;
  if (!strcmp(type, "TEXTSUB") && pid > TVH_TEXTSUB_BASE) {
    tracks->subtitle_page = ts_tracks_page_from_decimal(pid - TVH_TEXTSUB_BASE);
  }
}

void tvh_streams_settle_teletext(struct ts_tracks *tracks) {
  if (!tracks->subtitle_page) tracks->teletext_pid = 0;
}

int tvh_streams_offer_subtitles(const cJSON *streams) {
  struct ts_tracks tracks;
  memset(&tracks, 0, sizeof tracks);
  const cJSON *stream;
  cJSON_ArrayForEach(stream, streams) {
    const cJSON *type = cJSON_GetObjectItem(stream, "type");
    const cJSON *pid = cJSON_GetObjectItem(stream, "pid");
    if (!cJSON_IsString(type) || !cJSON_IsNumber(pid)) continue;
    tvh_streams_keep_teletext(&tracks, (uint16_t)pid->valuedouble, type->valuestring);
  }
  tvh_streams_settle_teletext(&tracks);
  return tracks.teletext_pid != 0;
}

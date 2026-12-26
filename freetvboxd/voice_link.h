#ifndef FREETVBOX_VOICE_LINK_H
#define FREETVBOX_VOICE_LINK_H

#include <stddef.h>
#include <stdint.h>

enum voice_link_result {
  VOICE_LINK_TEXT,
  VOICE_LINK_UNREACHABLE,
  VOICE_LINK_FAILED,
};

enum voice_link_result voice_link_decode(const char *socket_path, const int16_t *pcm, int count,
  int timeout_seconds, char *text, size_t size);

#endif

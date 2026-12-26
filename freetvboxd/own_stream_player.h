#ifndef FREETVBOX_OWN_STREAM_PLAYER_H
#define FREETVBOX_OWN_STREAM_PLAYER_H

#include "ui.h"

#define OWN_STREAM_URL "http://127.0.0.1:9990/streams/live?run=%u"

struct own_stream_player {
  int (*start)(const char *url);
  void (*stop)(void);
  int64_t (*now_ms)(void);
  int64_t (*now)(void);
  void (*list_changed)(void);
};

int own_stream_player_begin(const struct own_stream_player *player, const char *id);
void own_stream_player_follow(struct ui_stream_now *shown);
void own_stream_player_end(void);

#endif

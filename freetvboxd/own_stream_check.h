#ifndef FREETVBOX_OWN_STREAM_CHECK_H
#define FREETVBOX_OWN_STREAM_CHECK_H

#include "own_stream_facts.h"

#define OWN_STREAM_PLAYLIST_LIMIT (128 * 1024)
#define OWN_STREAM_CHECKS_AT_ONCE 2

enum own_stream_check_answer {
  OWN_STREAM_CHECK_DONE,
  OWN_STREAM_CHECK_PLAYLIST,
  OWN_STREAM_CHECK_BUSY,
  OWN_STREAM_CHECK_FAILED,
};

enum own_stream_check_answer own_stream_check(const char *address, struct own_stream_facts *facts,
  char **playlist);
int own_stream_check_saw_video(const char *address);
int own_stream_playlist_text(const char *text);

#endif

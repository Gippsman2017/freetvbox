#ifndef FREETVBOX_OWN_STREAM_SESSION_H
#define FREETVBOX_OWN_STREAM_SESSION_H

#include "own_stream_retry.h"
#include "ui.h"

#define OWN_STREAM_WORD_SIZE 24

struct own_stream_session_view {
  enum own_stream_link link;
  int video;
  char title[UI_LONG_TEXT];
  char refusal[OWN_STREAM_WORD_SIZE];
};

unsigned own_stream_session_open(const char *address, int sound_only);
void own_stream_session_read(unsigned run, struct own_stream_session_view *view);
int own_stream_session_serve(int client, unsigned run);
void own_stream_session_fail(void);
void own_stream_session_close(void);

#endif

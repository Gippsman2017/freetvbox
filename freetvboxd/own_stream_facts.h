#ifndef FREETVBOX_OWN_STREAM_FACTS_H
#define FREETVBOX_OWN_STREAM_FACTS_H

#include "own_streams.h"

struct own_stream_facts {
  int plays;
  enum own_stream_kind kind;
  char refusal[OWN_STREAM_REFUSAL_SIZE];
  char codec[OWN_STREAM_CODEC_SIZE];
  char station[UI_TEXT];
};

int own_stream_facts_read(const char *json, struct own_stream_facts *out);

#endif

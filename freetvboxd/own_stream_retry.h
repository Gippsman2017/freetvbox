#ifndef FREETVBOX_OWN_STREAM_RETRY_H
#define FREETVBOX_OWN_STREAM_RETRY_H

#include <stdint.h>

#define OWN_STREAM_CONNECT_LIMIT_MS 25000
#define OWN_STREAM_CHECK_AGAIN_MS 60000
#define OWN_STREAM_STEADY_MS 60000

enum own_stream_link {
  OWN_STREAM_LINK_CLOSED,
  OWN_STREAM_LINK_CONNECTING,
  OWN_STREAM_LINK_PLAYING,
  OWN_STREAM_LINK_ENDED,
};

enum own_stream_step {
  OWN_STREAM_WAIT,
  OWN_STREAM_CONNECT,
  OWN_STREAM_DISCONNECT,
};

struct own_stream_retry {
  int64_t since_ms;
  int64_t next_ms;
  int quick_tries;
  int has_played;
  int playing;
  int silent;
};

enum own_stream_step own_stream_retry_step(struct own_stream_retry *retry,
  enum own_stream_link link, int64_t now_ms);

#endif

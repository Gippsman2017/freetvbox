#include "own_stream_retry.h"

static const int quick_waits_ms[] = {500, 3000, 8000};
#define QUICK_TRIES ((int)(sizeof quick_waits_ms / sizeof quick_waits_ms[0]))

static void note_playing(struct own_stream_retry *retry, int64_t now_ms);
static void note_lost(struct own_stream_retry *retry, int64_t now_ms);

enum own_stream_step own_stream_retry_step(struct own_stream_retry *retry,
  enum own_stream_link link, int64_t now_ms) {
  if (link == OWN_STREAM_LINK_PLAYING) {
    note_playing(retry, now_ms);
    return OWN_STREAM_WAIT;
  }
  if (link == OWN_STREAM_LINK_CLOSED) {
    if (now_ms < retry->next_ms) return OWN_STREAM_WAIT;
    retry->since_ms = now_ms;
    retry->playing = 0;
    return OWN_STREAM_CONNECT;
  }
  const int stuck = link == OWN_STREAM_LINK_CONNECTING &&
    now_ms - retry->since_ms >= OWN_STREAM_CONNECT_LIMIT_MS;
  if (link == OWN_STREAM_LINK_CONNECTING && !stuck) return OWN_STREAM_WAIT;
  note_lost(retry, now_ms);
  return OWN_STREAM_DISCONNECT;
}

static void note_playing(struct own_stream_retry *retry, int64_t now_ms) {
  if (!retry->playing) retry->since_ms = now_ms;
  retry->playing = 1;
  retry->has_played = 1;
  retry->silent = 0;
  if (now_ms - retry->since_ms >= OWN_STREAM_STEADY_MS) retry->quick_tries = 0;
}

static void note_lost(struct own_stream_retry *retry, int64_t now_ms) {
  retry->playing = 0;
  const int quick = retry->has_played && !retry->silent && retry->quick_tries < QUICK_TRIES;
  retry->next_ms = now_ms +
    (quick ? quick_waits_ms[retry->quick_tries++] : OWN_STREAM_CHECK_AGAIN_MS);
  if (!quick) retry->silent = 1;
}

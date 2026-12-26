#ifndef FREETVBOX_WEB_LIVE_RELAY_H
#define FREETVBOX_WEB_LIVE_RELAY_H

#include <stddef.h>
#include "lock_watch.h"
#include "upstream.h"

void live_relay_configure(const struct upstream *tvheadend, const struct upstream *freetvboxd);
struct live_relay_guest {
  int (*still_allowed)(unsigned peer);
  unsigned peer;
};

int live_relay_serve(int client, const char *channel_uuid, const char *channel_name,
  const struct live_relay_guest *guest);
int live_relay_channel(char *out, size_t size);

#endif

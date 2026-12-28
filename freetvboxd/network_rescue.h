#ifndef FREETVBOX_NETWORK_RESCUE_H
#define FREETVBOX_NETWORK_RESCUE_H

#include <stdint.h>

#define NETWORK_RESCUE_AFTER_SECONDS (10 * 60)
#define NETWORK_RESCUE_BETWEEN_SECONDS (24 * 60 * 60)

#define NETWORK_RESCUE_CONNECTION_LISTS 2

typedef int (*network_rescue_answer_fn)(void);

struct network_rescue_hooks {
  network_rescue_answer_fn standing_by;
  network_rescue_answer_fn quiet;
  network_rescue_answer_fn restart;
};

struct network_rescue_paths {
  const char *ethernet_address;
  const char *wifi_address;
  const char *last_start;
  const char *last_restart;
  const char *install_pending;
  const char *connections[NETWORK_RESCUE_CONNECTION_LISTS];
};

enum network_rescue_step {
  NETWORK_RESCUE_WAIT,
  NETWORK_RESCUE_RESTART,
  NETWORK_RESCUE_DONE,
};

int network_rescue_has_address(void);
void network_rescue_start(const struct network_rescue_hooks *hooks);
enum network_rescue_step network_rescue_check(const struct network_rescue_paths *paths,
  const struct network_rescue_hooks *hooks, int64_t running_seconds, int64_t now);

#endif

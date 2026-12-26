#ifndef FREETVBOX_INSTALL_HOLD_H
#define FREETVBOX_INSTALL_HOLD_H

#include <stdint.h>

#define INSTALL_HOLD_FILE "/tmp/sda1/freetvbox/installing"
#define INSTALL_HOLD_POLL_MS 1000
#define INSTALL_HOLD_STALE_MS (5 * 60 * 1000)
#define INSTALL_HOLD_CONTENT_BYTES 64

enum install_hold_state {
  INSTALL_HOLD_OFF,
  INSTALL_HOLD_ON,
  INSTALL_HOLD_STOPPED,
};

struct install_hold {
  const char *path;
  int64_t next_poll_ms;
  int64_t changed_ms;
  char content[INSTALL_HOLD_CONTENT_BYTES];
  int seen;
  enum install_hold_state state;
};

void install_hold_start(struct install_hold *hold, const char *path);
enum install_hold_state install_hold_poll(struct install_hold *hold, int64_t now_ms);
int install_hold_dismiss(struct install_hold *hold);
int install_hold_beat(const char *path, int64_t now_ms);
int install_hold_stop(const char *path);
int install_hold_clear(const char *path);

#endif

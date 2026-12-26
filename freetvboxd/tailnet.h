#ifndef FREETVBOX_TAILNET_H
#define FREETVBOX_TAILNET_H

#include <stddef.h>
#include "kit.h"

#define TAILNET_TEXT 128
#define TAILNET_LINK_TEXT 256

enum tailnet_state {
  TAILNET_OFF,
  TAILNET_SETTING_UP,
  TAILNET_SETUP_FAILED,
  TAILNET_STARTING,
  TAILNET_SIGN_IN,
  TAILNET_ON,
};

struct tailnet_view {
  enum tailnet_state state;
  int percent;
  char sign_in_link[TAILNET_LINK_TEXT];
  char account[TAILNET_TEXT];
  char name[TAILNET_TEXT];
  char address[TAILNET_TEXT];
  char home_address[TAILNET_TEXT];
};

struct tailnet_facts {
  int enabled;
  enum kit_state kit;
  int percent;
  int running;
  const char *status_json;
};

void tailnet_start(void);
void tailnet_set_enabled(int enabled);
void tailnet_sign_out(void);
void tailnet_wait_signed_out(int longest_seconds);
void tailnet_read_view(struct tailnet_view *view);
void tailnet_home_address(char *out, size_t size);
void tailnet_status_json(char *out, size_t size);

void tailnet_view_from(const struct tailnet_facts *facts, struct tailnet_view *view);
void tailnet_device_name(const char *hostname, char *out, size_t size);
void tailnet_view_json(const struct tailnet_view *view, char *out, size_t size);
const char *tailnet_state_name(enum tailnet_state state);

#endif

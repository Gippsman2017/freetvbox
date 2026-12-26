#ifndef FREETVBOX_TVHEADEND_LOGINS_H
#define FREETVBOX_TVHEADEND_LOGINS_H

#include "tvheadend_logins_rules.h"

#define TVHEADEND_ADMIN_FILE "tvheadend-admin.password"
#define TVHEADEND_APP_FILE "tvheadend-apps.password"
#define TVHEADEND_ADDRESS_LIMIT 64

enum tvheadend_app_state {
  TVHEADEND_APP_OFF,
  TVHEADEND_APP_WORKING,
  TVHEADEND_APP_ON,
  TVHEADEND_APP_CHANGED,
  TVHEADEND_APP_FAILED,
};

enum tvheadend_app_action {
  TVHEADEND_APP_NO_ACTION,
  TVHEADEND_APP_TURN_ON,
  TVHEADEND_APP_RESET,
  TVHEADEND_APP_TURN_OFF,
};

struct tvheadend_app_view {
  enum tvheadend_app_state state;
  char address[TVHEADEND_ADDRESS_LIMIT];
  char username[16];
  char password[LOGINS_PASSWORD_LIMIT];
  unsigned generation;
};

void tvheadend_logins_start(const char *data_directory, int (*tuners_idle)(void));
void tvheadend_logins_view(struct tvheadend_app_view *view);
void tvheadend_logins_request(enum tvheadend_app_action action);
int tvheadend_logins_apply(enum tvheadend_app_action action);
char *tvheadend_logins_json(void);
const char *tvheadend_app_state_name(enum tvheadend_app_state state);
int tvheadend_logins_lan_contains(unsigned address);

#endif

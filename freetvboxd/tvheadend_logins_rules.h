#ifndef FREETVBOX_TVHEADEND_LOGINS_RULES_H
#define FREETVBOX_TVHEADEND_LOGINS_RULES_H

#include <stddef.h>
#include "cjson/cJSON.h"

#define LOGINS_ADMIN_USERNAME "admin"
#define LOGINS_APP_USERNAME "apps"
#define LOGINS_ADMIN_COMMENT "Freetvbox admin"
#define LOGINS_APP_COMMENT "Freetvbox: login for other apps"
#define LOGINS_LOOPBACK_COMMENT "Loopback only (box startup scripts)"
#define LOGINS_LIVE_COMMENT "Freetvbox: live channels for players on the home network"
#define LOGINS_LOOPBACK_PREFIX "127.0.0.0/8"
#define LOGINS_LINK_LOCAL_PREFIX "169.254.0.0/16"
#define LOGINS_ACCESS_GRID "/api/access/entry/grid?limit=500"
#define LOGINS_PASSWORD_GRID "/api/passwd/entry/grid?limit=500"
#define LOGINS_PASSWORD_LIMIT 64
#define LOGINS_PREFIX_TEXT 512
#define LOGINS_PASSWORD_ALPHABET "abcdefghjkmnpqrstuvwxyz23456789"
#define LOGINS_ROUTE_PATH "/tvheadend-login"

struct logins_port {
  cJSON *(*get)(void *context, const char *path);
  int (*post)(void *context, const char *path, const char *form);
  void *context;
};

struct logins_wanted {
  const char *admin_password;
  const char *app_password;
  const char *lan_prefixes;
  int admin_is_new;
};

enum logins_route {
  LOGINS_ROUTE_NONE,
  LOGINS_ROUTE_READ,
  LOGINS_ROUTE_TURN_ON,
  LOGINS_ROUTE_RESET,
  LOGINS_ROUTE_TURN_OFF,
};

enum logins_app_health {
  LOGINS_APP_NONE,
  LOGINS_APP_WORKS,
  LOGINS_APP_CHANGED,
};

int logins_tend(const struct logins_port *port, const struct logins_wanted *wanted,
  enum logins_app_health *app);
int logins_replace_app_password(const struct logins_port *port, const char *password);
int logins_remove_app(const struct logins_port *port);
int logins_restore_loopback(const struct logins_port *admin_port);
int logins_adopt_admin(const cJSON *password_grid, char *out, size_t size);
int logins_password_of(const cJSON *entry, char *out, size_t size);
int logins_same_prefixes(const char *a, const char *b);
int logins_network_prefix(unsigned address, unsigned netmask, char *out, size_t size);
int logins_lan_prefix(unsigned address, unsigned netmask, char *out, size_t size);
void logins_safe_prefixes(const char *text, char *out, size_t size);
int logins_prefixes_contain(const char *prefixes, unsigned address);
int logins_loopback_prefix(const char *prefix);
int logins_restart_due(int idle, long waiting_since, long now, long limit);
enum logins_route logins_route_of(const char *method, const char *request_path);
void logins_password_from_bytes(const unsigned char *bytes, size_t count, char *out, size_t size);

#endif

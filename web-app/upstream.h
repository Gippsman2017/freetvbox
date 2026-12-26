#ifndef FREETVBOX_WEB_UPSTREAM_H
#define FREETVBOX_WEB_UPSTREAM_H

#include <stddef.h>

struct upstream {
  int port;
  int timeout_seconds;
};

struct upstream_response {
  int status;
  char *body;
  size_t size;
};

int upstream_get(const struct upstream *target, const char *path,
  struct upstream_response *response);
int upstream_post_form(const struct upstream *target, const char *path, const char *form,
  struct upstream_response *response);
int upstream_send(const struct upstream *target, const char *method, const char *path,
  const char *type, const char *body, struct upstream_response *response);
int upstream_send_as(const struct upstream *target, const char *agent_id, const char *method,
  const char *path, const char *type, const char *body, struct upstream_response *response);
int upstream_agent_id_fits(const char *text);
int upstream_open_stream(const struct upstream *target, const char *path, int timeout_seconds);
int upstream_relay(const struct upstream *target, const char *path, int client);
void upstream_response_free(struct upstream_response *response);

#endif

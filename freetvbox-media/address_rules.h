#ifndef FREETVBOX_MEDIA_ADDRESS_RULES_H
#define FREETVBOX_MEDIA_ADDRESS_RULES_H

#include <sys/socket.h>

struct address_limits {
  const char *only_host;
  int public_only;
  const char *refused_host;
};

int address_allowed(const struct sockaddr *address, socklen_t size,
  const struct address_limits *limits);

#endif

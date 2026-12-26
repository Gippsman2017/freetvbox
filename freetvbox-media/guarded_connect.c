#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include "address_rules.h"
#include "fetcher.h"
#include "guarded_connect.h"
#include "open_pace.h"

static int resolving;
static int refused;

int __real_connect(int file, const struct sockaddr *address, socklen_t size);
int __wrap_connect(int file, const struct sockaddr *address, socklen_t size);
int __real_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints,
  struct addrinfo **out);
int __wrap_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints,
  struct addrinfo **out);

int __wrap_connect(int file, const struct sockaddr *address, socklen_t size) {
  const struct address_limits limits = fetcher_address_limits();
  const int allowed = resolving || address_allowed(address, size, &limits);
  if (allowed && !resolving && limits.public_only) open_pace_hold();
  if (allowed) {
    return __real_connect(file, address, size);
  }
  fprintf(stderr, "MEDIA ADDRESS REFUSED\n");
  refused = 1;
  errno = EACCES;
  return -1;
}

int __wrap_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints,
  struct addrinfo **out) {
  resolving = 1;
  const int result = __real_getaddrinfo(host, service, hints, out);
  resolving = 0;
  return result;
}

void guard_start(void) {
  refused = 0;
}

int guard_refused(void) {
  return refused;
}

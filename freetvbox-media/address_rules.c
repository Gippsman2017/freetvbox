#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdint.h>
#include <string.h>
#include "address_rules.h"

#define NAT64_FIRST 0x00
#define NAT64_SECOND 0x64
#define SIX_TO_FOUR_FIRST 0x20
#define SIX_TO_FOUR_SECOND 0x02
#define PUBLIC_SIX_BITS 3
#define HOME_SIX_BYTES 7

struct four_range {
  uint32_t network;
  int bits;
};

struct six_range {
  uint8_t network[4];
  int bits;
};

static const struct four_range private_fours[] = {
  {0x0a000000, 8}, {0x64400000, 10}, {0xac100000, 12}, {0xc0000000, 24}, {0xc0000200, 24},
  {0xc0586300, 24}, {0xc0a80000, 16}, {0xc6120000, 15}, {0xc6336400, 24}, {0xcb007100, 24},
};
static const struct six_range special_sixes[] = {
  {{0x20, 0x01, 0x00, 0x00}, 23}, {{0x20, 0x01, 0x0d, 0xb8}, 32}, {{0x3f, 0xff, 0x00, 0x00}, 20},
};
static const uint8_t public_six[] = {0x20};

static int four_allowed(struct in_addr host, const struct address_limits *limits);
static int six_allowed(const struct in6_addr *host, const struct address_limits *limits);
static int four_public(struct in_addr host);
static int six_public(const struct in6_addr *host);
static int near_this_box(int family, const uint8_t *host, size_t size, int whole_network);
static int same_network(const uint8_t *one, const uint8_t *other, const uint8_t *mask,
  size_t size);
static int same_bits(const uint8_t *one, const uint8_t *other, int bits);
static const uint8_t *host_of(const struct sockaddr *address);

int address_allowed(const struct sockaddr *address, socklen_t size,
  const struct address_limits *limits) {
  if (address->sa_family == AF_INET && size >= (socklen_t)sizeof(struct sockaddr_in)) {
    struct sockaddr_in four;
    memcpy(&four, address, sizeof four);
    return four_allowed(four.sin_addr, limits);
  }
  if (address->sa_family != AF_INET6 || size < (socklen_t)sizeof(struct sockaddr_in6)) return 0;
  struct sockaddr_in6 six;
  memcpy(&six, address, sizeof six);
  if (!IN6_IS_ADDR_V4MAPPED(&six.sin6_addr)) return six_allowed(&six.sin6_addr, limits);
  struct in_addr mapped;
  memcpy(&mapped, six.sin6_addr.s6_addr + 12, sizeof mapped);
  return four_allowed(mapped, limits);
}

static int four_allowed(struct in_addr host, const struct address_limits *limits) {
  const uint32_t number = ntohl(host.s_addr);
  const uint32_t first = number >> 24;
  if (first == 0 || first == 127 || first >= 224 || number >> 16 == 0xa9fe) return 0;
  if (limits->public_only && !four_public(host)) return 0;
  if (near_this_box(AF_INET, (const uint8_t *)&host, sizeof host, limits->public_only)) return 0;
  struct in_addr refused;
  if (limits->refused_host && (!inet_aton(limits->refused_host, &refused) ||
    refused.s_addr == host.s_addr)) return 0;
  struct in_addr only;
  return !limits->only_host ||
    (inet_aton(limits->only_host, &only) && only.s_addr == host.s_addr);
}

static int six_allowed(const struct in6_addr *host, const struct address_limits *limits) {
  const uint8_t *bytes = host->s6_addr;
  const int wraps_four = (bytes[0] == NAT64_FIRST && bytes[1] == NAT64_SECOND) ||
    (bytes[0] == SIX_TO_FOUR_FIRST && bytes[1] == SIX_TO_FOUR_SECOND);
  if (limits->only_host || wraps_four || !bytes[0]) return 0;
  if (IN6_IS_ADDR_LINKLOCAL(host) || IN6_IS_ADDR_MULTICAST(host)) return 0;
  if (limits->public_only && !six_public(host)) return 0;
  return !near_this_box(AF_INET6, bytes, sizeof *host, limits->public_only);
}

static int four_public(struct in_addr host) {
  const uint32_t number = ntohl(host.s_addr);
  for (size_t i = 0; i < sizeof private_fours / sizeof private_fours[0]; i++) {
    const int rest = 32 - private_fours[i].bits;
    if (number >> rest == private_fours[i].network >> rest) return 0;
  }
  return 1;
}

static int six_public(const struct in6_addr *host) {
  if (!same_bits(host->s6_addr, public_six, PUBLIC_SIX_BITS)) return 0;
  for (size_t i = 0; i < sizeof special_sixes / sizeof special_sixes[0]; i++) {
    if (same_bits(host->s6_addr, special_sixes[i].network, special_sixes[i].bits)) return 0;
  }
  return 1;
}

static int near_this_box(int family, const uint8_t *host, size_t size, int whole_network) {
  struct ifaddrs *all;
  if (getifaddrs(&all)) return 1;
  int found = 0;
  for (const struct ifaddrs *at = all; at && !found; at = at->ifa_next) {
    if (!at->ifa_addr || at->ifa_addr->sa_family != family) continue;
    const uint8_t *own = host_of(at->ifa_addr);
    if (!whole_network) found = !memcmp(own, host, size);
    else found = !at->ifa_netmask || same_network(own, host, host_of(at->ifa_netmask), size);
  }
  freeifaddrs(all);
  return found;
}

static int same_network(const uint8_t *one, const uint8_t *other, const uint8_t *mask,
  size_t size) {
  const size_t compared = size == sizeof(struct in6_addr) ? HOME_SIX_BYTES : size;
  for (size_t i = 0; i < compared; i++) if ((one[i] ^ other[i]) & mask[i]) return 0;
  return 1;
}

static int same_bits(const uint8_t *one, const uint8_t *other, int bits) {
  const int whole = bits / 8;
  const int rest = bits % 8;
  if (memcmp(one, other, (size_t)whole)) return 0;
  return !rest || (one[whole] ^ other[whole]) >> (8 - rest) == 0;
}

static const uint8_t *host_of(const struct sockaddr *address) {
  return address->sa_family == AF_INET
    ? (const uint8_t *)&((const struct sockaddr_in *)(const void *)address)->sin_addr
    : (const uint8_t *)&((const struct sockaddr_in6 *)(const void *)address)->sin6_addr;
}

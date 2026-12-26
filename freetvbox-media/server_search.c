#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "address_rules.h"
#include "server_search.h"
#include "web_address.h"

#define SEARCH_GROUP "239.255.255.250"
#define SEARCH_PORT 1900
#define SEARCH_MS 3000
#define SEARCH_AGAIN_MS 800
#define INTERFACE_LIMIT 4
#define ANSWER_BYTES 2048
#define LINK_LOCAL_NETWORK 0xa9fe
#define QUESTION "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\n" \
  "MX: 2\r\nST: urn:schemas-upnp-org:device:MediaServer:1\r\n\r\n"

static const struct address_limits anywhere;

static int open_sockets(struct pollfd *sockets);
static void ask(const struct pollfd *sockets, int count);
static void take_answer(int file, char *found, size_t size);
static int read_location(const char *answer, char *out, size_t size);
static long now_ms(void);

int server_search(char *found, size_t size) {
  struct pollfd sockets[INTERFACE_LIMIT];
  const int count = open_sockets(sockets);
  found[0] = 0;
  const long start = now_ms();
  int asked = 0;
  for (long passed = 0; count && passed < SEARCH_MS; passed = now_ms() - start) {
    if (asked < 2 && passed >= asked * SEARCH_AGAIN_MS) {
      ask(sockets, count);
      asked++;
    }
    if (poll(sockets, (nfds_t)count, SEARCH_AGAIN_MS / 4) <= 0) continue;
    for (int i = 0; i < count; i++) {
      if (sockets[i].revents & POLLIN) take_answer(sockets[i].fd, found, size);
    }
  }
  for (int i = 0; i < count; i++) close(sockets[i].fd);
  return (int)strlen(found);
}

static int open_sockets(struct pollfd *sockets) {
  struct ifaddrs *all;
  if (getifaddrs(&all)) return 0;
  int count = 0;
  for (const struct ifaddrs *at = all; at && count < INTERFACE_LIMIT; at = at->ifa_next) {
    const int usable = at->ifa_addr && at->ifa_addr->sa_family == AF_INET &&
      at->ifa_flags & IFF_UP && at->ifa_flags & IFF_MULTICAST && !(at->ifa_flags & IFF_LOOPBACK);
    if (!usable) continue;
    struct sockaddr_in own;
    memcpy(&own, at->ifa_addr, sizeof own);
    if (ntohl(own.sin_addr.s_addr) >> 16 == LINK_LOCAL_NETWORK) continue;
    own.sin_port = 0;
    const int file = socket(AF_INET, SOCK_DGRAM, 0);
    if (file < 0) continue;
    const int hops = 2;
    setsockopt(file, IPPROTO_IP, IP_MULTICAST_IF, &own.sin_addr, sizeof own.sin_addr);
    setsockopt(file, IPPROTO_IP, IP_MULTICAST_TTL, &hops, sizeof hops);
    if (bind(file, (struct sockaddr *)&own, sizeof own)) close(file);
    else sockets[count++] = (struct pollfd){.fd = file, .events = POLLIN};
  }
  freeifaddrs(all);
  return count;
}

static void ask(const struct pollfd *sockets, int count) {
  struct sockaddr_in group = {.sin_family = AF_INET, .sin_port = htons(SEARCH_PORT)};
  inet_aton(SEARCH_GROUP, &group.sin_addr);
  for (int i = 0; i < count; i++) {
    sendto(sockets[i].fd, QUESTION, strlen(QUESTION), 0, (struct sockaddr *)&group, sizeof group);
  }
}

static void take_answer(int file, char *found, size_t size) {
  char answer[ANSWER_BYTES];
  struct sockaddr_in from;
  socklen_t from_size = sizeof from;
  const ssize_t got = recvfrom(file, answer, sizeof answer - 1, 0, (struct sockaddr *)&from,
    &from_size);
  if (got <= 0 || !address_allowed((struct sockaddr *)&from, from_size, &anywhere)) return;
  answer[got] = 0;
  char location[512];
  char host[64];
  char sender[INET_ADDRSTRLEN];
  inet_ntop(AF_INET, &from.sin_addr, sender, sizeof sender);
  if (read_location(answer, location, sizeof location)) return;
  if (web_address_host(location, host, sizeof host) || strcmp(host, sender)) return;
  char line[sizeof location + 2];
  snprintf(line, sizeof line, "%s\n", location);
  const size_t used = strlen(found);
  if (!strstr(found, line) && used + strlen(line) < size) strcpy(found + used, line);
}

static int read_location(const char *answer, char *out, size_t size) {
  for (const char *line = answer; line; line = strchr(line, '\n')) {
    if (*line == '\n') line++;
    if (strncasecmp(line, "LOCATION:", 9)) continue;
    line += 9 + strspn(line + 9, " \t");
    const size_t length = strcspn(line, " \t\r\n");
    if (!length || length >= size) return -1;
    memcpy(out, line, length);
    out[length] = 0;
    return 0;
  }
  return -1;
}

static long now_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000L + now.tv_nsec / 1000000;
}

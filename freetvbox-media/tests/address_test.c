#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include "address_rules.h"

static int failures;

static int allowed(const char *host, const char *only_host, int public_only) {
  const struct address_limits limits = {only_host, public_only, NULL};
  struct sockaddr_in four = {.sin_family = AF_INET};
  if (inet_pton(AF_INET, host, &four.sin_addr) == 1) {
    return address_allowed((struct sockaddr *)&four, sizeof four, &limits);
  }
  struct sockaddr_in6 six = {.sin6_family = AF_INET6};
  if (inet_pton(AF_INET6, host, &six.sin6_addr) != 1) return -1;
  return address_allowed((struct sockaddr *)&six, sizeof six, &limits);
}

static void expect(const char *host, const char *only_host, int public_only, int wanted) {
  const int got = allowed(host, only_host, public_only);
  if (got == wanted) return;
  printf("FAIL %s with public only %d: wanted %d, got %d\n", host, public_only, wanted, got);
  failures++;
}

int main(int count, char **words) {
  static const char *const always_refused[] = {"127.0.0.1", "127.9.9.9", "0.0.0.0", "0.1.2.3",
    "169.254.1.1", "224.0.0.1", "239.255.255.250", "240.0.0.1", "255.255.255.255", "::", "::1",
    "::127.0.0.1", "::ffff:127.0.0.1", "::ffff:0.0.0.0", "fe80::1", "ff02::1",
    "64:ff9b::7f00:1", "2002:7f00:1::1"};
  static const char *const not_public[] = {"10.0.0.1", "10.255.255.255", "100.64.0.1",
    "100.127.255.255", "172.16.0.1", "172.31.255.255", "192.0.0.1", "192.0.2.1", "192.88.99.1",
    "192.168.0.1", "192.168.255.255", "198.18.0.1", "198.19.255.255", "198.51.100.1",
    "203.0.113.1", "::ffff:10.0.0.1", "::ffff:192.168.1.1", "::ffff:100.64.0.1", "fc00::1",
    "fd7a:115c:a1e0::1", "fec0::1", "2001::1", "2001:db8::1", "3fff::1", "4000::1", "1fff::1"};
  static const char *const public_ones[] = {"1.1.1.1", "9.255.255.255", "11.0.0.0",
    "100.63.255.255", "100.128.0.0", "172.15.255.255", "172.32.0.0", "192.0.1.1", "192.167.1.1",
    "192.169.0.0", "198.17.255.255", "198.20.0.0", "223.255.255.255", "::ffff:1.1.1.1",
    "2606:4700::1", "2a00:1450::1", "2001:200::1"};
  for (size_t i = 0; i < sizeof always_refused / sizeof always_refused[0]; i++) {
    expect(always_refused[i], NULL, 0, 0);
    expect(always_refused[i], NULL, 1, 0);
  }
  for (size_t i = 0; i < sizeof not_public / sizeof not_public[0]; i++) {
    expect(not_public[i], NULL, 1, 0);
  }
  for (size_t i = 0; i < sizeof public_ones / sizeof public_ones[0]; i++) {
    expect(public_ones[i], NULL, 0, 1);
    expect(public_ones[i], NULL, 1, 1);
  }
  expect("192.168.0.7", NULL, 0, 1);
  expect("192.168.0.7", "192.168.0.7", 0, 1);
  expect("192.168.0.8", "192.168.0.7", 0, 0);
  expect("192.168.0.7", "192.168.0.7", 1, 0);
  expect("1.1.1.1", "192.168.0.7", 1, 0);
  const struct address_limits at_home = {NULL, 1, "203.1.2.3"};
  static const char *const own_forms[] = {"203.1.2.3", "203.1.2.4"};
  for (int i = 0; i < 2; i++) {
    struct sockaddr_in four = {.sin_family = AF_INET};
    inet_pton(AF_INET, own_forms[i], &four.sin_addr);
    if (address_allowed((struct sockaddr *)&four, sizeof four, &at_home) == i) continue;
    printf("FAIL the public address of the home: %s\n", own_forms[i]);
    failures++;
  }
  struct sockaddr_in6 mapped = {.sin6_family = AF_INET6};
  inet_pton(AF_INET6, "::ffff:203.1.2.3", &mapped.sin6_addr);
  if (address_allowed((struct sockaddr *)&mapped, sizeof mapped, &at_home)) {
    printf("FAIL the public address of the home, mapped\n");
    failures++;
  }
  for (int i = 1; i < count; i++) {
    const int beside = words[i][0] == '~';
    const char *host = words[i] + beside;
    expect(host, NULL, 0, beside);
    expect(host, NULL, 1, 0);
  }
  struct sockaddr_un_like {
    sa_family_t family;
    char path[8];
  } other = {AF_UNIX, "/x"};
  const struct address_limits none = {NULL, 0, NULL};
  if (address_allowed((struct sockaddr *)&other, sizeof other, &none)) {
    printf("FAIL another address family\n");
    failures++;
  }
  if (!failures) printf("address tests passed\n");
  return failures != 0;
}

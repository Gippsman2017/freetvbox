#include <arpa/inet.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include "box_only.h"

static int failures;

static void test_paths(void);
static void test_peers(void);
static void test_real_connection(void);
static int refused(const char *path, const char *peer, const char *own);
static struct sockaddr_in address(const char *text);
static void expect(int condition, const char *what);

int main(void) {
  test_paths();
  test_peers();
  test_real_connection();
  if (failures) return 1;
  printf("box_only_test: ok\n");
  return 0;
}

static void test_paths(void) {
  static const char *const closed[] = {"/streams HTTP/1.1", "/streams/live?run=1 HTTP/1.1",
    "/streams/check HTTP/1.1", "/streams/logo?id=x HTTP/1.1", "/media/list HTTP/1.1",
    "/tuner-sharing?peer=1 HTTP/1.1", "/recordings/deleted HTTP/1.1", "/tvheadend-login HTTP/1.1",
    "/settings HTTP/1.1", "/favourites HTTP/1.1", "/kids-menu HTTP/1.1",
    "/kids-menu/leave HTTP/1.1", "/agents HTTP/1.1", "/agents/check HTTP/1.1",
    "/agent/state HTTP/1.1", "/agent/play HTTP/1.1", "/agent/screen.bmp HTTP/1.1",
    "/screenshot.bmp HTTP/1.1", "/screenshot.bmp?shared HTTP/1.1",
    "/experiment/player-calls HTTP/1.1", "/experiment/still-there?quiet=20&wait=15 HTTP/1.1",
    "/experiment/led?call=standby&arg=1 HTTP/1.1"};
  for (size_t i = 0; i < sizeof closed / sizeof closed[0]; i++) {
    expect(box_only_path(closed[i]), closed[i]);
  }
  expect(!box_only_path("/status HTTP/1.1") && !box_only_path("/ HTTP/1.1"),
    "the status page stays open");
}

static void test_peers(void) {
  expect(refused("/streams HTTP/1.1", "192.168.1.20", "192.168.1.51"),
    "GET /streams from another computer at home is refused");
  expect(refused("/streams HTTP/1.1", "100.100.1.2", "100.64.0.9"),
    "and from another device on Tailscale");
  expect(refused("/experiment/blit HTTP/1.1", "192.168.1.20", "192.168.1.51"),
    "and a route for our own tests from another computer at home");
  expect(refused("/experiment/still-there?quiet=20&wait=15 HTTP/1.1", "192.168.1.20",
    "192.168.1.51"), "and the short times of the question in a game");
  expect(!refused("/streams HTTP/1.1", "127.0.0.1", "127.0.0.1"), "the web app on the box may");
  expect(!refused("/streams HTTP/1.1", "192.168.1.51", "192.168.1.51"),
    "also by the address of the box");
  expect(!refused("/status HTTP/1.1", "192.168.1.20", "192.168.1.51"), "status is open to all");
  struct sockaddr_in other = address("127.0.0.1");
  other.sin_family = AF_INET6;
  const struct sockaddr_in own = address("127.0.0.1");
  expect(!box_only_peer(&other, &own), "another address family is not the box");
}

static void test_real_connection(void) {
  struct sockaddr_in at = address("127.0.0.1");
  socklen_t size = sizeof at;
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  const int caller = socket(AF_INET, SOCK_STREAM, 0);
  const int ready = !bind(listener, (struct sockaddr *)&at, size) && !listen(listener, 1) &&
    !getsockname(listener, (struct sockaddr *)&at, &size) &&
    !connect(caller, (struct sockaddr *)&at, size);
  const int client = ready ? accept(listener, NULL, NULL) : -1;
  expect(client >= 0 && box_only_client(client), "a connection from the box itself");
  expect(!box_only_client(listener) && !box_only_client(-1), "no connection is not the box");
  close(client);
  close(caller);
  close(listener);
}

static int refused(const char *path, const char *peer, const char *own) {
  const struct sockaddr_in from = address(peer);
  const struct sockaddr_in to = address(own);
  return box_only_path(path) && !box_only_peer(&from, &to);
}

static struct sockaddr_in address(const char *text) {
  struct sockaddr_in made = {.sin_family = AF_INET};
  inet_pton(AF_INET, text, &made.sin_addr);
  return made;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "box_only_test: %s\n", what);
  failures++;
}

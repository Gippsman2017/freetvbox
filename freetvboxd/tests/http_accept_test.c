#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "http_accept.h"

#define WAIT_LIMIT_MS 3000

static int failures;
static pthread_mutex_t accepted_lock = PTHREAD_MUTEX_INITIALIZER;
static int accepted;

static void test_pauses(void);
static void test_gives_up(void);
static void test_closed_listener_stops_the_loop(void);
static void test_accept_continues_after_running_out_of_files(void);
static void test_header_deadline_spans_every_read(void);
static void test_whole_header_reads(void);
static int open_local_listener(int *port);
static int connect_to(int socket_fd, int port);
static void *run_accept_loop(void *argument);
static void count_client(int client);
static int accepted_count(void);
static int wait_for_accepted(int count);
static void *send_slowly(void *argument);
static long long elapsed_ms(void);
static void pause_ms(int ms);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_pauses();
  test_gives_up();
  test_closed_listener_stops_the_loop();
  test_header_deadline_spans_every_read();
  test_whole_header_reads();
  test_accept_continues_after_running_out_of_files();
  if (failures) {
    printf("http_accept_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("http_accept_test: all passed\n");
  return 0;
}

static void test_pauses(void) {
  const char *test = "pauses";
  expect(http_accept_pause_ms(EINTR) == 0, test, "EINTR retries at once");
  expect(http_accept_pause_ms(ECONNABORTED) == 0, test, "ECONNABORTED retries at once");
  expect(http_accept_pause_ms(EPROTO) == 0, test, "EPROTO retries at once");
  expect(http_accept_pause_ms(EPERM) == 0, test, "EPERM retries at once");
  expect(http_accept_pause_ms(EMFILE) == HTTP_ACCEPT_SHORT_PAUSE_MS, test, "EMFILE backs off");
  expect(http_accept_pause_ms(ENFILE) == HTTP_ACCEPT_SHORT_PAUSE_MS, test, "ENFILE backs off");
  expect(http_accept_pause_ms(ENOBUFS) == HTTP_ACCEPT_SHORT_PAUSE_MS, test, "ENOBUFS backs off");
  expect(http_accept_pause_ms(ENOMEM) == HTTP_ACCEPT_SHORT_PAUSE_MS, test, "ENOMEM backs off");
  expect(http_accept_pause_ms(ENETUNREACH) == HTTP_ACCEPT_NETWORK_PAUSE_MS, test,
    "a pending network error retries after a short pause");
  expect(http_accept_pause_ms(EBADF) == HTTP_ACCEPT_LONG_PAUSE_MS, test,
    "an unknown error backs off longer");
}

static void test_gives_up(void) {
  const char *test = "gives up";
  expect(!http_accept_gives_up(EMFILE, HTTP_ACCEPT_UNLISTED_LIMIT * 2), test,
    "a listed error never stops the loop");
  expect(!http_accept_gives_up(EIO, HTTP_ACCEPT_UNLISTED_LIMIT - 1), test,
    "an unlisted error retries below the limit");
  expect(http_accept_gives_up(EIO, HTTP_ACCEPT_UNLISTED_LIMIT), test,
    "an unlisted error stops at the limit");
  expect(http_accept_gives_up(EBADF, 1), test, "a closed listener stops at once");
  expect(http_accept_gives_up(ENOTSOCK, 1), test, "a non-socket listener stops at once");
  expect(http_accept_gives_up(EINVAL, 1), test, "a listener that is not listening stops at once");
  const int pending[] = {EOPNOTSUPP, ENETDOWN, ENOPROTOOPT, EHOSTDOWN, EHOSTUNREACH, ENETUNREACH};
  for (size_t i = 0; i < sizeof pending / sizeof pending[0]; i++) {
    expect(!http_accept_gives_up(pending[i], HTTP_ACCEPT_UNLISTED_LIMIT * 2), test,
      "a pending network error never stops the loop");
  }
}

static void test_closed_listener_stops_the_loop(void) {
  const char *test = "closed listener";
  int port = 0;
  const int listener = open_local_listener(&port);
  if (listener < 0) {
    expect(0, test, "opens a listener");
    return;
  }
  close(listener);
  const long long started = elapsed_ms();
  const int error = http_accept_loop(listener, count_client);
  expect(error == EBADF, test, "returns EBADF");
  expect(elapsed_ms() - started < HTTP_ACCEPT_LONG_PAUSE_MS, test, "returns without a pause");
  expect(accepted_count() == 0, test, "starts no client");
}

static void test_accept_continues_after_running_out_of_files(void) {
  const char *test = "accept after EMFILE";
  int port = 0;
  const int listener = open_local_listener(&port);
  const int first = socket(AF_INET, SOCK_STREAM, 0);
  const int second = socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0 || first < 0 || second < 0) {
    expect(0, test, "opens sockets");
    return;
  }
  struct rlimit saved;
  getrlimit(RLIMIT_NOFILE, &saved);
  const int lowest_free = dup(0);
  close(lowest_free);
  struct rlimit tight = {(rlim_t)lowest_free, saved.rlim_max};
  expect(setrlimit(RLIMIT_NOFILE, &tight) == 0, test, "lowers the file limit");
  pthread_t thread;
  pthread_create(&thread, NULL, run_accept_loop, (void *)(intptr_t)listener);
  pthread_detach(thread);
  expect(connect_to(first, port) == 0, test, "connects while out of files");
  pause_ms(4 * HTTP_ACCEPT_SHORT_PAUSE_MS);
  expect(accepted_count() == 0, test, "accept fails while out of files");
  expect(setrlimit(RLIMIT_NOFILE, &saved) == 0, test, "restores the file limit");
  expect(connect_to(second, port) == 0, test, "connects again");
  expect(wait_for_accepted(1), test, "the loop keeps serving once files free up");
  close(first);
  close(second);
}

static void test_header_deadline_spans_every_read(void) {
  const char *test = "header deadline";
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) {
    expect(0, test, "opens a socket pair");
    return;
  }
  pthread_t thread;
  pthread_create(&thread, NULL, send_slowly, (void *)(intptr_t)pair[1]);
  char buffer[256];
  const long long started = elapsed_ms();
  const int result = http_read_headers(pair[0], buffer, sizeof buffer, 600);
  const long long took = elapsed_ms() - started;
  expect(result != 0, test, "a header that never ends fails");
  expect(took >= 500 && took < 1500, test, "fails at the deadline, not per read");
  pthread_join(thread, NULL);
  close(pair[0]);
  close(pair[1]);
}

static void test_whole_header_reads(void) {
  const char *test = "whole header";
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) {
    expect(0, test, "opens a socket pair");
    return;
  }
  const char request[] = "GET /status HTTP/1.1\r\nHost: box\r\n\r\n";
  expect(write(pair[1], request, strlen(request)) == (ssize_t)strlen(request), test, "writes");
  char buffer[256];
  expect(http_read_headers(pair[0], buffer, sizeof buffer, 1000) == 0, test, "reads");
  expect(!strcmp(buffer, request), test, "keeps the text");
  close(pair[0]);
  close(pair[1]);
}

static int open_local_listener(int *port) {
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0) return -1;
  struct sockaddr_in address;
  memset(&address, 0, sizeof address);
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t size = sizeof address;
  if (bind(listener, (struct sockaddr *)&address, sizeof address) || listen(listener, 4) ||
    getsockname(listener, (struct sockaddr *)&address, &size)) {
    close(listener);
    return -1;
  }
  *port = ntohs(address.sin_port);
  return listener;
}

static int connect_to(int socket_fd, int port) {
  struct sockaddr_in address;
  memset(&address, 0, sizeof address);
  address.sin_family = AF_INET;
  address.sin_port = htons((unsigned short)port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return connect(socket_fd, (struct sockaddr *)&address, sizeof address);
}

static void *run_accept_loop(void *argument) {
  http_accept_loop((int)(intptr_t)argument, count_client);
  return NULL;
}

static void count_client(int client) {
  close(client);
  pthread_mutex_lock(&accepted_lock);
  accepted++;
  pthread_mutex_unlock(&accepted_lock);
}

static int accepted_count(void) {
  pthread_mutex_lock(&accepted_lock);
  const int count = accepted;
  pthread_mutex_unlock(&accepted_lock);
  return count;
}

static int wait_for_accepted(int count) {
  for (int waited = 0; waited < WAIT_LIMIT_MS; waited += 20) {
    if (accepted_count() >= count) return 1;
    pause_ms(20);
  }
  return 0;
}

static void *send_slowly(void *argument) {
  const int writer = (int)(intptr_t)argument;
  const char text[] = "GET /status HTTP/1.1\r\nX: ";
  for (size_t i = 0; i < strlen(text) && i < 12; i++) {
    if (write(writer, &text[i], 1) != 1) break;
    pause_ms(100);
  }
  return NULL;
}

static long long elapsed_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void pause_ms(int ms) {
  struct timespec wait = {ms / 1000, (ms % 1000) * 1000000L};
  nanosleep(&wait, NULL);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

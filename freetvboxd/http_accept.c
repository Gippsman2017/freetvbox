#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include "http_accept.h"
#include "monotonic.h"

#define ERROR_KINDS 8

struct error_kind {
  int error;
  unsigned repeats;
  int64_t logged_ms;
};

static int listed(int error);
static int pending_network_error(int error);
static int listener_broken(int error);
static void note_error(struct error_kind *kinds, int error);
static void note_stop(int error, int unlisted_in_a_row);
static struct error_kind *kind_of(struct error_kind *kinds, int error);
static void set_receive_timeout(int client, int64_t ms);
static void pause_for(int ms);

int http_accept_loop(int listener, http_accept_start start) {
  struct error_kind kinds[ERROR_KINDS];
  memset(kinds, 0, sizeof kinds);
  int unlisted_in_a_row = 0;
  for (;;) {
    const int client = accept(listener, NULL, NULL);
    if (client >= 0) {
      unlisted_in_a_row = 0;
      start(client);
      continue;
    }
    const int error = errno;
    if (error == EINTR) continue;
    unlisted_in_a_row = listed(error) ? 0 : unlisted_in_a_row + 1;
    if (http_accept_gives_up(error, unlisted_in_a_row)) {
      note_stop(error, unlisted_in_a_row);
      return error;
    }
    note_error(kinds, error);
    pause_for(http_accept_pause_ms(error));
  }
}

int http_accept_gives_up(int error, int unlisted_in_a_row) {
  if (listed(error)) return 0;
  return listener_broken(error) || unlisted_in_a_row >= HTTP_ACCEPT_UNLISTED_LIMIT;
}

int http_accept_pause_ms(int error) {
  if (pending_network_error(error)) return HTTP_ACCEPT_NETWORK_PAUSE_MS;
  switch (error) {
    case EINTR:
    case ECONNABORTED:
    case EPROTO:
    case EPERM:
      return 0;
    case EMFILE:
    case ENFILE:
    case ENOBUFS:
    case ENOMEM:
      return HTTP_ACCEPT_SHORT_PAUSE_MS;
    default:
      return HTTP_ACCEPT_LONG_PAUSE_MS;
  }
}

int http_read_headers(int client, char *buffer, size_t limit, int deadline_ms) {
  const int64_t deadline = monotonic_ms() + deadline_ms;
  size_t used = 0;
  int result = -1;
  while (used + 1 < limit) {
    const int64_t left = deadline - monotonic_ms();
    if (left <= 0) break;
    set_receive_timeout(client, left);
    const ssize_t got = recv(client, buffer + used, limit - 1 - used, 0);
    if (got <= 0) break;
    used += (size_t)got;
    buffer[used] = 0;
    if (strstr(buffer, "\r\n\r\n")) {
      result = 0;
      break;
    }
  }
  set_receive_timeout(client, deadline_ms);
  return result;
}

static int listed(int error) {
  if (pending_network_error(error)) return 1;
  switch (error) {
    case EINTR:
    case ECONNABORTED:
    case EPROTO:
    case EPERM:
    case EMFILE:
    case ENFILE:
    case ENOBUFS:
    case ENOMEM:
      return 1;
    default:
      return 0;
  }
}

static int pending_network_error(int error) {
  switch (error) {
    case EOPNOTSUPP:
    case ENETDOWN:
    case ENOPROTOOPT:
    case EHOSTDOWN:
    case EHOSTUNREACH:
    case ENETUNREACH:
#ifdef ENONET
    case ENONET:
#endif
      return 1;
    default:
      return 0;
  }
}

static int listener_broken(int error) {
  return error == EBADF || error == ENOTSOCK || error == EINVAL;
}

static void note_error(struct error_kind *kinds, int error) {
  struct error_kind *kind = kind_of(kinds, error);
  const int64_t now = monotonic_ms();
  const int first = kind->error != error;
  if (first) *kind = (struct error_kind){error, 0, 0};
  if (!first && now - kind->logged_ms < HTTP_ACCEPT_LOG_INTERVAL_MS) {
    kind->repeats++;
    return;
  }
  printf("FREETVBOXD HTTP ACCEPT_ERROR errno=%d (%s) repeats=%u pause_ms=%d\n", error,
    strerror(error), kind->repeats, http_accept_pause_ms(error));
  fflush(stdout);
  kind->repeats = 0;
  kind->logged_ms = now;
}

static void note_stop(int error, int unlisted_in_a_row) {
  printf("FREETVBOXD HTTP ACCEPT_STOPPED errno=%d (%s) unlisted_in_a_row=%d\n", error,
    strerror(error), unlisted_in_a_row);
  fflush(stdout);
}

static struct error_kind *kind_of(struct error_kind *kinds, int error) {
  struct error_kind *oldest = &kinds[0];
  for (int i = 0; i < ERROR_KINDS; i++) {
    if (kinds[i].error == error) return &kinds[i];
    if (kinds[i].logged_ms < oldest->logged_ms) oldest = &kinds[i];
  }
  return oldest;
}

static void set_receive_timeout(int client, int64_t ms) {
  struct timeval timeout = {(time_t)(ms / 1000), (suseconds_t)(ms % 1000) * 1000};
  setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
}

static void pause_for(int ms) {
  if (ms <= 0) return;
  struct timespec wait = {ms / 1000, (ms % 1000) * 1000000L};
  nanosleep(&wait, NULL);
}

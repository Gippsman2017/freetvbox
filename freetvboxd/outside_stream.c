#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include "outside_stream.h"

#define HOLD_REPLY "HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\n"
#define CHANNEL_QUERY "channel="
#define APP_QUERY "&app=1"
#define CHANNEL_LIMIT 128
#define MESSAGE_LIMIT 160

static pthread_mutex_t outside_lock = PTHREAD_MUTEX_INITIALIZER;
static int held = -1;
static char held_channel[CHANNEL_LIMIT];
static int held_by_app;
static int evicted_from_app;
static char pending_message[MESSAGE_LIMIT];

static void wait_for_close(int client);
static void forget_hold(int client);
static int hex_value(char digit);

void outside_stream_hold(int client, const char *path) {
  char channel[CHANNEL_LIMIT];
  outside_stream_channel_of(path, channel, sizeof channel);
  pthread_mutex_lock(&outside_lock);
  if (held >= 0) shutdown(held, SHUT_RDWR);
  held = client;
  snprintf(held_channel, sizeof held_channel, "%s", channel);
  held_by_app = strstr(path, APP_QUERY) != NULL;
  pthread_mutex_unlock(&outside_lock);
  printf("FREETVBOXD OUTSIDE_STREAM START CHANNEL=%s\n", channel);
  if (send(client, HOLD_REPLY, strlen(HOLD_REPLY), MSG_NOSIGNAL) > 0) wait_for_close(client);
  forget_hold(client);
  printf("FREETVBOXD OUTSIDE_STREAM END CHANNEL=%s\n", channel);
}

int outside_stream_active(void) {
  pthread_mutex_lock(&outside_lock);
  const int active = held >= 0;
  pthread_mutex_unlock(&outside_lock);
  return active;
}

int outside_stream_evict(enum outside_stream_reason reason) {
  pthread_mutex_lock(&outside_lock);
  const int evicted = held >= 0;
  if (evicted) {
    evicted_from_app = held_by_app;
    shutdown(held, SHUT_RDWR);
    printf("FREETVBOXD OUTSIDE_STREAM EVICT CHANNEL=%s FOR=%s\n", held_channel,
      reason == OUTSIDE_STREAM_FOR_TV ? "TV" : "RECORDING");
  }
  pthread_mutex_unlock(&outside_lock);
  return evicted;
}

void outside_stream_note(enum outside_stream_reason reason) {
  pthread_mutex_lock(&outside_lock);
  snprintf(pending_message, sizeof pending_message, "Live TV %s stopped %s",
    evicted_from_app ? "in Plex or Jellyfin" : "on the other screen",
    reason == OUTSIDE_STREAM_FOR_TV ? "so this channel can play" : "for a recording");
  pthread_mutex_unlock(&outside_lock);
}

int outside_stream_channel(char *out, size_t size) {
  pthread_mutex_lock(&outside_lock);
  snprintf(out, size, "%s", held >= 0 ? held_channel : "");
  const int in_app = held >= 0 && held_by_app;
  pthread_mutex_unlock(&outside_lock);
  return in_app;
}

int outside_stream_take_message(char *out, size_t size) {
  pthread_mutex_lock(&outside_lock);
  const int waiting = pending_message[0] != 0;
  if (waiting) snprintf(out, size, "%s", pending_message);
  pending_message[0] = 0;
  pthread_mutex_unlock(&outside_lock);
  return waiting;
}

void outside_stream_channel_of(const char *path, char *out, size_t size) {
  size_t used = 0;
  const char *query = strchr(path, '?');
  const char *at = query ? strstr(query, CHANNEL_QUERY) : NULL;
  at = at ? at + strlen(CHANNEL_QUERY) : "";
  while (*at && *at != '&' && *at != ' ' && used + 1 < size) {
    const int encoded = at[0] == '%' && hex_value(at[1]) >= 0 && hex_value(at[2]) >= 0;
    const char next = encoded ? (char)(hex_value(at[1]) * 16 + hex_value(at[2])) : *at;
    at += encoded ? 3 : 1;
    const int printable = (unsigned char)next >= 0x20 && next != 0x7f;
    if (printable) out[used++] = next == '+' && !encoded ? ' ' : next;
  }
  out[used] = 0;
}

static void wait_for_close(int client) {
  char ignored[64];
  for (;;) {
    const ssize_t got = recv(client, ignored, sizeof ignored, 0);
    if (got > 0) continue;
    if (got < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    return;
  }
}

static void forget_hold(int client) {
  pthread_mutex_lock(&outside_lock);
  if (held == client) {
    held = -1;
    held_channel[0] = 0;
  }
  pthread_mutex_unlock(&outside_lock);
}

static int hex_value(char digit) {
  if (isdigit((unsigned char)digit)) return digit - '0';
  if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
  if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
  return -1;
}

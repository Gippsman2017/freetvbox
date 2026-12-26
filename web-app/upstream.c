#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "http.h"
#include "upstream.h"

#define RESPONSE_LIMIT (8 * 1024 * 1024)
#define FIRST_CAPACITY 65536
#define RELAY_CHUNK 65536
#define AGENT_ID_HEX 16
#define AGENT_HEADER "X-Freetvbox-Agent"

static int connect_local(const struct upstream *target);
static int send_request(int fd, const char *agent_id, const char *method, const char *path,
  const char *type, const char *body);
static int read_response(int fd, struct upstream_response *response);
static int split_response(struct upstream_response *response);

int upstream_get(const struct upstream *target, const char *path,
  struct upstream_response *response) {
  return upstream_post_form(target, path, NULL, response);
}

int upstream_post_form(const struct upstream *target, const char *path, const char *form,
  struct upstream_response *response) {
  return upstream_send(target, form ? "POST" : "GET", path,
    form ? "application/x-www-form-urlencoded" : NULL, form, response);
}

int upstream_send(const struct upstream *target, const char *method, const char *path,
  const char *type, const char *body, struct upstream_response *response) {
  return upstream_send_as(target, NULL, method, path, type, body, response);
}

int upstream_send_as(const struct upstream *target, const char *agent_id, const char *method,
  const char *path, const char *type, const char *body, struct upstream_response *response) {
  memset(response, 0, sizeof *response);
  const int fd = connect_local(target);
  if (fd < 0) return -1;
  const int failed = send_request(fd, agent_id, method, path, type, body) ||
    read_response(fd, response);
  close(fd);
  if (failed || split_response(response)) {
    upstream_response_free(response);
    return -1;
  }
  return 0;
}

int upstream_agent_id_fits(const char *text) {
  return strlen(text) == AGENT_ID_HEX && strspn(text, "0123456789abcdef") == AGENT_ID_HEX;
}

int upstream_open_stream(const struct upstream *target, const char *path, int timeout_seconds) {
  const struct upstream patient = {target->port, timeout_seconds};
  const int fd = connect_local(&patient);
  if (fd < 0) return -1;
  if (send_request(fd, NULL, "GET", path, NULL, NULL)) {
    close(fd);
    return -1;
  }
  return fd;
}

int upstream_relay(const struct upstream *target, const char *path, int client) {
  const int fd = connect_local(target);
  if (fd < 0) return -1;
  if (send_request(fd, NULL, "GET", path, NULL, NULL)) {
    close(fd);
    return -1;
  }
  char *chunk = malloc(RELAY_CHUNK);
  size_t relayed = 0;
  while (chunk) {
    const ssize_t got = recv(fd, chunk, RELAY_CHUNK, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    if (http_send_all(client, chunk, (size_t)got)) break;
    relayed += (size_t)got;
  }
  free(chunk);
  close(fd);
  return relayed ? 0 : -1;
}

void upstream_response_free(struct upstream_response *response) {
  free(response->body);
  response->body = NULL;
  response->size = 0;
}

static int connect_local(const struct upstream *target) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  struct timeval timeout = {target->timeout_seconds, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
  struct sockaddr_in address;
  memset(&address, 0, sizeof address);
  address.sin_family = AF_INET;
  address.sin_port = htons((unsigned short)target->port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(fd, (struct sockaddr *)&address, sizeof address)) {
    close(fd);
    return -1;
  }
  return fd;
}

static int send_request(int fd, const char *agent_id, const char *method, const char *path,
  const char *type, const char *body) {
  char agent[sizeof AGENT_HEADER + AGENT_ID_HEX + 8] = "";
  if (agent_id && !upstream_agent_id_fits(agent_id)) return -1;
  if (agent_id) snprintf(agent, sizeof agent, AGENT_HEADER ": %s\r\n", agent_id);
  char header[4096];
  const size_t body_size = body ? strlen(body) : 0;
  const int length = body
    ? snprintf(header, sizeof header,
      "%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nConnection: close\r\n%s"
      "Content-Type: %s\r\nContent-Length: %zu\r\n\r\n", method, path, agent, type, body_size)
    : snprintf(header, sizeof header,
      "%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nConnection: close\r\n%s\r\n", method, path, agent);
  if (length <= 0 || (size_t)length >= sizeof header) return -1;
  if (http_send_all(fd, header, (size_t)length)) return -1;
  return body ? http_send_all(fd, body, body_size) : 0;
}

static int read_response(int fd, struct upstream_response *response) {
  size_t capacity = FIRST_CAPACITY;
  size_t used = 0;
  char *data = malloc(capacity + 1);
  for (;;) {
    if (!data) return -1;
    if (used == capacity) {
      if (capacity >= RESPONSE_LIMIT) break;
      capacity *= 2;
      char *grown = realloc(data, capacity + 1);
      if (!grown) {
        free(data);
        return -1;
      }
      data = grown;
    }
    const ssize_t got = recv(fd, data + used, capacity - used, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    used += (size_t)got;
  }
  data[used] = 0;
  response->body = data;
  response->size = used;
  return 0;
}

static int split_response(struct upstream_response *response) {
  char *data = response->body;
  if (response->size < 12 || strncmp(data, "HTTP/1.", 7)) return -1;
  response->status = atoi(data + 9);
  char *body = strstr(data, "\r\n\r\n");
  if (!body) return -1;
  body += 4;
  const size_t body_size = response->size - (size_t)(body - data);
  memmove(data, body, body_size + 1);
  response->size = body_size;
  return 0;
}

#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include "http.h"

#define COOKIE_NAME "ftb_token="
#define APP_HEADER "x-freetvbox:"

static int read_until_headers_end(int client, char *buffer, size_t limit, size_t *used);
static int parse_request_line(const char *text, struct http_request *request);
static void parse_headers(const char *text, struct http_request *request, long *content_length);
static void copy_token(const char *start, char *out, size_t size);
static void read_cookie_token(const char *value, char *out, size_t size);
static int header_is(const char *line, const char *name);
static void copy_header(const char *line, const char *name, const char *value,
  struct http_header *out);
static void copy_host(const char *value, char *out, size_t size);
static int streamed_upload(const struct http_request *request);
static int send_header_and_body(int client, const char *header, size_t header_size,
  const void *body, size_t body_size);
static int accepts_gzip(const char *value);

int http_read_request(int client, struct http_request *request) {
  memset(request, 0, sizeof *request);
  char buffer[HTTP_HEADER_LIMIT + HTTP_BODY_LIMIT + 1];
  size_t used = 0;
  const int read_status = read_until_headers_end(client, buffer, HTTP_HEADER_LIMIT, &used);
  if (read_status) return read_status;
  char *headers_end = strstr(buffer, "\r\n\r\n");
  *headers_end = 0;
  if (parse_request_line(buffer, request)) return 400;
  long content_length = 0;
  parse_headers(strstr(buffer, "\r\n") ? strstr(buffer, "\r\n") + 2 : "", request,
    &content_length);
  if (content_length < 0) return 400;
  char *body = headers_end + 4;
  size_t have = used - (size_t)(body - buffer);
  request->content_length = content_length;
  if (streamed_upload(request)) {
    if (have > (size_t)content_length) have = (size_t)content_length;
    memcpy(request->body, body, have);
    request->body_size = have;
    request->body_streamed = 1;
    return 0;
  }
  if (content_length > HTTP_BODY_LIMIT) return 413;
  if (have > (size_t)content_length) have = (size_t)content_length;
  memcpy(request->body, body, have);
  while (have < (size_t)content_length) {
    const ssize_t got = recv(client, request->body + have, (size_t)content_length - have, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return -1;
    have += (size_t)got;
  }
  request->body[have] = 0;
  request->body_size = have;
  return 0;
}

int http_send_all(int client, const void *data, size_t size) {
  const unsigned char *at = data;
  while (size) {
    const ssize_t sent = send(client, at, size, 0);
    if (sent < 0 && errno == EINTR) continue;
    if (sent <= 0) return -1;
    at += sent;
    size -= (size_t)sent;
  }
  return 0;
}

void http_reply(int client, int status, const char *type, const char *extra_headers,
  const void *body, size_t size) {
  char header[1024];
  const int length = snprintf(header, sizeof header,
    "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
    "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n%s"
    "Connection: close\r\n\r\n", status, http_reason(status), type, size,
    extra_headers ? extra_headers : "");
  if (length <= 0 || (size_t)length >= sizeof header) return;
  send_header_and_body(client, header, (size_t)length, body, size);
}

void http_reply_empty(int client, int status, const char *extra_headers) {
  char header[1024];
  const int length = snprintf(header, sizeof header,
    "HTTP/1.1 %d %s\r\nContent-Length: 0\r\nCache-Control: no-store\r\n"
    "X-Content-Type-Options: nosniff\r\n%sConnection: close\r\n\r\n", status,
    http_reason(status), extra_headers ? extra_headers : "");
  if (length <= 0 || (size_t)length >= sizeof header) return;
  http_send_all(client, header, (size_t)length);
}

void http_reply_not_modified(int client, const char *extra_headers) {
  char header[1024];
  const int length = snprintf(header, sizeof header,
    "HTTP/1.1 304 Not Modified\r\n%sConnection: close\r\n\r\n",
    extra_headers ? extra_headers : "");
  if (length <= 0 || (size_t)length >= sizeof header) return;
  http_send_all(client, header, (size_t)length);
}

void http_reply_json(int client, int status, const char *json) {
  http_reply_json_with(client, status, NULL, json);
}

void http_reply_json_with(int client, int status, const char *extra_headers, const char *json) {
  char headers[640];
  snprintf(headers, sizeof headers, "Cache-Control: no-store\r\n%s",
    extra_headers ? extra_headers : "");
  http_reply(client, status, "application/json; charset=utf-8", headers, json, strlen(json));
}

void http_reply_error(int client, int status, const char *message) {
  char json[256];
  snprintf(json, sizeof json, "{\"error\":\"%s\"}\n", message);
  http_reply_json(client, status, json);
}

const char *http_reason(int status) {
  switch (status) {
    case 200: return "OK";
    case 202: return "Accepted";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 206: return "Partial Content";
    case 304: return "Not Modified";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 422: return "Unprocessable Content";
    case 410: return "Gone";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 415: return "Unsupported Media Type";
    case 416: return "Range Not Satisfiable";
    case 429: return "Too Many Requests";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    default: return "Error";
  }
}

void http_percent_encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 < size; at++) {
    if (isalnum(*at) || strchr("-._~", *at)) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*at >> 4];
    out[used++] = hex[*at & 15];
  }
  out[used] = 0;
}

static int read_until_headers_end(int client, char *buffer, size_t limit, size_t *used) {
  for (;;) {
    if (*used >= limit) return 413;
    const ssize_t got = recv(client, buffer + *used, limit + HTTP_BODY_LIMIT - *used, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return -1;
    *used += (size_t)got;
    buffer[*used] = 0;
    const char *end = memmem(buffer, *used, "\r\n\r\n", 4);
    const size_t header_bytes = end ? (size_t)(end - buffer) : *used;
    if (memchr(buffer, 0, header_bytes)) return 400;
    if (end) return 0;
  }
}

static int parse_request_line(const char *text, struct http_request *request) {
  char target[512];
  if (sscanf(text, "%7[A-Z] %511s HTTP/1.", request->method, target) != 2) return 1;
  if (target[0] != '/') return 1;
  char *question = strchr(target, '?');
  if (question) {
    *question = 0;
    snprintf(request->query, sizeof request->query, "%s", question + 1);
  }
  if (strlen(target) >= sizeof request->path) return 1;
  snprintf(request->path, sizeof request->path, "%s", target);
  return 0;
}

static void parse_headers(const char *text, struct http_request *request, long *content_length) {
  const char *line = text;
  while (*line) {
    const char *end = strstr(line, "\r\n");
    const size_t length = end ? (size_t)(end - line) : strlen(line);
    char header[HTTP_HEADER_LIMIT];
    snprintf(header, sizeof header, "%.*s", (int)length, line);
    const char *colon = strchr(header, ':');
    const char *value = colon ? colon + 1 : "";
    while (*value == ' ' || *value == '\t') value++;
    if (header_is(header, "content-length:")) {
      char *rest = NULL;
      *content_length = strtol(value, &rest, 10);
      if (rest == value || *rest) *content_length = -1;
    }
    if (header_is(header, "authorization:") && !strncasecmp(value, "Bearer ", 7)) {
      copy_token(value + 7, request->bearer_token, sizeof request->bearer_token);
    }
    if (header_is(header, "cookie:")) {
      read_cookie_token(value, request->cookie_token, sizeof request->cookie_token);
    }
    if (header_is(header, APP_HEADER)) request->has_app_header = 1;
    if (header_is(header, "host:")) copy_host(value, request->host, sizeof request->host);
    if (header_is(header, "range:")) snprintf(request->range, sizeof request->range, "%s", value);
    if (header_is(header, "if-none-match:")) {
      snprintf(request->if_none_match, sizeof request->if_none_match, "%s", value);
    }
    if (header_is(header, "transfer-encoding:")) request->chunked = 1;
    copy_header(header, "authorization:", value, &request->authorization);
    copy_header(header, "origin:", value, &request->origin);
    copy_header(header, "content-type:", value, &request->content_type);
    copy_header(header, "x-freetvbox-visit:", value, &request->visit);
    copy_header(header, "mcp-protocol-version:", value, &request->mcp_version);
    copy_header(header, "mcp-method:", value, &request->mcp_method);
    copy_header(header, "mcp-name:", value, &request->mcp_name);
    if (header_is(header, "accept-encoding:")) request->accepts_gzip = accepts_gzip(value);
    if (header_is(header, "if-range:")) {
      snprintf(request->if_range, sizeof request->if_range, "%s", value);
    }
    if (!end) break;
    line = end + 2;
  }
}

static int header_is(const char *line, const char *name) {
  return !strncasecmp(line, name, strlen(name));
}

static void copy_header(const char *line, const char *name, const char *value,
  struct http_header *out) {
  if (!header_is(line, name)) return;
  size_t length = strlen(value);
  while (length && (value[length - 1] == ' ' || value[length - 1] == '\t')) length--;
  out->present = 1;
  if (length >= sizeof out->text) length = 0;
  memcpy(out->text, value, length);
  out->text[length] = 0;
}

static void copy_host(const char *value, char *out, size_t size) {
  const size_t length = strspn(value,
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:[]");
  if (length >= size || value[length]) return;
  memcpy(out, value, length);
  out[length] = 0;
}

static void copy_token(const char *start, char *out, size_t size) {
  size_t length = strspn(start, "0123456789abcdef");
  if (length >= size) length = 0;
  memcpy(out, start, length);
  out[length] = 0;
}

static void read_cookie_token(const char *value, char *out, size_t size) {
  const char *at = value;
  while ((at = strstr(at, COOKIE_NAME))) {
    if (at == value || at[-1] == ' ' || at[-1] == ';') {
      copy_token(at + strlen(COOKIE_NAME), out, size);
      return;
    }
    at += strlen(COOKIE_NAME);
  }
}

static int streamed_upload(const struct http_request *request) {
  if (!strcmp(request->path, HTTP_MCP_PATH)) return 1;
  if (!strcmp(request->method, "POST") && !strcmp(request->path, HTTP_BACKUP_RESTORE_PATH)) {
    return 1;
  }
  if (!strcmp(request->method, "POST") && !strcmp(request->path, HTTP_STREAM_LOGO_PATH)) return 1;
  const size_t prefix = strlen(HTTP_STREAMED_PREFIX);
  return !strcmp(request->method, "PUT") && !strncmp(request->path, HTTP_STREAMED_PREFIX, prefix);
}

static int send_header_and_body(int client, const char *header, size_t header_size,
  const void *body, size_t body_size) {
  struct iovec parts[2] = {{(void *)header, header_size}, {(void *)body, body_size}};
  struct iovec *at = parts;
  int count = body_size ? 2 : 1;
  while (count) {
    const ssize_t sent = writev(client, at, count);
    if (sent < 0 && errno == EINTR) continue;
    if (sent <= 0) return -1;
    size_t left = (size_t)sent;
    while (count && left >= at->iov_len) {
      left -= at->iov_len;
      at++;
      count--;
    }
    if (count) {
      at->iov_base = (char *)at->iov_base + left;
      at->iov_len -= left;
    }
  }
  return 0;
}

static int accepts_gzip(const char *value) {
  const char *at = strcasestr(value, "gzip");
  if (!at) return 0;
  const char *weight = strstr(at, "q=");
  const char *next = strchr(at, ',');
  if (!weight || (next && weight > next)) return 1;
  return strtod(weight + 2, NULL) > 0;
}

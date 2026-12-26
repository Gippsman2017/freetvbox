#ifndef FREETVBOX_WEB_HTTP_H
#define FREETVBOX_WEB_HTTP_H

#include <stddef.h>

#define HTTP_HEADER_LIMIT 8192
#define HTTP_BODY_LIMIT 8192
#define HTTP_TOKEN_LIMIT 96
#define HTTP_HEADER_TEXT 256

struct http_header {
  int present;
  char text[HTTP_HEADER_TEXT];
};

struct http_request {
  char method[8];
  char path[256];
  char query[256];
  char bearer_token[HTTP_TOKEN_LIMIT];
  char cookie_token[HTTP_TOKEN_LIMIT];
  char host[128];
  char range[64];
  char if_range[96];
  char if_none_match[128];
  int accepts_gzip;
  int has_app_header;
  int chunked;
  struct http_header authorization;
  struct http_header origin;
  struct http_header content_type;
  struct http_header visit;
  struct http_header mcp_version;
  struct http_header mcp_method;
  struct http_header mcp_name;
  char body[HTTP_HEADER_LIMIT + HTTP_BODY_LIMIT + 1];
  size_t body_size;
  long content_length;
  int body_streamed;
};

#define HTTP_STREAMED_PREFIX "/api/v1/games/files/"
#define HTTP_BACKUP_RESTORE_PATH "/api/v1/backup/restore"
#define HTTP_MCP_PATH "/mcp"
#define HTTP_STREAM_LOGO_PATH "/api/v1/streams/logo"

int http_read_request(int client, struct http_request *request);
int http_send_all(int client, const void *data, size_t size);
void http_reply(int client, int status, const char *type, const char *extra_headers,
  const void *body, size_t size);
void http_reply_empty(int client, int status, const char *extra_headers);
void http_reply_not_modified(int client, const char *extra_headers);
void http_reply_json(int client, int status, const char *json);
void http_reply_json_with(int client, int status, const char *extra_headers, const char *json);
void http_reply_error(int client, int status, const char *message);
const char *http_reason(int status);
void http_percent_encode(const char *text, char *out, size_t size);

#endif

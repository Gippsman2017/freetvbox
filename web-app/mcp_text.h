#ifndef FREETVBOX_WEB_MCP_TEXT_H
#define FREETVBOX_WEB_MCP_TEXT_H

#include <stddef.h>
#include <stdint.h>

#define MCP_JSON_DEPTH_LIMIT 64

enum mcp_text_lines { MCP_TEXT_ONE_LINE, MCP_TEXT_LINES };

int mcp_json_is_strict(const char *text, size_t size);
size_t mcp_text_length(const char *text);
void mcp_text_clean(const char *text, int characters, enum mcp_text_lines lines, char *out,
  size_t size);
int mcp_header_decode(const char *value, char *out, size_t size);
char *mcp_base64(const uint8_t *data, size_t size);
int mcp_host_is_address(const char *host);
int mcp_host_is_named(const char *host, const char *name);
int mcp_host_is_in_tailnet(const char *host, const char *name);
int mcp_origin_is_host(const char *origin, const char *host);

#endif

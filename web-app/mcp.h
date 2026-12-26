#ifndef FREETVBOX_WEB_MCP_H
#define FREETVBOX_WEB_MCP_H

#include "api.h"
#include "http.h"

void mcp_configure(const struct api_config *config);
int mcp_route(int client, struct http_request *request);

#endif

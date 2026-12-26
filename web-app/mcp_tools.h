#ifndef FREETVBOX_WEB_MCP_TOOLS_H
#define FREETVBOX_WEB_MCP_TOOLS_H

#include "mcp_call.h"

struct mcp_tool;

const struct mcp_tool *mcp_tool_named(const char *name);
cJSON *mcp_tools_json(void);
int mcp_tool_run(const struct mcp_tool *tool, struct mcp_call *call);
int mcp_tool_changes(const struct mcp_tool *tool);
const char *mcp_tool_field(const struct mcp_tool *tool, int index);
const char *mcp_tool_name(const struct mcp_tool *tool);

#endif

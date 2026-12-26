#ifndef FREETVBOX_WEB_MCP_LIMITS_H
#define FREETVBOX_WEB_MCP_LIMITS_H

#include <stdint.h>

enum mcp_limit { MCP_LIMIT_CALLS, MCP_LIMIT_BOOKINGS, MCP_LIMIT_MESSAGES, MCP_LIMIT_KEYS,
  MCP_LIMIT_PICTURES, MCP_LIMIT_COUNT };

int mcp_limits_address_wait(uint32_t address, long now);
void mcp_limits_note_wrong_key(uint32_t address, long now);
int mcp_limits_take(const char *agent_id, enum mcp_limit limit, long now);

#endif

#ifndef FREETVBOX_UI_MCP_H
#define FREETVBOX_UI_MCP_H

#include "ui_internal.h"

enum ui_mcp_page {
  UI_MCP_PAGE_SERVER,
  UI_MCP_PAGE_KEYS,
  UI_MCP_PAGE_REMOVE,
  UI_MCP_PAGE_DELETE,
  UI_MCP_PAGE_HTTP_API,
  UI_MCP_PAGES,
};

enum ui_mcp_next {
  UI_MCP_STAY,
  UI_MCP_CLOSE,
  UI_MCP_OPEN_KEYS,
  UI_MCP_OPEN_DELETE,
};

void ui_mcp_create(lv_obj_t *const pages[UI_MCP_PAGES]);
void ui_mcp_set_address(const char *address);
int ui_mcp_rows(enum ui_mcp_page page);
int ui_mcp_first_row(enum ui_mcp_page page);
enum ui_mcp_next ui_mcp_choose(enum ui_mcp_page page, int row);
int ui_mcp_ask_to_remove(int row);
void ui_mcp_refresh(enum ui_mcp_page page, int focused_row);
int ui_mcp_on(void);
void ui_mcp_take(const struct ui_mcp *fresh);
const char *ui_mcp_summary(void);
const char *ui_mcp_developer_summary(int ssh_on);

#endif

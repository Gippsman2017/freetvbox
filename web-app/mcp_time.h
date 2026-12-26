#ifndef FREETVBOX_WEB_MCP_TIME_H
#define FREETVBOX_WEB_MCP_TIME_H

#include <time.h>
#include "../freetvboxd/cjson/cJSON.h"

#define MCP_TIME_LATEST 2147483647.0
#define MCP_TIME_LOCAL_SIZE 32
#define MCP_TIME_WORDS_SIZE 32

enum mcp_time_answer { MCP_TIME_READ, MCP_TIME_WRONG, MCP_TIME_SKIPPED,
  MCP_TIME_TWICE };
enum mcp_time_word { MCP_TIME_EXACT, MCP_TIME_NOW, MCP_TIME_TODAY, MCP_TIME_TONIGHT,
  MCP_TIME_TOMORROW, MCP_TIME_DAY };

struct mcp_time {
  time_t start;
  time_t stop;
  enum mcp_time_word word;
};

enum mcp_time_answer mcp_time_read(const char *text, time_t now, struct mcp_time *out);
time_t mcp_time_local_hour(time_t now, int days_ahead, int hour);
void mcp_time_local(time_t when, char *out, size_t size);
void mcp_time_words(time_t when, char *out, size_t size);
cJSON *mcp_time_json(time_t when);

#endif

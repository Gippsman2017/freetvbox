#ifndef FREETVBOX_WEB_MCP_GUIDE_H
#define FREETVBOX_WEB_MCP_GUIDE_H

#include "mcp_call.h"
#include "mcp_time.h"

struct mcp_programme {
  cJSON *event;
  char channel_name[128];
  int hd;
  int radio;
};

int mcp_find_channel(struct mcp_call *call, const cJSON *channels, const char *wanted,
  const cJSON **found);
int mcp_take_channel(struct mcp_call *call, const cJSON *channels, const cJSON **found);
int mcp_resolve_programme(struct mcp_call *call, const char *programme_id,
  struct mcp_programme *out);
int mcp_search(struct mcp_call *call, const char *text, int whole, struct api_answer *guide);
cJSON *mcp_programme_json(const cJSON *event);
cJSON *mcp_channel_choice(const cJSON *channel);
const cJSON *mcp_channel_of(const cJSON *channels, const char *uuid);
int mcp_read_time(struct mcp_call *call, const char *field, struct mcp_time *out);
int mcp_read_moment(struct mcp_call *call, const char *field, int now_fits, time_t *out);

#endif

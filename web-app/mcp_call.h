#ifndef FREETVBOX_WEB_MCP_CALL_H
#define FREETVBOX_WEB_MCP_CALL_H

#include <stdint.h>
#include <time.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "api.h"
#include "api_answer.h"
#include "mcp_limits.h"

#define MCP_CODE_SIZE 32
#define MCP_AGENT_ID_SIZE 17
#define MCP_AGENT_NAME_SIZE 48
#define MCP_TITLE_CHARACTERS 200
#define MCP_SYNOPSIS_CHARACTERS 300
#define MCP_DESCRIPTION_CHARACTERS 3000
#define MCP_PAGE_BYTES 17000
#define MCP_SMALL_PAGE_BYTES 5500
#define MCP_BOX_SECONDS 10
#define MCP_SETTING_PATH "Settings › System › Developer › MCP server"

struct mcp_agent {
  const char *key;
  char id[MCP_AGENT_ID_SIZE];
  char name[MCP_AGENT_NAME_SIZE];
  int delete_allowed;
  int clock_set;
};

struct mcp_call {
  struct mcp_agent *agent;
  const cJSON *input;
  time_t now;
  cJSON *output;
  char code[MCP_CODE_SIZE];
  char *picture;
};

struct mcp_page {
  const char *name;
  int count;
  int usual;
  size_t bytes;
  cJSON *(*build)(const void *context, int index);
  const void *context;
};

void mcp_call_configure(const struct api_config *config);
const char *mcp_text(const struct mcp_call *call, const char *name);
int mcp_whole(const struct mcp_call *call, const char *name, int fallback);
int mcp_switch(const struct mcp_call *call, const char *name, int fallback);
int mcp_has(const struct mcp_call *call, const char *name);

int mcp_refuse(struct mcp_call *call, const char *code);
int mcp_refuse_with(struct mcp_call *call, const char *code, const char *message);
int mcp_refuse_field(struct mcp_call *call, const char *field, const char *rule);
int mcp_refuse_choices(struct mcp_call *call, const char *code, cJSON *choices, int more);
int mcp_check_agent(struct mcp_agent *agent);
int mcp_key_refused(struct mcp_call *call);
int mcp_over_limit(struct mcp_call *call, enum mcp_limit limit);
int mcp_clock_missing(struct mcp_call *call);

int mcp_ask_box(struct mcp_call *call, const char *method, const char *path, cJSON *body,
  int seconds, struct api_answer *answer);
int mcp_try_box(const struct mcp_call *call, const char *method, const char *path, cJSON *body,
  int seconds, struct api_answer *answer);
cJSON *mcp_peek_box(const struct mcp_call *call, const char *path);
int mcp_fetch_box(const struct mcp_call *call, const char *path, int seconds,
  struct upstream_response *response);
int mcp_recorder_answers(void);
int mcp_ask_guide(struct mcp_call *call, const char *method, const char *path, const char *query,
  cJSON *body, struct api_answer *answer);
int mcp_recorder_silent(struct mcp_call *call, const struct api_answer *answer);
int mcp_refuse_answer(struct mcp_call *call, const struct api_answer *answer);

void mcp_add_whole(struct mcp_call *call, const struct mcp_page *page, const char *total);
int mcp_page_start(struct mcp_call *call, int *offset);
int mcp_add_page(struct mcp_call *call, const struct mcp_page *page);
void mcp_add_text(cJSON *object, const char *name, const char *text, int characters);
void mcp_add_lines(cJSON *object, const char *name, const char *text, int characters);
void mcp_add_time(cJSON *object, const char *name, double seconds);
void mcp_add_true(cJSON *object, const char *name, int value);

const char *mcp_string_of(const cJSON *object, const char *name);
double mcp_number_of(const cJSON *object, const char *name);
int mcp_whole_of(const cJSON *object, const char *name);
int mcp_minutes(double seconds);
time_t mcp_time_of(const cJSON *object, const char *name);
int mcp_true_of(const cJSON *object, const char *name);
int mcp_is_uuid(const char *text);
int mcp_contains(const char *text, const char *wanted);
double mcp_gigabytes(double bytes);

#endif

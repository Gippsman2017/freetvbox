#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "mcp_limits.h"

#define ADDRESS_LIMIT 64
#define AGENT_LIMIT 16
#define AGENT_ID_SIZE 24
#define WRONG_KEYS_A_MINUTE 10
#define MINUTE 60
#define HOUR (60 * MINUTE)
#define MOST_TIMES 60

struct wrong_keys {
  uint32_t address;
  long since;
  int count;
};

struct allowance {
  int most;
  int seconds;
};

struct times_taken {
  long at[MOST_TIMES];
  int next;
  int count;
};

struct agent_use {
  char id[AGENT_ID_SIZE];
  long last;
  struct times_taken taken[MCP_LIMIT_COUNT];
};

static const struct allowance allowances[MCP_LIMIT_COUNT] = {
  [MCP_LIMIT_CALLS] = {60, MINUTE}, [MCP_LIMIT_BOOKINGS] = {20, HOUR},
  [MCP_LIMIT_MESSAGES] = {6, MINUTE}, [MCP_LIMIT_KEYS] = {20, MINUTE},
  [MCP_LIMIT_PICTURES] = {6, MINUTE},
};

static pthread_mutex_t limits_lock = PTHREAD_MUTEX_INITIALIZER;
static struct wrong_keys wrong_keys[ADDRESS_LIMIT];
static struct agent_use agent_uses[AGENT_LIMIT];

static struct wrong_keys *wrong_keys_of(uint32_t address, long now);
static struct wrong_keys *start_wrong_keys(uint32_t address, long now);
static struct agent_use *use_of(const char *agent_id);
static int take(struct times_taken *taken, const struct allowance *allowance, long now);

int mcp_limits_address_wait(uint32_t address, long now) {
  pthread_mutex_lock(&limits_lock);
  const struct wrong_keys *found = wrong_keys_of(address, now);
  const int wait = found && found->count >= WRONG_KEYS_A_MINUTE
    ? (int)(found->since + MINUTE - now) : 0;
  pthread_mutex_unlock(&limits_lock);
  return wait;
}

void mcp_limits_note_wrong_key(uint32_t address, long now) {
  pthread_mutex_lock(&limits_lock);
  struct wrong_keys *found = wrong_keys_of(address, now);
  if (!found) found = start_wrong_keys(address, now);
  if (++found->count == WRONG_KEYS_A_MINUTE) found->since = now;
  pthread_mutex_unlock(&limits_lock);
}

int mcp_limits_take(const char *agent_id, enum mcp_limit limit, long now) {
  pthread_mutex_lock(&limits_lock);
  struct agent_use *use = use_of(agent_id);
  use->last = now;
  const int wait = take(&use->taken[limit], &allowances[limit], now);
  pthread_mutex_unlock(&limits_lock);
  return wait;
}

static struct wrong_keys *wrong_keys_of(uint32_t address, long now) {
  for (int i = 0; i < ADDRESS_LIMIT; i++) {
    struct wrong_keys *at = &wrong_keys[i];
    if (at->count && at->address == address && now - at->since < MINUTE) return at;
  }
  return NULL;
}

static struct wrong_keys *start_wrong_keys(uint32_t address, long now) {
  struct wrong_keys *oldest = &wrong_keys[0];
  for (int i = 1; i < ADDRESS_LIMIT; i++) {
    if (wrong_keys[i].since < oldest->since) oldest = &wrong_keys[i];
  }
  *oldest = (struct wrong_keys){address, now, 0};
  return oldest;
}

static struct agent_use *use_of(const char *agent_id) {
  struct agent_use *oldest = &agent_uses[0];
  for (int i = 0; i < AGENT_LIMIT; i++) {
    if (!strcmp(agent_uses[i].id, agent_id)) return &agent_uses[i];
    if (agent_uses[i].last < oldest->last) oldest = &agent_uses[i];
  }
  memset(oldest, 0, sizeof *oldest);
  snprintf(oldest->id, sizeof oldest->id, "%s", agent_id);
  return oldest;
}

static int take(struct times_taken *taken, const struct allowance *allowance, long now) {
  if (taken->count == allowance->most) {
    const long wait = taken->at[taken->next] + allowance->seconds - now;
    if (wait > 0) return (int)wait;
  }
  taken->at[taken->next] = now;
  taken->next = (taken->next + 1) % allowance->most;
  if (taken->count < allowance->most) taken->count++;
  return 0;
}

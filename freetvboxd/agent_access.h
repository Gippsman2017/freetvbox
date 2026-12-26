#ifndef FREETVBOX_AGENT_ACCESS_H
#define FREETVBOX_AGENT_ACCESS_H

#include <stdint.h>
#include "ui_agent_rules.h"

#define AGENT_LIMIT 16
#define AGENT_ID_DIGITS 16
#define AGENT_KEY_PREFIX "ftb_agent_"
#define AGENT_KEY_DIGITS 64
#define AGENT_KEY_SIZE (sizeof AGENT_KEY_PREFIX + AGENT_KEY_DIGITS)
#define AGENT_USE_STEP_SECONDS 60

struct agent {
  char id[AGENT_ID_DIGITS + 1];
  char name[UI_AGENT_NAME_BYTES];
  int64_t added_at;
  int64_t used_at;
};

struct agent_access_view {
  int enabled;
  int delete_allowed;
  int count;
  unsigned generation;
  struct agent agents[AGENT_LIMIT];
};

enum agent_access_answer {
  AGENT_ACCESS_OK,
  AGENT_ACCESS_OFF,
  AGENT_ACCESS_BAD_NAME,
  AGENT_ACCESS_FULL,
  AGENT_ACCESS_NAME_TAKEN,
  AGENT_ACCESS_UNKNOWN,
  AGENT_ACCESS_SAVE_FAILED,
};

void agent_access_start(const char *directory);
void agent_access_view(struct agent_access_view *view);
int agent_access_enabled(void);
int agent_access_delete_allowed(void);
enum agent_access_answer agent_access_admits(const char *id);
int agent_access_set_enabled(int enabled);
int agent_access_set_delete(int allowed);
enum agent_access_answer agent_access_add(const char *name, int64_t now, struct agent *added,
  char key[AGENT_KEY_SIZE]);
enum agent_access_answer agent_access_remove(const char *id);
enum agent_access_answer agent_access_check(const char *key, int64_t now, struct agent *found);
int agent_access_forget_all(void);

#endif

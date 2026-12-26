#ifndef FREETVBOX_STOPPED_EPISODES_H
#define FREETVBOX_STOPPED_EPISODES_H

#include <stdint.h>
#include "cjson/cJSON.h"

int stopped_episodes_note(const char *uuid);
int stopped_episodes_enforce(const cJSON *upcoming);
int stopped_episodes_turn_off(const cJSON *entry);
void stopped_episodes_remove_aborted(void);
int stopped_episodes_next_check(int longest_wait);
int stopped_episodes_wait_after(int64_t since_skip, int longest_wait);

#endif

#ifndef FREETVBOX_PENDING_FOLLOW_H
#define FREETVBOX_PENDING_FOLLOW_H

#include <stdint.h>
#include "ui.h"

enum pending_follow_step {
  PENDING_FOLLOW_NONE,
  PENDING_FOLLOW_WAIT,
  PENDING_FOLLOW_LOOK,
  PENDING_FOLLOW_GIVE_UP,
};

struct pending_follow {
  char recording[UI_TEXT];
  char channel[UI_CHANNEL_UUID_SIZE];
  int64_t from;
  int64_t until;
  int64_t looked_at;
};

void pending_follow_recording(struct pending_follow *follow, const char *uuid, int64_t start,
  int64_t until);
void pending_follow_channel(struct pending_follow *follow, const char *uuid, int64_t now,
  int64_t until);
void pending_follow_forget(struct pending_follow *follow);
enum pending_follow_step pending_follow_step(struct pending_follow *follow, int has_other_use,
  int64_t now);
int pending_follow_matches(const struct pending_follow *follow,
  const struct ui_recording *recording);

#endif

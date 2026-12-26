#include <stdio.h>
#include <string.h>
#include "pending_follow.h"

#define LOOK_EVERY_SECONDS 3

static int is_pending(const struct pending_follow *follow);

void pending_follow_recording(struct pending_follow *follow, const char *uuid, int64_t start,
  int64_t until) {
  *follow = (struct pending_follow){.from = start, .until = until};
  snprintf(follow->recording, sizeof follow->recording, "%s", uuid);
}

void pending_follow_channel(struct pending_follow *follow, const char *uuid, int64_t now,
  int64_t until) {
  *follow = (struct pending_follow){.from = now, .until = until};
  snprintf(follow->channel, sizeof follow->channel, "%s", uuid);
}

void pending_follow_forget(struct pending_follow *follow) {
  *follow = (struct pending_follow){0};
}

enum pending_follow_step pending_follow_step(struct pending_follow *follow, int has_other_use,
  int64_t now) {
  if (!is_pending(follow)) return PENDING_FOLLOW_NONE;
  if (has_other_use || now >= follow->until) {
    pending_follow_forget(follow);
    return has_other_use ? PENDING_FOLLOW_NONE : PENDING_FOLLOW_GIVE_UP;
  }
  if (now < follow->from || now - follow->looked_at < LOOK_EVERY_SECONDS) {
    return PENDING_FOLLOW_WAIT;
  }
  follow->looked_at = now;
  return PENDING_FOLLOW_LOOK;
}

int pending_follow_matches(const struct pending_follow *follow,
  const struct ui_recording *recording) {
  if (!is_pending(follow) || !recording->recording_now || !recording->path[0]) return 0;
  if (follow->recording[0]) return !strcmp(recording->uuid, follow->recording);
  return !strcmp(recording->channel_uuid, follow->channel);
}

static int is_pending(const struct pending_follow *follow) {
  return follow->recording[0] || follow->channel[0];
}

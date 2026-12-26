#include <stdio.h>
#include <string.h>
#include "keep_newest.h"

#define EPISODE_LIMIT 1000

static int finished_in_series(const struct keep_episode *episode, const char *series);
static int64_t newest_finished(const struct keep_episode *episodes, int count, const char *series);
static int find_seen(const struct keep_newest_seen *seen, const char *series);
static int episodes_of(const struct keep_newest_inputs *inputs, struct keep_episode *out);

int keep_newest_choose(const struct keep_episode *episodes, int count, const char *series,
  int keep, char (*out)[UI_TEXT], int limit) {
  if (keep <= 0 || !series || !series[0]) return 0;
  int newest_first[EPISODE_LIMIT];
  int listed = 0;
  for (int i = 0; i < count && listed < EPISODE_LIMIT; i++) {
    if (!finished_in_series(&episodes[i], series)) continue;
    int at = listed++;
    while (at > 0 && episodes[newest_first[at - 1]].start < episodes[i].start) {
      newest_first[at] = newest_first[at - 1];
      at--;
    }
    newest_first[at] = i;
  }
  int chosen = 0;
  for (int rank = keep; rank < listed && chosen < limit; rank++) {
    const struct keep_episode *episode = &episodes[newest_first[rank]];
    if (episode->partly_watched || episode->playing || episode->protected) continue;
    snprintf(out[chosen++], UI_TEXT, "%s", episode->uuid);
  }
  return chosen;
}

int keep_newest_due(struct keep_newest_seen *seen, const struct keep_episode *episodes, int count,
  const char *series) {
  if (!series || !series[0]) return 0;
  const int64_t newest = newest_finished(episodes, count, series);
  const int at = find_seen(seen, series);
  if (at < 0) {
    if (seen->count == KEEP_NEWEST_SERIES_LIMIT) return 0;
    snprintf(seen->series[seen->count], UI_TEXT, "%s", series);
    seen->newest[seen->count++] = newest;
    return 0;
  }
  if (newest <= seen->newest[at]) return 0;
  seen->newest[at] = newest;
  return 1;
}

int keep_newest_plan(struct keep_newest_seen *seen, const struct keep_newest_inputs *inputs,
  char (*out)[UI_TEXT], int limit) {
  static struct keep_episode episodes[EPISODE_LIMIT];
  const int count = episodes_of(inputs, episodes);
  int chosen = 0;
  for (int i = 0; i < inputs->series_count; i++) {
    const struct ui_series_rule *rule = &inputs->series[i];
    if (rule->paused) continue;
    if (!keep_newest_due(seen, episodes, count, rule->uuid)) continue;
    const int keep = rule->keep == UI_KEEP_DEFAULT ? inputs->default_keep : rule->keep;
    chosen += keep_newest_choose(episodes, count, rule->uuid, keep, out + chosen, limit - chosen);
  }
  return chosen;
}

static int episodes_of(const struct keep_newest_inputs *inputs, struct keep_episode *out) {
  int count = 0;
  for (int i = 0; i < inputs->recording_count && count < EPISODE_LIMIT; i++) {
    const struct ui_recording *recording = &inputs->recordings[i];
    struct keep_episode *episode = &out[count++];
    memset(episode, 0, sizeof *episode);
    snprintf(episode->uuid, sizeof episode->uuid, "%s", recording->uuid);
    snprintf(episode->series, sizeof episode->series, "%s", recording->series);
    episode->start = recording->start_time;
    episode->recording_now = recording->recording_now;
    episode->partly_watched = recording->position_seconds > 0 && !recording->watched;
    episode->playing = inputs->playing_uuid && inputs->playing_uuid[0] &&
      !strcmp(inputs->playing_uuid, recording->uuid);
    episode->protected = recording->protected;
  }
  return count;
}

static int finished_in_series(const struct keep_episode *episode, const char *series) {
  return !episode->recording_now && !strcmp(episode->series, series);
}

static int64_t newest_finished(const struct keep_episode *episodes, int count, const char *series) {
  int64_t newest = 0;
  for (int i = 0; i < count; i++) {
    if (finished_in_series(&episodes[i], series) && episodes[i].start > newest) {
      newest = episodes[i].start;
    }
  }
  return newest;
}

static int find_seen(const struct keep_newest_seen *seen, const char *series) {
  for (int i = 0; i < seen->count; i++) if (!strcmp(seen->series[i], series)) return i;
  return -1;
}

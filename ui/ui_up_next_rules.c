#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ui_up_next_rules.h"

static int number_after(const char *text, const char *word);
static int short_code(const char *text, int *season, int *episode);
static int same_series(const struct ui_recording *a, const struct ui_recording *b);
static int series_numbered(const struct ui_recording *recordings, int count,
  const struct ui_recording *current);
static int numbered(const struct ui_recording *recording);
static int offerable(const struct ui_recording *candidate, const struct ui_recording *current,
  int include_watched);
static int playable(const struct ui_recording *candidate, int include_watched);
static int same_episode(const struct ui_recording *a, const struct ui_recording *b);
static int comes_after(const struct ui_recording *a, const struct ui_recording *b, int by_number);
static int compare_numbers(int a, int b);

void ui_episode_numbers(const char *text, int *season, int *episode) {
  *season = number_after(text, "season");
  *episode = number_after(text, "episode");
  if (*season || *episode) return;
  if (short_code(text, season, episode)) return;
  *season = 0;
  *episode = 0;
}

int ui_up_next_pick(const struct ui_recording *recordings, int count, int current,
  int include_watched) {
  if (current < 0 || current >= count) return -1;
  const struct ui_recording *now = &recordings[current];
  const int by_number = series_numbered(recordings, count, now);
  int best = -1;
  for (int i = 0; i < count; i++) {
    const struct ui_recording *candidate = &recordings[i];
    if (i == current || !offerable(candidate, now, include_watched)) continue;
    if (!comes_after(candidate, now, by_number)) continue;
    if (best < 0 || comes_after(&recordings[best], candidate, by_number)) best = i;
  }
  return best;
}

int ui_up_next_first(const struct ui_recording *recordings, int count, int sample,
  int include_watched) {
  if (sample < 0 || sample >= count) return -1;
  const struct ui_recording *series = &recordings[sample];
  const int by_number = series_numbered(recordings, count, series);
  int first = -1;
  for (int i = 0; i < count; i++) {
    const struct ui_recording *candidate = &recordings[i];
    if (!same_series(candidate, series) || !playable(candidate, include_watched)) continue;
    if (first < 0 || comes_after(&recordings[first], candidate, by_number)) first = i;
  }
  return first;
}

int ui_up_next_at_end(int position_seconds, int length_seconds) {
  if (length_seconds < UP_NEXT_SHORTEST_SECONDS) return 0;
  return position_seconds >= length_seconds - UP_NEXT_END_SECONDS;
}

int ui_up_next_ended_near(int position_seconds, int length_seconds) {
  if (length_seconds < UP_NEXT_SHORTEST_SECONDS) return 0;
  return !ui_up_next_rearmed(position_seconds, length_seconds);
}

int ui_up_next_rearmed(int position_seconds, int length_seconds) {
  return position_seconds < length_seconds - UP_NEXT_REARM_SECONDS;
}

int ui_up_next_counts_down(int automatic, int locked, int played_in_row) {
  return automatic && !locked && played_in_row < UP_NEXT_CHAIN_LIMIT;
}

static int number_after(const char *text, const char *word) {
  const size_t length = strlen(word);
  for (const char *at = text; *at; at++) {
    if (strncasecmp(at, word, length)) continue;
    const char *digits = at + length;
    while (*digits == ' ') digits++;
    if (isdigit((unsigned char)*digits)) return atoi(digits);
  }
  return 0;
}

static int short_code(const char *text, int *season, int *episode) {
  for (const char *at = text; *at; at++) {
    if (toupper((unsigned char)*at) != 'S' || !isdigit((unsigned char)at[1])) continue;
    if (at > text && isalnum((unsigned char)at[-1])) continue;
    char *end;
    const long found_season = strtol(at + 1, &end, 10);
    if (toupper((unsigned char)*end) != 'E' || !isdigit((unsigned char)end[1])) continue;
    *season = (int)found_season;
    *episode = atoi(end + 1);
    return 1;
  }
  return 0;
}

static int same_series(const struct ui_recording *a, const struct ui_recording *b) {
  return a->title[0] && strcasecmp(a->title, b->title) == 0;
}

static int series_numbered(const struct ui_recording *recordings, int count,
  const struct ui_recording *current) {
  for (int i = 0; i < count; i++) {
    if (same_series(&recordings[i], current) && !numbered(&recordings[i])) return 0;
  }
  return 1;
}

static int numbered(const struct ui_recording *recording) {
  return recording->season > 0 && recording->episode > 0;
}

static int offerable(const struct ui_recording *candidate, const struct ui_recording *current,
  int include_watched) {
  if (!same_series(candidate, current) || same_episode(candidate, current)) return 0;
  if (current->uuid[0] && !strcmp(candidate->uuid, current->uuid)) return 0;
  return playable(candidate, include_watched);
}

static int playable(const struct ui_recording *candidate, int include_watched) {
  if ((candidate->watched && !include_watched) || candidate->recording_now) return 0;
  return candidate->duration_seconds > 0 && candidate->size_bytes > 0;
}

static int same_episode(const struct ui_recording *a, const struct ui_recording *b) {
  if (numbered(a) && numbered(b)) return a->season == b->season && a->episode == b->episode;
  return a->subtitle[0] && strcasecmp(a->subtitle, b->subtitle) == 0;
}

static int comes_after(const struct ui_recording *a, const struct ui_recording *b, int by_number) {
  int order = by_number ? compare_numbers(a->season, b->season) : 0;
  if (!order && by_number) order = compare_numbers(a->episode, b->episode);
  if (!order) order = a->start_time > b->start_time ? 1 : a->start_time < b->start_time ? -1 : 0;
  if (!order) order = strcmp(a->uuid, b->uuid);
  return order > 0;
}

static int compare_numbers(int a, int b) {
  return a > b ? 1 : a < b ? -1 : 0;
}

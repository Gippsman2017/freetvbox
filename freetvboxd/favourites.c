#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "favourites.h"
#include "own_stream_rules.h"

#define LINE_SIZE 512

enum match_tier { MATCH_UUID, MATCH_NAME_AND_NUMBER, MATCH_UNIQUE_NAME };

struct favourite {
  char uuid[UI_CHANNEL_UUID_SIZE];
  int number;
  char name[UI_TEXT];
  int shown_as;
};

static const char *favourites_path;
static struct favourite favourites[FAVOURITES_LIMIT];
static int favourite_count;

static int parse_line(char *line, struct favourite *out);
static int find_shown(int number);
static int mark_matches(struct ui_channel *channels, int count, const int *matched);
static int match_in_tier(enum match_tier tier, const struct favourite *entry,
  const struct ui_channel *channels, int count, const int *taken);
static int uuid_match(const struct favourite *entry, const struct ui_channel *channel);
static int name_number_match(const struct favourite *entry, const struct ui_channel *channel);
static int unique_name_match(const struct favourite *entry, const struct ui_channel *channels,
  int count, const int *taken);
static int matches(const struct favourite *entry, const struct ui_channel *channel);
static int matches_any(const struct favourite *entry, const struct ui_channel *channels,
  int count);
static int refresh_entry(struct favourite *entry, const struct ui_channel *channel);
static void copy_channel(struct favourite *entry, const struct ui_channel *channel);
static void copy_clean(char *out, size_t size, const char *text);
static int save(void);

void favourites_load(const char *path) {
  favourites_path = path;
  favourite_count = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  char line[LINE_SIZE];
  while (favourite_count < FAVOURITES_LIMIT && fgets(line, sizeof line, file)) {
    if (parse_line(line, &favourites[favourite_count])) favourite_count++;
  }
  fclose(file);
}

int favourites_apply(struct ui_channel *channels, int count) {
  int taken[FAVOURITES_LIMIT] = {0};
  int matched[FAVOURITES_LIMIT];
  for (int i = 0; i < favourite_count; i++) matched[i] = -1;
  for (int tier = MATCH_UUID; tier <= MATCH_UNIQUE_NAME; tier++) {
    for (int i = 0; i < favourite_count; i++) {
      if (matched[i] >= 0) continue;
      matched[i] = match_in_tier(tier, &favourites[i], channels, count, taken);
      if (matched[i] >= 0) taken[matched[i]] = 1;
    }
  }
  return mark_matches(channels, count, matched);
}

static int mark_matches(struct ui_channel *channels, int count, const int *matched) {
  int shown = 0;
  int changed = 0;
  for (int i = 0; i < count; i++) channels[i].favourite = 0;
  for (int i = 0; i < favourite_count; i++) {
    const int at = matched[i];
    favourites[i].shown_as = at < 0 ? -1 : channels[at].number;
    if (at < 0) continue;
    channels[at].favourite = ++shown;
    changed |= refresh_entry(&favourites[i], &channels[at]);
  }
  if (changed) save();
  return shown;
}

int favourites_set(const struct ui_channel *channel, int favourite) {
  int kept = 0;
  int found = 0;
  for (int i = 0; i < favourite_count; i++) {
    const int same = favourites[i].shown_as == channel->number || matches(&favourites[i], channel);
    found |= same;
    if (same && !favourite) continue;
    favourites[kept++] = favourites[i];
  }
  favourite_count = kept;
  if (favourite && !found) {
    if (favourite_count == FAVOURITES_LIMIT) return 1;
    copy_channel(&favourites[favourite_count++], channel);
  }
  return save();
}

int favourites_order(const int *numbers, int count) {
  struct favourite ordered[FAVOURITES_LIMIT];
  int placed = 0;
  for (int i = 0; i < favourite_count; i++) {
    ordered[i] = favourites[i];
    if (favourites[i].shown_as < 0) continue;
    const int at = placed < count ? find_shown(numbers[placed]) : -1;
    if (at < 0) return 1;
    ordered[i] = favourites[at];
    placed++;
  }
  if (placed != count) return 1;
  memcpy(favourites, ordered, sizeof favourites[0] * (size_t)favourite_count);
  return save();
}

void favourites_forget_streams(int (*gone)(const char *id)) {
  int kept = 0;
  for (int i = 0; i < favourite_count; i++) {
    const int lost = own_stream_is_id(favourites[i].uuid) && gone(favourites[i].uuid);
    if (!lost) favourites[kept++] = favourites[i];
  }
  if (kept == favourite_count) return;
  favourite_count = kept;
  save();
}

int favourites_replace(const struct ui_channel *chosen, int count) {
  if (count > FAVOURITES_LIMIT) return 1;
  struct favourite replaced[FAVOURITES_LIMIT];
  int total = 0;
  for (int i = 0; i < count; i++) copy_channel(&replaced[total++], &chosen[i]);
  for (int i = 0; i < favourite_count; i++) {
    const struct favourite *entry = &favourites[i];
    if (entry->shown_as >= 0 || matches_any(entry, chosen, count)) continue;
    if (total == FAVOURITES_LIMIT) return 1;
    replaced[total++] = *entry;
  }
  memcpy(favourites, replaced, sizeof favourites[0] * (size_t)total);
  favourite_count = total;
  return save();
}

int favourites_sort_by_number(void) {
  for (int i = 1; i < favourite_count; i++) {
    const struct favourite moving = favourites[i];
    int at = i;
    while (at > 0 && favourites[at - 1].number > moving.number) {
      favourites[at] = favourites[at - 1];
      at--;
    }
    favourites[at] = moving;
  }
  return save();
}

int favourites_keep_filter(int filter_on, int shown) {
  return filter_on && shown > 0;
}

static int parse_line(char *line, struct favourite *out) {
  line[strcspn(line, "\r\n")] = 0;
  char *number = strchr(line, '\t');
  if (!number) return 0;
  *number++ = 0;
  char *name = strchr(number, '\t');
  if (!name) return 0;
  *name++ = 0;
  char *end;
  const long parsed = strtol(number, &end, 10);
  if (end == number || *end || parsed < 0 || !*name) return 0;
  if (strlen(line) >= sizeof out->uuid) return 0;
  snprintf(out->uuid, sizeof out->uuid, "%s", line);
  out->number = (int)parsed;
  out->shown_as = -1;
  copy_clean(out->name, sizeof out->name, name);
  return 1;
}

static int find_shown(int number) {
  for (int i = 0; i < favourite_count; i++) if (favourites[i].shown_as == number) return i;
  return -1;
}

static int match_in_tier(enum match_tier tier, const struct favourite *entry,
  const struct ui_channel *channels, int count, const int *taken) {
  if (tier == MATCH_UNIQUE_NAME) return unique_name_match(entry, channels, count, taken);
  for (int i = 0; i < count; i++) {
    if (taken[i]) continue;
    const int same = tier == MATCH_UUID ? uuid_match(entry, &channels[i])
      : name_number_match(entry, &channels[i]);
    if (same) return i;
  }
  return -1;
}

static int uuid_match(const struct favourite *entry, const struct ui_channel *channel) {
  return entry->uuid[0] && !strcmp(entry->uuid, channel->uuid);
}

static int name_number_match(const struct favourite *entry, const struct ui_channel *channel) {
  if (own_stream_is_id(entry->uuid) || own_stream_is_id(channel->uuid)) return 0;
  return entry->number == channel->number && !strcmp(entry->name, channel->name);
}

static int unique_name_match(const struct favourite *entry, const struct ui_channel *channels,
  int count, const int *taken) {
  if (own_stream_is_id(entry->uuid)) return -1;
  int found = -1;
  for (int i = 0; i < count; i++) {
    if (own_stream_is_id(channels[i].uuid) || strcmp(entry->name, channels[i].name)) continue;
    if (found >= 0) return -1;
    found = i;
  }
  return found >= 0 && !taken[found] ? found : -1;
}

static int matches(const struct favourite *entry, const struct ui_channel *channel) {
  if (entry->uuid[0] && channel->uuid[0]) return uuid_match(entry, channel);
  return name_number_match(entry, channel);
}

static int matches_any(const struct favourite *entry, const struct ui_channel *channels,
  int count) {
  for (int i = 0; i < count; i++) if (matches(entry, &channels[i])) return 1;
  return 0;
}

static int refresh_entry(struct favourite *entry, const struct ui_channel *channel) {
  if (!channel->uuid[0]) return 0;
  const int same = !strcmp(entry->uuid, channel->uuid) && entry->number == channel->number
    && !strcmp(entry->name, channel->name);
  if (!same) copy_channel(entry, channel);
  return !same;
}

static void copy_channel(struct favourite *entry, const struct ui_channel *channel) {
  snprintf(entry->uuid, sizeof entry->uuid, "%s", channel->uuid);
  entry->number = channel->number;
  entry->shown_as = channel->number;
  copy_clean(entry->name, sizeof entry->name, channel->name);
}

static void copy_clean(char *out, size_t size, const char *text) {
  snprintf(out, size, "%s", text);
  for (char *at = out; *at; at++) if (*at == '\t' || *at == '\n' || *at == '\r') *at = ' ';
}

static int save(void) {
  if (!favourites_path) return 0;
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", favourites_path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  int printed = 1;
  for (int i = 0; i < favourite_count; i++) {
    const struct favourite *entry = &favourites[i];
    printed &= fprintf(file, "%s\t%d\t%s\n", entry->uuid, entry->number, entry->name) > 0;
  }
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(temporary, favourites_path)) return 0;
  unlink(temporary);
  return 2;
}

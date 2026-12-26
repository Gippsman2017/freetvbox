#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recording_rules.h"

#define KEEP_MARK " keep "
#define CHANNELS_MARK " channels "
#define REPEATS_MARK " repeats"
#define MINUS_SIGN "\xe2\x88\x92"

static const int start_choices[] = {0, 1, 2, 5, 10, 15};
static const int finish_choices[] = {0, 2, 5, 10, 15, 30, 60};
static const int keep_choices[] = {0, 3, 5, 10};
static const char *const channel_names[RECORDING_CHANNELS_COUNT] = {"both", "hd", "sd"};

struct choice_list {
  const int *values;
  int count;
};

static struct choice_list choices_of(enum recording_rule_kind kind);
static int index_at_or_above(struct choice_list list, int value);
static const char *keep_mark(const char *comment);
static const char *channels_mark(const char *comment);
static const char *repeats_mark(const char *comment);
static int valid_channels(int channels);

int recording_rules_choice_count(enum recording_rule_kind kind) {
  return choices_of(kind).count;
}

int recording_rules_choice(enum recording_rule_kind kind, int index) {
  const struct choice_list list = choices_of(kind);
  if (index < 0 || index >= list.count) return list.values[0];
  return list.values[index];
}

int recording_rules_step(enum recording_rule_kind kind, int value, int step) {
  const struct choice_list list = choices_of(kind);
  const int at = index_at_or_above(list, value);
  if (step > 0 && list.values[at] > value) return list.values[at];
  const int next = ((at + step) % list.count + list.count) % list.count;
  return list.values[next];
}

int recording_rules_padding(int minutes, int fallback) {
  return minutes >= 0 && minutes <= RECORDING_RULES_PADDING_LIMIT ? minutes : fallback;
}

int recording_rules_keep(int keep, int fallback) {
  return keep >= 0 && keep <= RECORDING_RULES_KEEP_LIMIT ? keep : fallback;
}

int recording_rules_start_early(int64_t start, int64_t now, int wanted) {
  return start <= now ? 0 : recording_rules_padding(wanted, 0);
}

int recording_rules_keep_of(const char *comment) {
  const char *mark = keep_mark(comment);
  if (!mark) return RECORDING_RULES_KEEP_DEFAULT;
  return recording_rules_keep(atoi(mark + strlen(KEEP_MARK)), RECORDING_RULES_KEEP_DEFAULT);
}

int recording_rules_is_watch(const char *comment) {
  return comment && strstr(comment, RECORDING_RULES_WATCH_COMMENT) != NULL;
}

int recording_rules_is_words(const char *comment) {
  return comment && strstr(comment, RECORDING_RULES_WATCH_WORDS_COMMENT) != NULL;
}

void recording_rules_comment_with_keep(const char *comment, int keep, char *out, size_t size) {
  const char *base = comment && comment[0] ? comment : RECORDING_RULES_SERIES_COMMENT;
  const char *mark = keep_mark(base);
  const size_t before = mark ? (size_t)(mark - base) : strlen(base);
  const char *after = mark ? mark + strlen(KEEP_MARK) : "";
  after += strspn(after, "0123456789");
  int used = snprintf(out, size, "%.*s%s", (int)before, base, after);
  if (used < 0 || (size_t)used >= size || keep < 0) return;
  snprintf(out + used, size - (size_t)used, KEEP_MARK "%d", keep);
}

int recording_rules_skips_recorded(const char *comment) {
  return repeats_mark(comment) == NULL;
}

void recording_rules_comment_with_skip(const char *comment, int skip, char *out, size_t size) {
  const char *base = comment && comment[0] ? comment : RECORDING_RULES_SERIES_COMMENT;
  const char *mark = repeats_mark(base);
  const size_t before = mark ? (size_t)(mark - base) : strlen(base);
  const char *after = mark ? mark + strlen(REPEATS_MARK) : "";
  snprintf(out, size, "%.*s%s%s", (int)before, base, after, skip ? "" : REPEATS_MARK);
}

int recording_rules_channels_of(const char *comment) {
  const char *mark = channels_mark(comment);
  if (!mark) return RECORDING_CHANNELS_BOTH;
  return recording_rules_channels_named(mark + strlen(CHANNELS_MARK), RECORDING_CHANNELS_BOTH);
}

void recording_rules_comment_with_channels(const char *comment, int channels, char *out,
  size_t size) {
  const char *base = comment && comment[0] ? comment : RECORDING_RULES_WATCH_COMMENT;
  const char *mark = channels_mark(base);
  const size_t before = mark ? (size_t)(mark - base) : strlen(base);
  const char *after = mark ? mark + strlen(CHANNELS_MARK) + 2 : "";
  int used = snprintf(out, size, "%.*s%s", (int)before, base, after);
  if (used < 0 || (size_t)used >= size) return;
  if (!valid_channels(channels) || channels == RECORDING_CHANNELS_BOTH) return;
  snprintf(out + used, size - (size_t)used, CHANNELS_MARK "%s", channel_names[channels]);
}

const char *recording_rules_channels_name(int channels) {
  return channel_names[valid_channels(channels) ? channels : RECORDING_CHANNELS_BOTH];
}

int recording_rules_channels_named(const char *name, int fallback) {
  if (!name) return fallback;
  for (int i = 0; i < RECORDING_CHANNELS_COUNT; i++) {
    const size_t length = strlen(channel_names[i]);
    if (strncmp(name, channel_names[i], length)) continue;
    if (name[length] == 0 || name[length] == ' ') return i;
  }
  return fallback;
}

int recording_rules_channels_allow(int channels, int hd, int sd) {
  if (channels == RECORDING_CHANNELS_HD) return !sd;
  if (channels == RECORDING_CHANNELS_SD) return !hd;
  return 1;
}

void recording_rules_padding_summary(int start_early, int finish_late, char *out, size_t size) {
  const int early = start_early > 0 ? start_early : 0;
  const int late = finish_late > 0 ? finish_late : 0;
  if (early && late) snprintf(out, size, MINUS_SIGN "%d min, +%d min", early, late);
  else if (early) snprintf(out, size, MINUS_SIGN "%d min", early);
  else if (late) snprintf(out, size, "+%d min", late);
  else if (size) out[0] = 0;
}

static struct choice_list choices_of(enum recording_rule_kind kind) {
  if (kind == RECORDING_RULE_START_EARLY) {
    return (struct choice_list){start_choices, sizeof start_choices / sizeof start_choices[0]};
  }
  if (kind == RECORDING_RULE_FINISH_LATE) {
    return (struct choice_list){finish_choices, sizeof finish_choices / sizeof finish_choices[0]};
  }
  return (struct choice_list){keep_choices, sizeof keep_choices / sizeof keep_choices[0]};
}

static int index_at_or_above(struct choice_list list, int value) {
  for (int i = 0; i < list.count; i++) if (list.values[i] >= value) return i;
  return list.count - 1;
}

static const char *keep_mark(const char *comment) {
  if (!comment) return NULL;
  const char *mark = strstr(comment, KEEP_MARK);
  if (!mark) return NULL;
  const char *digits = mark + strlen(KEEP_MARK);
  return *digits >= '0' && *digits <= '9' ? mark : NULL;
}

static const char *channels_mark(const char *comment) {
  if (!comment) return NULL;
  for (const char *mark = strstr(comment, CHANNELS_MARK); mark;
    mark = strstr(mark + 1, CHANNELS_MARK)) {
    const char *name = mark + strlen(CHANNELS_MARK);
    const int known = recording_rules_channels_named(name, -1) > RECORDING_CHANNELS_BOTH;
    if (known) return mark;
  }
  return NULL;
}

static const char *repeats_mark(const char *comment) {
  if (!comment) return NULL;
  for (const char *mark = strstr(comment, REPEATS_MARK); mark;
    mark = strstr(mark + 1, REPEATS_MARK)) {
    const char next = mark[strlen(REPEATS_MARK)];
    if (next == 0 || next == ' ') return mark;
  }
  return NULL;
}

static int valid_channels(int channels) {
  return channels >= 0 && channels < RECORDING_CHANNELS_COUNT;
}

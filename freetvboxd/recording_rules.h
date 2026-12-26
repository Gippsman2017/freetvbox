#ifndef FREETVBOX_RECORDING_RULES_H
#define FREETVBOX_RECORDING_RULES_H

#include <stddef.h>
#include <stdint.h>

#define RECORDING_RULES_START_EARLY 2
#define RECORDING_RULES_FINISH_LATE 10
#define RECORDING_RULES_KEEP_ALL 0
#define RECORDING_RULES_KEEP_DEFAULT -1
#define RECORDING_RULES_PADDING_LIMIT 240
#define RECORDING_RULES_KEEP_LIMIT 999
#define RECORDING_RULES_RECORD_ALL 0
#define RECORDING_RULES_SERIES_COMMENT "freetvbox"
#define RECORDING_RULES_WATCH_COMMENT "freetvbox watch"
#define RECORDING_RULES_WATCH_WORDS_COMMENT RECORDING_RULES_WATCH_COMMENT " words"

enum recording_channels {
  RECORDING_CHANNELS_BOTH,
  RECORDING_CHANNELS_HD,
  RECORDING_CHANNELS_SD,
  RECORDING_CHANNELS_COUNT,
};

enum recording_rule_kind {
  RECORDING_RULE_START_EARLY,
  RECORDING_RULE_FINISH_LATE,
  RECORDING_RULE_KEEP,
  RECORDING_RULE_KIND_COUNT,
};

int recording_rules_choice_count(enum recording_rule_kind kind);
int recording_rules_choice(enum recording_rule_kind kind, int index);
int recording_rules_step(enum recording_rule_kind kind, int value, int step);
int recording_rules_padding(int minutes, int fallback);
int recording_rules_keep(int keep, int fallback);
int recording_rules_start_early(int64_t start, int64_t now, int wanted);
int recording_rules_keep_of(const char *comment);
int recording_rules_is_watch(const char *comment);
int recording_rules_is_words(const char *comment);
void recording_rules_comment_with_keep(const char *comment, int keep, char *out, size_t size);
int recording_rules_skips_recorded(const char *comment);
void recording_rules_comment_with_skip(const char *comment, int skip, char *out, size_t size);
int recording_rules_channels_of(const char *comment);
void recording_rules_comment_with_channels(const char *comment, int channels, char *out,
  size_t size);
const char *recording_rules_channels_name(int channels);
int recording_rules_channels_named(const char *name, int fallback);
int recording_rules_channels_allow(int channels, int hd, int sd);
void recording_rules_padding_summary(int start_early, int finish_late, char *out, size_t size);

#endif

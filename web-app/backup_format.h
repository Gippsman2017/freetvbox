#ifndef FREETVBOX_WEB_BACKUP_FORMAT_H
#define FREETVBOX_WEB_BACKUP_FORMAT_H

#include <stddef.h>
#include "../freetvboxd/cjson/cJSON.h"

#define BACKUP_BYTES_LIMIT (256 * 1024)
#define BACKUP_VERSION 1
#define BACKUP_PIN_TEXT 5
#define BACKUP_ONE_OFFS "one-offs"

struct backup_sources {
  const char *settings;
  const char *favourites;
  const char *hidden_channels;
  const char *priority;
  const char *remote_keys;
  const char *remote_buttons;
  const char *streams;
  const cJSON *channels;
  const cJSON *rules;
  const char *version;
  double saved_at;
};

struct backup_rule_link {
  const char *id;
  char uuid[40];
};

enum backup_verdict {
  BACKUP_GOOD,
  BACKUP_NOT_A_BACKUP,
  BACKUP_DAMAGED,
  BACKUP_TOO_NEW,
};

cJSON *backup_build(const struct backup_sources *sources);
enum backup_verdict backup_request_read(const char *text, size_t size, char pin[BACKUP_PIN_TEXT],
  cJSON **backup);
int backup_title_written_by_box(const char *title);
int backup_can_hold_rule(const cJSON *rule, const cJSON *channels);
const char *backup_problem(enum backup_verdict verdict);
char *backup_settings_text(const cJSON *backup, const char *current);
char *backup_channels_text(const cJSON *backup, const char *list);
char *backup_priority_text(const cJSON *backup, const struct backup_rule_link *links, int count);
char *backup_streams_text(const cJSON *backup);
char *backup_remote_keys_text(const cJSON *backup);
char *backup_remote_buttons_text(const cJSON *backup, const cJSON *channels);
const cJSON *backup_channel_match(const cJSON *channel, const cJSON *channels);
cJSON *backup_rule_conf(const cJSON *series, const char *channel_uuid, const char *config_uuid);

#endif

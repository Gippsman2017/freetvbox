#ifndef FREETVBOX_RESET_SETTINGS_H
#define FREETVBOX_RESET_SETTINGS_H

#include <sys/types.h>

#define RESET_PENDING_FILE "reset.pending"
#define RESET_ATTEMPTS 3

enum reset_class {
  RESET_KEPT,
  RESET_CLEARED,
  RESET_REVOKED,
  RESET_REPLACED,
};

struct reset_file {
  const char *path;
  enum reset_class class;
};

const struct reset_file *reset_settings_files(int *count);
int reset_settings_request(const char *data_directory, const char *version);
int reset_settings_pending(const char *data_directory);
int reset_settings_revoke(const char *data_directory);
int reset_settings_finish(const char *data_directory, const char *version);
int reset_settings_take_unfinished(void);
int reset_settings_end_sessions(const char *proc_directory, void (*end)(pid_t pid));

#endif

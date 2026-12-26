#ifndef FREETVBOX_SPLIT_RECORDINGS_H
#define FREETVBOX_SPLIT_RECORDINGS_H

#include <stdint.h>

#define SPLIT_PART_LIMIT 16
#define SPLIT_PATH 512
#define SPLIT_JOINING_FILE "recording.joining"
#define SPLIT_JOURNAL_FILE "joined-parts.txt"

struct split_recording {
  char uuid[40];
  int count;
  char parts[SPLIT_PART_LIMIT][SPLIT_PATH];
};

enum split_join {
  SPLIT_JOINED,
  SPLIT_IN_USE,
  SPLIT_NO_ROOM,
  SPLIT_CLOCKS_DIFFER,
  SPLIT_FAILED,
};

int split_recording_read(const char *entry, const char *recordings_root,
  struct split_recording *out);
enum split_join split_recording_join(const struct split_recording *split,
  const char *data_directory, int64_t *added_ms);
int split_recordings_settle(const char *data_directory);
void split_recordings_start(const char *data_directory, int (*restart_expected)(void));

#endif

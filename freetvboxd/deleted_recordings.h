#ifndef FREETVBOX_DELETED_RECORDINGS_H
#define FREETVBOX_DELETED_RECORDINGS_H

#include <stdint.h>
#include <stdio.h>
#include "ui.h"

#define DELETED_LIMIT 512
#define DELETED_PATH_TEXT 256
#define DELETED_PURGE_TRIES 3
#ifndef DELETED_PURGE_GAP_SECONDS
#define DELETED_PURGE_GAP_SECONDS 10
#endif

enum deleted_stage {
  DELETED_KEPT,
  DELETED_PURGING,
  DELETED_REMOVED,
};

enum purge_origin {
  PURGE_BY_VIEWER,
  PURGE_BY_BOX,
};

enum purge_result {
  PURGE_REMOVED,
  PURGE_REFUSED,
  PURGE_FAILED,
  PURGE_NO_ANSWER,
};

struct deleted_recording {
  char uuid[UI_TEXT];
  char path[DELETED_PATH_TEXT];
  int64_t deleted_at;
  enum deleted_stage stage;
  enum purge_origin origin;
  int restorable;
  int tries;
  int seen;
};

struct deleted_recordings {
  struct deleted_recording entries[DELETED_LIMIT];
  int count;
};

int deleted_recordings_move(struct deleted_recordings *list, const char *uuid, const char *path,
  int64_t now);
int deleted_recordings_restore(struct deleted_recordings *list, const char *uuid);
int deleted_recordings_purge(struct deleted_recordings *list, const char *uuid, const char *path,
  enum purge_origin origin);
const struct deleted_recording *deleted_recordings_next_purge(
  const struct deleted_recordings *list);
void deleted_recordings_note_purge(struct deleted_recordings *list, const char *uuid,
  enum purge_result result);
struct deleted_recording *deleted_recordings_find(struct deleted_recordings *list,
  const char *uuid);
int deleted_recordings_date(struct deleted_recordings *list, int64_t now);
void deleted_recordings_look_again(struct deleted_recordings *list);
void deleted_recordings_forget_removed(struct deleted_recordings *list);
void deleted_recordings_read(struct deleted_recordings *list, FILE *file);
void deleted_recordings_write(const struct deleted_recordings *list, FILE *file);
void deleted_recordings_write_paths(const struct deleted_recordings *list, FILE *file);

#endif

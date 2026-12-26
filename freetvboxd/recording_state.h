#ifndef FREETVBOX_RECORDING_STATE_H
#define FREETVBOX_RECORDING_STATE_H

#include <stddef.h>
#include "ui.h"

struct recording_state_files {
  const char *progress;
  const char *deleted;
  const char *hidden_paths;
  const char *pins;
};

int recording_state_start(const struct recording_state_files *paths);
unsigned recording_state_generation(void);
int recording_state_apply(struct ui_recording *recordings, int count,
  struct ui_recording *deleted_out, int *deleted_count);
void recording_state_key(const struct ui_recording *recording, char *out, size_t size);
void recording_state_note(const char *key, unsigned position_ms, unsigned total_ms,
  int still_recording);
void recording_state_shift(const char *key, unsigned added_ms);
void recording_state_mark(const char *key, int watched);
int recording_state_move_to_deleted(const char *uuid, const char *path);
int recording_state_restore(const char *uuid);
int recording_state_delete_now(const char *uuid, const char *path);
int recording_state_drop_old_episode(const char *uuid, const char *path, int keep_deleted);
int recording_state_auto_delete(const char *uuid, const char *path);
void recording_state_pin(const char *uuid, int pinned);
void recording_state_pin_series(const char *title, int pinned);
int recording_state_gone(const char *uuid);
int recording_state_kept_in_deleted(const char *uuid);
int recording_state_deleting(void);
unsigned recording_state_refusals(void);
char *recording_state_deleted_json(void);
char *recording_state_watched_json(void);
int recording_state_take_problem(char *out, size_t size);
void recording_state_stop(const char *uuid);
void recording_state_protect(const char *uuid, int protected);

#endif

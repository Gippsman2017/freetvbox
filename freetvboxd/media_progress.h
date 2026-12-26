#ifndef FREETVBOX_MEDIA_PROGRESS_H
#define FREETVBOX_MEDIA_PROGRESS_H

#include <stdint.h>

#define MEDIA_PROGRESS_LIMIT 1000
#define MEDIA_REFUSAL_TEXT 24

struct media_progress {
  int position_seconds;
  int length_seconds;
  int finished;
  char refusal[MEDIA_REFUSAL_TEXT];
};

void media_progress_use(const char *path);
int media_progress_find(int64_t bytes, const char *name, struct media_progress *out);
void media_progress_note(int64_t bytes, const char *name, unsigned position_ms,
  unsigned length_ms);
void media_progress_note_finished(int64_t bytes, const char *name, unsigned length_ms);
void media_progress_note_refusal(int64_t bytes, const char *name, const char *refusal);

#endif

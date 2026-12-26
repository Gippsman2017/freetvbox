#ifndef FREETVBOX_CUE_STORE_H
#define FREETVBOX_CUE_STORE_H

#include <stddef.h>
#include <stdint.h>
#include "teletext.h"

#define CUE_LIMIT 2048
#define CUE_CLOCK_HZ 45000
#define CUE_MERGE_TICKS (CUE_CLOCK_HZ * 2 / 5)
#define CUE_STALE_TICKS (CUE_CLOCK_HZ * 10)

struct cue {
  uint32_t pts;
  uint32_t confirmed;
  char text[TELETEXT_CUE_TEXT];
};

struct cue_store {
  struct cue cues[CUE_LIMIT];
  unsigned count;
  unsigned next;
};

void cue_store_clear(struct cue_store *store);
void cue_store_add(struct cue_store *store, uint32_t pts, const char *text);
int cue_store_text_at(const struct cue_store *store, uint32_t pts, char *out, size_t size);

#endif

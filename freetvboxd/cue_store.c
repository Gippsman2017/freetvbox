#include <stdio.h>
#include <string.h>
#include "cue_store.h"

static struct cue *newest(struct cue_store *store);
static const struct cue *cue_back(const struct cue_store *store, unsigned steps);

void cue_store_clear(struct cue_store *store) {
  store->count = 0;
  store->next = 0;
}

void cue_store_add(struct cue_store *store, uint32_t pts, const char *text) {
  struct cue *last = newest(store);
  if (last && !strcmp(last->text, text)) {
    if ((int32_t)(pts - last->confirmed) > 0) last->confirmed = pts;
    return;
  }
  const int32_t since_last = last ? (int32_t)(pts - last->pts) : -1;
  if (last && since_last >= 0 && since_last < CUE_MERGE_TICKS) {
    snprintf(last->text, sizeof last->text, "%s", text);
    last->confirmed = pts;
    return;
  }
  struct cue *cue = &store->cues[store->next];
  cue->pts = pts;
  cue->confirmed = pts;
  snprintf(cue->text, sizeof cue->text, "%s", text);
  store->next = (store->next + 1) % CUE_LIMIT;
  if (store->count < CUE_LIMIT) store->count++;
}

int cue_store_text_at(const struct cue_store *store, uint32_t pts, char *out, size_t size) {
  out[0] = 0;
  for (unsigned steps = 1; steps <= store->count; steps++) {
    const struct cue *cue = cue_back(store, steps);
    if ((int32_t)(pts - cue->pts) < 0) continue;
    if ((int32_t)(pts - cue->confirmed) > CUE_STALE_TICKS) return 0;
    snprintf(out, size, "%s", cue->text);
    return out[0] != 0;
  }
  return 0;
}

static struct cue *newest(struct cue_store *store) {
  if (!store->count) return NULL;
  return &store->cues[(store->next + CUE_LIMIT - 1) % CUE_LIMIT];
}

static const struct cue *cue_back(const struct cue_store *store, unsigned steps) {
  return &store->cues[(store->next + CUE_LIMIT - steps) % CUE_LIMIT];
}

#ifndef FREETVBOX_GUIDE_STORE_H
#define FREETVBOX_GUIDE_STORE_H

#include <stdint.h>
#include "cjson/cJSON.h"
#include "ui.h"

struct guide_builder {
  struct ui_guide *guide;
  int event_capacity;
  uint32_t text_capacity;
};

int guide_builder_init(struct guide_builder *builder);
int guide_builder_add_channel(struct guide_builder *builder, int number, const char *name);
int guide_builder_add_events(struct guide_builder *builder, int channel, const cJSON *entries);
struct ui_guide *guide_builder_finish(struct guide_builder *builder, int live);
void guide_builder_discard(struct guide_builder *builder);
void guide_store_free(struct ui_guide *guide);
int guide_store_save(const struct ui_guide *guide, const char *path);
struct ui_guide *guide_store_load(const char *path, int64_t keep_after);
int64_t guide_history_start(int64_t now);
struct ui_guide *guide_store_with_history(const struct ui_guide *fresh,
  const struct ui_guide *previous, int64_t now, int *carried);

#endif

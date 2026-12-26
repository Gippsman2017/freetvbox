#ifndef FREETVBOX_LINK_RESETS_H
#define FREETVBOX_LINK_RESETS_H

#include <stdint.h>

struct link_resets {
  long count;
  int64_t next_record;
};

int link_resets_note(struct link_resets *resets, const char *record);
int link_resets_read(struct link_resets *resets, int kernel_log);
void link_resets_load(struct link_resets *resets, const char *path);
int link_resets_save(const struct link_resets *resets, const char *path);

#endif

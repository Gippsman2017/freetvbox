#ifndef FREETVBOX_CLASH_MARKS_H
#define FREETVBOX_CLASH_MARKS_H

#include "ui.h"

#define CLASH_MARK_LIMIT UI_SCHEDULE_LIMIT

enum clash_mark {
  CLASH_MARK_SKIP,
  CLASH_MARK_KEEP,
  CLASH_MARK_CHANNEL,
  CLASH_MARK_REPEAT,
  CLASH_MARK_KINDS,
};

struct clash_marks {
  char uuids[CLASH_MARK_KINDS][CLASH_MARK_LIMIT][UI_TEXT];
  int counts[CLASH_MARK_KINDS];
};

void clash_marks_load(const char *path, struct clash_marks *marks);
int clash_marks_save(const char *path, const struct clash_marks *marks);
int clash_marks_has(const struct clash_marks *marks, enum clash_mark kind, const char *uuid);
int clash_marks_set(struct clash_marks *marks, enum clash_mark kind, const char *uuid, int on);

#endif

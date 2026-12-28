#ifndef FREETVBOX_REGION_LISTS_H
#define FREETVBOX_REGION_LISTS_H

#include <stddef.h>
#include "cjson/cJSON.h"
#include "freeview_regions.h"

#define REGION_LISTS_RETRY_SECONDS 120
#define REGION_LISTS_KEEP_SECONDS (7 * 86400)
#define REGION_LISTS_JSON_BYTES (4L * 1024 * 1024)

enum region_lists_box { REGION_BOX_NO_ANSWER, REGION_BOX_SAME, REGION_BOX_CHANGED };

struct region_lists_hooks {
  cJSON *(*tvheadend_get)(const char *path);
  char *(*download)(const char *region, size_t *size);
};

void region_lists_use(const char *directory, const struct region_lists_hooks *hooks);
enum region_lists_box region_lists_read_box(void);
int region_lists_load(void);
int region_lists_incomplete(void);
const struct freeview_channel *region_lists_channels(int *count);
const struct freeview_box_channel *region_lists_box(int *count);
const struct freeview_box_channel *region_lists_numbered(int number, int turn);
const struct freeview_channel *region_lists_listed(const struct freeview_box_channel *wanted);

#endif

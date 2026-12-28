#ifndef FREETVBOX_FREEVIEW_REGIONS_H
#define FREETVBOX_FREEVIEW_REGIONS_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"
#include "freeview.h"

#define FREEVIEW_REGION_LIMIT 64
#define FREEVIEW_CHOICE_LIMIT 3

struct freeview_ids {
  uint16_t onid;
  uint16_t tsid;
  uint16_t sid;
};

struct freeview_region_service {
  struct freeview_ids ids;
  uint64_t regions;
};

struct freeview_box_channel {
  int32_t number;
  struct freeview_ids ids;
  uint16_t spare;
};

struct freeview_choice {
  int count;
  const char *regions[FREEVIEW_CHOICE_LIMIT];
};

extern const int freeview_region_count;
extern const char *const freeview_region_ids[];
extern const int freeview_region_service_count;
extern const struct freeview_region_service freeview_region_services[];

int freeview_read_box(const cJSON *muxes, const cJSON *services, const cJSON *channels,
  struct freeview_box_channel *out, int limit);
void freeview_choose_regions(const struct freeview_box_channel *box, int count,
  struct freeview_choice *out);
const struct freeview_box_channel *freeview_box_numbered(const struct freeview_box_channel *box,
  int count, int number, int turn);
const struct freeview_channel *freeview_listed_channel(const struct freeview_channel *channels,
  int channel_count, const struct freeview_box_channel *box, int box_count,
  const struct freeview_box_channel *wanted);
int freeview_add_channels(struct freeview_channel *channels, int count, int limit,
  const struct freeview_channel *more, int more_count);
int freeview_has_ids(const struct freeview_channel *channel, const struct freeview_ids *ids);
void freeview_format_ids(const struct freeview_ids *ids, char *out, size_t size);

#endif

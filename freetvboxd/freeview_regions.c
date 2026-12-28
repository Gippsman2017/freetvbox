#include <stdio.h>
#include <string.h>
#include "freeview_regions.h"

struct region_scores {
  int shared[FREEVIEW_REGION_LIMIT];
  int same_mux[FREEVIEW_REGION_LIMIT];
  int same_network[FREEVIEW_REGION_LIMIT];
  int listed[FREEVIEW_REGION_LIMIT];
};

static int read_ids(const cJSON *service_uuids, const cJSON *services, const cJSON *muxes,
  struct freeview_ids *out);
static const cJSON *entry_of_uuid(const cJSON *grid, const char *uuid);
static uint16_t id_of(const cJSON *entry, const char *name);
static const char *text_of(const cJSON *entry, const char *name);
static void insert_by_number(struct freeview_box_channel *box, int count,
  struct freeview_box_channel channel);
static void score_regions(const struct freeview_box_channel *box, int count,
  struct region_scores *scores);
static void score_channel(const struct freeview_ids *ids, struct region_scores *scores);
static void add_one_to_each(uint64_t regions, int *scores);
static int best_region(const struct region_scores *scores);
static int beats(const struct region_scores *scores, int region, int best);
static void add_other_regions(const struct freeview_box_channel *box, int count,
  uint64_t covered, struct freeview_choice *out);
static uint64_t regions_listing(const struct freeview_ids *ids);
static int same_ids(const struct freeview_ids *a, const struct freeview_ids *b);
static int parse_ids(const char *triplet, struct freeview_ids *out);
static int box_has(const struct freeview_box_channel *box, int count,
  const struct freeview_channel *channel);

int freeview_read_box(const cJSON *muxes, const cJSON *services, const cJSON *channels,
  struct freeview_box_channel *out, int limit) {
  const cJSON *channel_entries = cJSON_GetObjectItem(channels, "entries");
  const cJSON *service_entries = cJSON_GetObjectItem(services, "entries");
  const cJSON *mux_entries = cJSON_GetObjectItem(muxes, "entries");
  if (!cJSON_IsArray(channel_entries) || !cJSON_IsArray(service_entries) ||
    !cJSON_IsArray(mux_entries)) return -1;
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, channel_entries) {
    if (count == limit) break;
    const cJSON *number = cJSON_GetObjectItem(entry, "number");
    if (!cJSON_IsNumber(number) || number->valueint <= 0) continue;
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    struct freeview_box_channel channel = {.number = number->valueint};
    if (read_ids(cJSON_GetObjectItem(entry, "services"), service_entries, mux_entries,
      &channel.ids)) continue;
    insert_by_number(out, count++, channel);
  }
  return count;
}

void freeview_choose_regions(const struct freeview_box_channel *box, int count,
  struct freeview_choice *out) {
  struct region_scores scores;
  score_regions(box, count, &scores);
  const int best = best_region(&scores);
  memset(out, 0, sizeof *out);
  out->regions[out->count++] = freeview_region_ids[best];
  add_other_regions(box, count, 1ULL << best, out);
}

const struct freeview_box_channel *freeview_box_numbered(const struct freeview_box_channel *box,
  int count, int number, int turn) {
  for (int i = 0; i < count; i++) {
    if (box[i].number == number && !turn--) return &box[i];
  }
  return NULL;
}

const struct freeview_channel *freeview_listed_channel(const struct freeview_channel *channels,
  int channel_count, const struct freeview_box_channel *box, int box_count,
  const struct freeview_box_channel *wanted) {
  for (int i = 0; i < channel_count; i++) {
    if (freeview_has_ids(&channels[i], &wanted->ids)) return &channels[i];
  }
  for (int i = 0; i < channel_count; i++) {
    if (channels[i].lcn != wanted->number) continue;
    if (!box_has(box, box_count, &channels[i])) return &channels[i];
  }
  return NULL;
}

int freeview_add_channels(struct freeview_channel *channels, int count, int limit,
  const struct freeview_channel *more, int more_count) {
  for (int i = 0; i < more_count && count < limit; i++) {
    int known = 0;
    for (int j = 0; j < count && !known; j++) known = !strcmp(channels[j].triplet, more[i].triplet);
    if (!known) channels[count++] = more[i];
  }
  return count;
}

int freeview_has_ids(const struct freeview_channel *channel, const struct freeview_ids *ids) {
  struct freeview_ids own;
  return !parse_ids(channel->triplet, &own) && same_ids(&own, ids);
}

void freeview_format_ids(const struct freeview_ids *ids, char *out, size_t size) {
  snprintf(out, size, "%04X:%04X:%04X", ids->onid, ids->tsid, ids->sid);
}

static int read_ids(const cJSON *service_uuids, const cJSON *services, const cJSON *muxes,
  struct freeview_ids *out) {
  const cJSON *first = cJSON_GetArrayItem(service_uuids, 0);
  if (!cJSON_IsString(first)) return 1;
  const cJSON *service = entry_of_uuid(services, first->valuestring);
  if (!service) return 1;
  const cJSON *mux = entry_of_uuid(muxes, text_of(service, "multiplex_uuid"));
  out->onid = id_of(mux, "onid");
  out->tsid = id_of(mux, "tsid");
  out->sid = id_of(service, "sid");
  return 0;
}

static const cJSON *entry_of_uuid(const cJSON *entries, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (uuid[0] && !strcmp(text_of(entry, "uuid"), uuid)) return entry;
  }
  return NULL;
}

static uint16_t id_of(const cJSON *entry, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(entry, name);
  const int valid = cJSON_IsNumber(item) && item->valueint > 0 && item->valueint <= UINT16_MAX;
  return valid ? (uint16_t)item->valueint : 0;
}

static const char *text_of(const cJSON *entry, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(entry, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static void insert_by_number(struct freeview_box_channel *box, int count,
  struct freeview_box_channel channel) {
  int at = count;
  for (; at > 0 && box[at - 1].number > channel.number; at--) box[at] = box[at - 1];
  box[at] = channel;
}

static void score_regions(const struct freeview_box_channel *box, int count,
  struct region_scores *scores) {
  memset(scores, 0, sizeof *scores);
  for (int s = 0; s < freeview_region_service_count; s++) {
    add_one_to_each(freeview_region_services[s].regions, scores->listed);
  }
  for (int i = 0; i < count; i++) if (box[i].ids.onid) score_channel(&box[i].ids, scores);
}

static void score_channel(const struct freeview_ids *ids, struct region_scores *scores) {
  uint64_t same_network = 0;
  uint64_t same_mux = 0;
  for (int s = 0; s < freeview_region_service_count; s++) {
    const struct freeview_region_service *service = &freeview_region_services[s];
    if (service->ids.onid != ids->onid) continue;
    same_network |= service->regions;
    if (service->ids.tsid == ids->tsid) same_mux |= service->regions;
  }
  add_one_to_each(regions_listing(ids), scores->shared);
  add_one_to_each(same_mux, scores->same_mux);
  add_one_to_each(same_network, scores->same_network);
}

static void add_one_to_each(uint64_t regions, int *scores) {
  for (int region = 0; region < freeview_region_count; region++) {
    scores[region] += (int)(regions >> region & 1);
  }
}

static int best_region(const struct region_scores *scores) {
  int best = 0;
  for (int region = 1; region < freeview_region_count; region++) {
    if (beats(scores, region, best)) best = region;
  }
  return best;
}

static int beats(const struct region_scores *scores, int region, int best) {
  const int shared = scores->shared[region] - scores->shared[best];
  const int same_mux = scores->same_mux[region] - scores->same_mux[best];
  const int same_network = scores->same_network[region] - scores->same_network[best];
  if (shared) return shared > 0;
  if (same_mux) return same_mux > 0;
  if (same_network) return same_network > 0;
  return scores->shared[region] && scores->listed[region] > scores->listed[best];
}

static void add_other_regions(const struct freeview_box_channel *box, int count,
  uint64_t covered, struct freeview_choice *out) {
  while (out->count < FREEVIEW_CHOICE_LIMIT) {
    int shared[FREEVIEW_REGION_LIMIT] = {0};
    int best = 0;
    for (int i = 0; i < count; i++) {
      const uint64_t regions = regions_listing(&box[i].ids);
      if (!(regions & covered)) add_one_to_each(regions, shared);
    }
    for (int region = 1; region < freeview_region_count; region++) {
      if (shared[region] > shared[best]) best = region;
    }
    if (!shared[best]) return;
    out->regions[out->count++] = freeview_region_ids[best];
    covered |= 1ULL << best;
  }
}

static uint64_t regions_listing(const struct freeview_ids *ids) {
  for (int s = 0; s < freeview_region_service_count; s++) {
    if (same_ids(&freeview_region_services[s].ids, ids)) return freeview_region_services[s].regions;
  }
  return 0;
}

static int same_ids(const struct freeview_ids *a, const struct freeview_ids *b) {
  return a->onid == b->onid && a->tsid == b->tsid && a->sid == b->sid;
}

static int parse_ids(const char *triplet, struct freeview_ids *out) {
  unsigned onid = 0;
  unsigned tsid = 0;
  unsigned sid = 0;
  char rest = 0;
  if (sscanf(triplet, "%4x:%4x:%4x%c", &onid, &tsid, &sid, &rest) != 3) return 1;
  out->onid = (uint16_t)onid;
  out->tsid = (uint16_t)tsid;
  out->sid = (uint16_t)sid;
  return 0;
}

static int box_has(const struct freeview_box_channel *box, int count,
  const struct freeview_channel *channel) {
  for (int i = 0; i < count; i++) if (freeview_has_ids(channel, &box[i].ids)) return 1;
  return 0;
}

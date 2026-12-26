#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recording_clash.h"

#define NETWORK_LIMIT (CLASH_ENTRY_LIMIT + 1)

struct network {
  const char *mux;
  int best_rank;
  int64_t latest_start;
  int protected_now;
  int kept;
};

struct ordered_start {
  int64_t start;
  int index;
};

static int compare_starts(const void *a, const void *b);
static int active_at(const struct clash_entry *entry, int64_t moment);
static int gather_networks(const struct clash_entry *entries, int count, int64_t moment,
  struct network *networks);
static int find_network(const struct network *networks, int count, const char *mux);
static int pick_loser(const struct network *networks, int count);
static int loses_to(const struct network *candidate, const struct network *current);
static int resolve_moment(struct clash_entry *entries, int count, int tuners, int64_t moment,
  struct ui_clash *clash);
static void describe_clash(const struct clash_entry *entries, int count, int64_t moment,
  int tuners, struct ui_clash *clash);
static void add_show(struct ui_clash_network *network, const char *title);
static void merge_clash(struct ui_clash *into, const struct ui_clash *found);
static void mark_network_skipped(struct ui_clash *clash, const char *name);
static void join_clash(struct clash_entry *entries, int count, int64_t moment, int clash_number);

int recording_clash_check(struct clash_entry *entries, int count, int tuners,
  struct ui_clash *clashes, int clash_limit) {
  struct ordered_start *order = malloc(sizeof *order * (size_t)(count ? count : 1));
  if (!order) return 0;
  for (int i = 0; i < count; i++) {
    entries[i].skipped = 0;
    entries[i].clash = 0;
    order[i] = (struct ordered_start){entries[i].start, i};
  }
  qsort(order, (size_t)count, sizeof order[0], compare_starts);
  int clash_count = 0;
  for (int i = 0; i < count; i++) {
    const int64_t moment = order[i].start;
    struct ui_clash found;
    if (!resolve_moment(entries, count, tuners, moment, &found)) continue;
    const int continues = clash_count && clash_count <= clash_limit &&
      moment < clashes[clash_count - 1].stop;
    if (continues) merge_clash(&clashes[clash_count - 1], &found);
    else if (clash_count < clash_limit) clashes[clash_count] = found;
    if (!continues) clash_count++;
    join_clash(entries, count, moment, clash_count <= clash_limit ? clash_count : 0);
  }
  free(order);
  return clash_count < clash_limit ? clash_count : clash_limit;
}

int recording_clash_add(struct clash_entry *entries, int count, int tuners,
  struct clash_addition *addition) {
  memset(addition, 0, sizeof *addition);
  char *skipped_before = malloc((size_t)count);
  struct ui_clash *clashes = calloc(UI_CLASH_LIMIT, sizeof *clashes);
  const int ready = skipped_before && clashes;
  for (int i = 0; ready && i < count; i++) skipped_before[i] = (char)entries[i].skipped;
  if (ready) recording_clash_check(entries, count, tuners, clashes, UI_CLASH_LIMIT);
  for (int i = 0; ready && i < count && addition->skipped_count < CLASH_ADDED_SKIPS; i++) {
    if (!entries[i].skipped || skipped_before[i]) continue;
    addition->skipped[addition->skipped_count++] = i;
  }
  const int clash = addition->skipped_count ? entries[addition->skipped[0]].clash : 0;
  if (addition->skipped_count) {
    addition->networks = clash ? clashes[clash - 1].network_count : tuners + 1;
  }
  free(clashes);
  free(skipped_before);
  return ready;
}

int recording_clash_networks_at(const struct clash_entry *entries, int count, int64_t moment) {
  struct network networks[NETWORK_LIMIT];
  return gather_networks(entries, count, moment, networks);
}

int recording_clash_first_live(const struct clash_entry *entries, int count, int64_t now,
  int lead_seconds, int tuners_for_recordings) {
  int first = -1;
  for (int i = 0; i < count; i++) {
    const struct clash_entry *entry = &entries[i];
    if (entry->skipped || entry->recording_now) continue;
    if (entry->start < now || entry->start > now + lead_seconds) continue;
    const int networks = recording_clash_networks_at(entries, count, entry->start);
    if (networks <= tuners_for_recordings) continue;
    if (first < 0 || entry->start < entries[first].start) first = i;
  }
  return first;
}

static int compare_starts(const void *a, const void *b) {
  const struct ordered_start *left = a;
  const struct ordered_start *right = b;
  if (left->start != right->start) return left->start < right->start ? -1 : 1;
  return left->index - right->index;
}

static int active_at(const struct clash_entry *entry, int64_t moment) {
  return !entry->skipped && entry->start <= moment && moment < entry->stop;
}

static int gather_networks(const struct clash_entry *entries, int count, int64_t moment,
  struct network *networks) {
  int network_count = 0;
  for (int i = 0; i < count; i++) {
    const struct clash_entry *entry = &entries[i];
    if (!active_at(entry, moment)) continue;
    int at = find_network(networks, network_count, entry->mux);
    if (at < 0) {
      at = network_count++;
      networks[at] = (struct network){entry->mux, entry->rank, entry->start, 0, 0};
    }
    struct network *network = &networks[at];
    if (entry->rank < network->best_rank) network->best_rank = entry->rank;
    if (entry->start > network->latest_start) network->latest_start = entry->start;
    network->protected_now |= entry->recording_now;
    network->kept |= entry->kept;
  }
  return network_count;
}

static int find_network(const struct network *networks, int count, const char *mux) {
  for (int i = 0; i < count; i++) if (!strcmp(networks[i].mux, mux)) return i;
  return -1;
}

static int pick_loser(const struct network *networks, int count) {
  int loser = -1;
  for (int pass = 0; pass < 2 && loser < 0; pass++) {
    for (int i = 0; i < count; i++) {
      if (networks[i].protected_now || (!pass && networks[i].kept)) continue;
      if (loser < 0 || loses_to(&networks[i], &networks[loser])) loser = i;
    }
  }
  return loser;
}

static int loses_to(const struct network *candidate, const struct network *current) {
  if (candidate->best_rank != current->best_rank) return candidate->best_rank > current->best_rank;
  if (candidate->latest_start != current->latest_start) {
    return candidate->latest_start > current->latest_start;
  }
  return strcmp(candidate->mux, current->mux) > 0;
}

static int resolve_moment(struct clash_entry *entries, int count, int tuners, int64_t moment,
  struct ui_clash *clash) {
  struct network networks[NETWORK_LIMIT];
  int network_count = gather_networks(entries, count, moment, networks);
  if (network_count <= tuners) return 0;
  describe_clash(entries, count, moment, tuners, clash);
  while (network_count > tuners) {
    const int loser = pick_loser(networks, network_count);
    if (loser < 0) break;
    char mux[UI_TEXT];
    snprintf(mux, sizeof mux, "%s", networks[loser].mux);
    for (int i = 0; i < count; i++) {
      if (!active_at(&entries[i], moment) || strcmp(entries[i].mux, mux)) continue;
      entries[i].skipped = 1;
      mark_network_skipped(clash, entries[i].network);
    }
    network_count = gather_networks(entries, count, moment, networks);
  }
  return 1;
}

static void describe_clash(const struct clash_entry *entries, int count, int64_t moment,
  int tuners, struct ui_clash *clash) {
  memset(clash, 0, sizeof *clash);
  clash->start = moment;
  clash->stop = INT64_MAX;
  clash->tuners = tuners;
  for (int i = 0; i < count; i++) {
    const struct clash_entry *entry = &entries[i];
    if (!active_at(entry, moment)) continue;
    if (entry->stop < clash->stop) clash->stop = entry->stop;
    int at = 0;
    while (at < clash->network_count && strcmp(clash->networks[at].name, entry->network)) at++;
    if (at == clash->network_count) {
      if (at == UI_CLASH_NETWORKS) continue;
      clash->network_count++;
      snprintf(clash->networks[at].name, sizeof clash->networks[at].name, "%s", entry->network);
      snprintf(clash->networks[at].uuid, sizeof clash->networks[at].uuid, "%s", entry->uuid);
    }
    add_show(&clash->networks[at], entry->title);
  }
}

static void add_show(struct ui_clash_network *network, const char *title) {
  if (!title[0] || strstr(network->shows, title)) return;
  const size_t used = strlen(network->shows);
  snprintf(network->shows + used, sizeof network->shows - used, "%s%s", used ? ", " : "", title);
}

static void merge_clash(struct ui_clash *into, const struct ui_clash *found) {
  for (int i = 0; i < found->network_count; i++) {
    const struct ui_clash_network *network = &found->networks[i];
    int at = 0;
    while (at < into->network_count && strcmp(into->networks[at].name, network->name)) at++;
    if (at == into->network_count) {
      if (at == UI_CLASH_NETWORKS) continue;
      into->networks[into->network_count++] = *network;
      continue;
    }
    add_show(&into->networks[at], network->shows);
    into->networks[at].skipped |= network->skipped;
  }
  if (found->stop > into->stop) into->stop = found->stop;
}

static void mark_network_skipped(struct ui_clash *clash, const char *name) {
  for (int i = 0; i < clash->network_count; i++) {
    if (!strcmp(clash->networks[i].name, name)) clash->networks[i].skipped = 1;
  }
}

static void join_clash(struct clash_entry *entries, int count, int64_t moment, int clash_number) {
  for (int i = 0; i < count; i++) {
    struct clash_entry *entry = &entries[i];
    const int involved = entry->start <= moment && moment < entry->stop;
    if (involved && !entry->clash) entry->clash = clash_number;
  }
}

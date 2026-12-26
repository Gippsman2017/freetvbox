#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "guide_one_off.h"
#include "guide_store.h"
#include "tvh.h"

#define EVENT_LIMIT 24000
#define TEXT_LIMIT (4 * 1024 * 1024)
#define FIRST_EVENT_CAPACITY 4096
#define FIRST_TEXT_CAPACITY (512 * 1024)
#define TITLE_LIMIT 120
#define SUBTITLE_LIMIT 300
#define DESCRIPTION_LIMIT 600
#define CACHE_MAGIC "FTVG"
#define CACHE_VERSION 2
#define ADVICE_TEXT_LIMIT 1024
#define JOIN_GAP_SECONDS 600

struct history_window {
  const struct ui_guide *fresh;
  const struct ui_guide_channel *fresh_channel;
  int64_t keep_after;
  int64_t fresh_start;
  int64_t fresh_stop;
  int events_left;
  uint32_t text_left;
};

struct cache_header {
  char magic[4];
  uint32_t version;
  int32_t channel_count;
  int32_t event_count;
  uint32_t text_size;
};

static int add_event(struct guide_builder *builder, int channel, const cJSON *entry,
  int is_one_off);
static int grow_events(struct guide_builder *builder);
static uint32_t pool_text(struct guide_builder *builder, const char *text, size_t limit);
static size_t utf8_cut(const char *text, size_t limit);
static int compare_events(const void *a, const void *b);
static void drop_overlaps(struct ui_guide *guide, struct ui_guide_channel *channel);
static void join_short_gaps(struct ui_guide *guide, const struct ui_guide_channel *channel);
static int write_cache(const struct ui_guide *guide, FILE *file);
static int read_exact(FILE *file, void *data, size_t size);
static int cache_valid(struct ui_guide *guide);
static void drop_ended(struct ui_guide *guide, int64_t keep_after);
static const struct ui_guide_channel *channel_numbered(const struct ui_guide *guide, int number);
static void cover_fresh(struct history_window *window, const struct ui_guide *fresh,
  const struct ui_guide_channel *channel);
static int carry_uncovered(struct guide_builder *builder, int channel,
  const struct ui_guide *previous, struct history_window *window);
static int uncovered_part(const struct ui_guide_event *event, const struct history_window *window,
  struct ui_guide_event *part);
static int shown_fresh(const struct ui_guide *previous, const struct ui_guide_event *event,
  const struct history_window *window);
static int same_programme(const struct ui_guide *previous, const struct ui_guide_event *event,
  const struct ui_guide *fresh, const struct ui_guide_event *fresh_event);
static int copy_fresh(struct guide_builder *builder, int channel, const struct ui_guide *fresh,
  const struct ui_guide_channel *source);
static int copy_event(struct guide_builder *builder, int channel, const struct ui_guide *source,
  const struct ui_guide_event *event);
static uint32_t event_text_size(const struct ui_guide *guide, const struct ui_guide_event *event);
static const char *pooled_text(const struct ui_guide *guide, uint32_t offset);
static void finish_channel(struct guide_builder *builder, int channel);

int guide_builder_init(struct guide_builder *builder) {
  memset(builder, 0, sizeof *builder);
  builder->guide = calloc(1, sizeof *builder->guide);
  if (!builder->guide) return 1;
  builder->guide->events = malloc(sizeof builder->guide->events[0] * FIRST_EVENT_CAPACITY);
  builder->guide->text = malloc(FIRST_TEXT_CAPACITY);
  if (!builder->guide->events || !builder->guide->text) {
    guide_builder_discard(builder);
    return 1;
  }
  builder->event_capacity = FIRST_EVENT_CAPACITY;
  builder->text_capacity = FIRST_TEXT_CAPACITY;
  builder->guide->text[0] = 0;
  builder->guide->text_size = 1;
  return 0;
}

int guide_builder_add_channel(struct guide_builder *builder, int number, const char *name) {
  struct ui_guide *guide = builder->guide;
  if (guide->channel_count == UI_GUIDE_CHANNELS) return -1;
  struct ui_guide_channel *channel = &guide->channels[guide->channel_count];
  channel->number = number;
  snprintf(channel->name, sizeof channel->name, "%s", name);
  channel->first_event = guide->event_count;
  channel->event_count = 0;
  return guide->channel_count++;
}

int guide_builder_add_events(struct guide_builder *builder, int channel, const cJSON *entries) {
  struct guide_airing *airings = NULL;
  const int count = guide_airings_read(entries, &airings);
  int added = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    const int is_one_off = added < count && guide_is_one_off(airings, count, added);
    if (add_event(builder, channel, entry, is_one_off)) break;
    added++;
  }
  free(airings);
  finish_channel(builder, channel);
  return added;
}

int64_t guide_history_start(int64_t now) {
  const time_t moment = (time_t)now;
  struct tm local;
  localtime_r(&moment, &local);
  local.tm_mday -= 1;
  local.tm_hour = 0;
  local.tm_min = 0;
  local.tm_sec = 0;
  local.tm_isdst = -1;
  return (int64_t)mktime(&local);
}

struct ui_guide *guide_store_with_history(const struct ui_guide *fresh,
  const struct ui_guide *previous, int64_t now, int *carried) {
  *carried = 0;
  if (!previous || !fresh->event_count) return NULL;
  struct guide_builder builder;
  if (guide_builder_init(&builder)) return NULL;
  struct history_window window = {
    fresh, NULL, guide_history_start(now), INT64_MAX, INT64_MAX, EVENT_LIMIT - fresh->event_count,
    TEXT_LIMIT - fresh->text_size,
  };
  for (int i = 0; i < fresh->channel_count; i++) {
    const struct ui_guide_channel *source = &fresh->channels[i];
    const int channel = guide_builder_add_channel(&builder, source->number, source->name);
    cover_fresh(&window, fresh, source);
    *carried += carry_uncovered(&builder, channel, previous, &window);
    if (copy_fresh(&builder, channel, fresh, source)) {
      guide_builder_discard(&builder);
      return NULL;
    }
    finish_channel(&builder, channel);
  }
  return guide_builder_finish(&builder, fresh->live);
}

struct ui_guide *guide_builder_finish(struct guide_builder *builder, int live) {
  struct ui_guide *guide = builder->guide;
  builder->guide = NULL;
  guide->live = live;
  return guide;
}

void guide_builder_discard(struct guide_builder *builder) {
  guide_store_free(builder->guide);
  builder->guide = NULL;
}

void guide_store_free(struct ui_guide *guide) {
  if (!guide) return;
  free(guide->events);
  free(guide->text);
  free(guide);
}

int guide_store_save(const struct ui_guide *guide, const char *path) {
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return 1;
  const int failed = write_cache(guide, file);
  const int synced = fflush(file) == 0 && fsync(fileno(file)) == 0;
  if (fclose(file) || failed || !synced) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, path) != 0;
}

struct ui_guide *guide_store_load(const char *path, int64_t keep_after) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  struct cache_header header;
  struct ui_guide *guide = calloc(1, sizeof *guide);
  const int header_ok = guide && !read_exact(file, &header, sizeof header) &&
    !memcmp(header.magic, CACHE_MAGIC, 4) && header.version == CACHE_VERSION &&
    header.channel_count >= 0 && header.channel_count <= UI_GUIDE_CHANNELS &&
    header.event_count >= 0 && header.event_count <= EVENT_LIMIT &&
    header.text_size >= 1 && header.text_size <= TEXT_LIMIT;
  if (header_ok) {
    guide->channel_count = header.channel_count;
    guide->event_count = header.event_count;
    guide->text_size = header.text_size;
    guide->events = malloc(sizeof guide->events[0] * (size_t)(header.event_count + 1));
    guide->text = malloc(header.text_size);
  }
  const int body_ok = header_ok && guide->events && guide->text &&
    !read_exact(file, guide->channels, sizeof guide->channels[0] * (size_t)guide->channel_count) &&
    !read_exact(file, guide->events, sizeof guide->events[0] * (size_t)guide->event_count) &&
    !read_exact(file, guide->text, guide->text_size);
  fclose(file);
  if (!body_ok || !cache_valid(guide)) {
    guide_store_free(guide);
    return NULL;
  }
  drop_ended(guide, keep_after);
  guide->live = 0;
  return guide;
}

static int add_event(struct guide_builder *builder, int channel, const cJSON *entry,
  int is_one_off) {
  struct ui_guide *guide = builder->guide;
  if (guide->event_count == builder->event_capacity && grow_events(builder)) return 1;
  const int64_t start = (int64_t)tvh_number(entry, "start");
  const int64_t stop = (int64_t)tvh_number(entry, "stop");
  const uint32_t id = (uint32_t)tvh_number(entry, "eventId");
  if (!id || stop <= start) return 0;
  const char *described = tvh_string(entry, "description");
  if (!described[0]) described = tvh_string(entry, "summary");
  char subtitle[ADVICE_TEXT_LIMIT];
  char description[ADVICE_TEXT_LIMIT];
  snprintf(subtitle, sizeof subtitle, "%s", tvh_string(entry, "subtitle"));
  snprintf(description, sizeof description, "%s", described);
  const unsigned advice = ui_advice_take(subtitle) | ui_advice_take(description);
  struct ui_guide_event *event = &guide->events[guide->event_count];
  memset(event, 0, sizeof *event);
  event->start = start;
  event->stop = stop;
  event->id = id;
  event->channel = (uint16_t)channel;
  event->flags = (tvh_string(entry, "serieslinkUri")[0] ? UI_GUIDE_HAS_SERIES : 0) |
    (is_one_off ? UI_GUIDE_ONE_OFF : 0);
  event->rating = (uint8_t)ui_rating_from_age((int)tvh_number(entry, "ageRating"));
  event->advice = (uint8_t)advice;
  event->title = pool_text(builder, tvh_string(entry, "title"), TITLE_LIMIT);
  event->subtitle = pool_text(builder, subtitle, SUBTITLE_LIMIT);
  event->description = pool_text(builder, description, DESCRIPTION_LIMIT);
  guide->event_count++;
  guide->channels[channel].event_count++;
  return 0;
}

static int grow_events(struct guide_builder *builder) {
  if (builder->event_capacity >= EVENT_LIMIT) return 1;
  int capacity = builder->event_capacity * 2;
  if (capacity > EVENT_LIMIT) capacity = EVENT_LIMIT;
  struct ui_guide_event *grown = realloc(builder->guide->events,
    sizeof grown[0] * (size_t)capacity);
  if (!grown) return 1;
  builder->guide->events = grown;
  builder->event_capacity = capacity;
  return 0;
}

static uint32_t pool_text(struct guide_builder *builder, const char *text, size_t limit) {
  struct ui_guide *guide = builder->guide;
  while (*text == ' ') text++;
  size_t length = utf8_cut(text, limit);
  while (length && text[length - 1] == ' ') length--;
  if (!length) return 0;
  const uint32_t needed = guide->text_size + (uint32_t)length + 1;
  if (needed > TEXT_LIMIT) return 0;
  if (needed > builder->text_capacity) {
    uint32_t capacity = builder->text_capacity * 2;
    while (capacity < needed) capacity *= 2;
    if (capacity > TEXT_LIMIT) capacity = TEXT_LIMIT;
    char *grown = realloc(guide->text, capacity);
    if (!grown) return 0;
    guide->text = grown;
    builder->text_capacity = capacity;
  }
  const uint32_t offset = guide->text_size;
  memcpy(guide->text + offset, text, length);
  guide->text[offset + length] = 0;
  guide->text_size = needed;
  return offset;
}

static size_t utf8_cut(const char *text, size_t limit) {
  size_t length = strlen(text);
  if (length <= limit) return length;
  length = limit;
  while (length && ((unsigned char)text[length] & 0xc0) == 0x80) length--;
  return length;
}

static int compare_events(const void *a, const void *b) {
  const int64_t left = ((const struct ui_guide_event *)a)->start;
  const int64_t right = ((const struct ui_guide_event *)b)->start;
  return left < right ? -1 : left > right;
}

static void drop_overlaps(struct ui_guide *guide, struct ui_guide_channel *channel) {
  struct ui_guide_event *events = guide->events + channel->first_event;
  int kept = 0;
  for (int i = 0; i < channel->event_count; i++) {
    if (kept && events[i].start < events[kept - 1].stop) continue;
    events[kept++] = events[i];
  }
  guide->event_count -= channel->event_count - kept;
  channel->event_count = kept;
}

static void join_short_gaps(struct ui_guide *guide, const struct ui_guide_channel *channel) {
  struct ui_guide_event *events = guide->events + channel->first_event;
  for (int i = 1; i < channel->event_count; i++) {
    const int64_t gap = events[i].start - events[i - 1].stop;
    if (gap > 0 && gap <= JOIN_GAP_SECONDS) events[i - 1].stop = events[i].start;
  }
}

static int write_cache(const struct ui_guide *guide, FILE *file) {
  struct cache_header header = {{0}, CACHE_VERSION, guide->channel_count, guide->event_count,
    guide->text_size};
  memcpy(header.magic, CACHE_MAGIC, 4);
  const size_t channels = (size_t)guide->channel_count;
  const size_t events = (size_t)guide->event_count;
  return fwrite(&header, sizeof header, 1, file) != 1 ||
    (channels && fwrite(guide->channels, sizeof guide->channels[0], channels, file) != channels) ||
    (events && fwrite(guide->events, sizeof guide->events[0], events, file) != events) ||
    fwrite(guide->text, 1, guide->text_size, file) != guide->text_size;
}

static int read_exact(FILE *file, void *data, size_t size) {
  return size && fread(data, 1, size, file) != size;
}

static int cache_valid(struct ui_guide *guide) {
  if (guide->text[0] || guide->text[guide->text_size - 1]) return 0;
  int expected_first = 0;
  for (int i = 0; i < guide->channel_count; i++) {
    struct ui_guide_channel *channel = &guide->channels[i];
    channel->name[sizeof channel->name - 1] = 0;
    if (channel->first_event != expected_first || channel->event_count < 0) return 0;
    expected_first += channel->event_count;
  }
  if (expected_first != guide->event_count) return 0;
  for (int i = 0; i < guide->event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    if (event->channel >= guide->channel_count) return 0;
    if (event->title >= guide->text_size || event->subtitle >= guide->text_size) return 0;
    if (event->description >= guide->text_size) return 0;
  }
  return 1;
}

static void drop_ended(struct ui_guide *guide, int64_t keep_after) {
  int kept = 0;
  for (int i = 0; i < guide->channel_count; i++) {
    struct ui_guide_channel *channel = &guide->channels[i];
    const int first = channel->first_event;
    const int count = channel->event_count;
    channel->first_event = kept;
    channel->event_count = 0;
    for (int j = first; j < first + count; j++) {
      if (guide->events[j].stop <= keep_after) continue;
      guide->events[kept++] = guide->events[j];
      channel->event_count++;
    }
  }
  guide->event_count = kept;
}

static const struct ui_guide_channel *channel_numbered(const struct ui_guide *guide, int number) {
  for (int i = 0; i < guide->channel_count; i++) {
    if (guide->channels[i].number == number) return &guide->channels[i];
  }
  return NULL;
}

static void cover_fresh(struct history_window *window, const struct ui_guide *fresh,
  const struct ui_guide_channel *channel) {
  window->fresh_channel = channel;
  window->fresh_start = INT64_MAX;
  window->fresh_stop = INT64_MAX;
  if (!channel->event_count) return;
  const int last = channel->first_event + channel->event_count - 1;
  window->fresh_start = fresh->events[channel->first_event].start;
  window->fresh_stop = fresh->events[last].stop;
}

static int carry_uncovered(struct guide_builder *builder, int channel,
  const struct ui_guide *previous, struct history_window *window) {
  const int number = builder->guide->channels[channel].number;
  const struct ui_guide_channel *source = channel_numbered(previous, number);
  if (!source) return 0;
  int carried = 0;
  for (int i = source->first_event; i < source->first_event + source->event_count; i++) {
    struct ui_guide_event part;
    if (!uncovered_part(&previous->events[i], window, &part)) continue;
    if (shown_fresh(previous, &previous->events[i], window)) continue;
    const uint32_t text = event_text_size(previous, &part);
    if (!window->events_left || text > window->text_left) break;
    if (copy_event(builder, channel, previous, &part)) break;
    window->events_left--;
    window->text_left -= text;
    carried++;
  }
  return carried;
}

static int uncovered_part(const struct ui_guide_event *event, const struct history_window *window,
  struct ui_guide_event *part) {
  *part = *event;
  if (event->stop <= window->keep_after) return 0;
  if (event->start >= window->fresh_stop) return 1;
  if (event->start >= window->fresh_start) return 0;
  if (part->stop > window->fresh_start) part->stop = window->fresh_start;
  return 1;
}

static int shown_fresh(const struct ui_guide *previous, const struct ui_guide_event *event,
  const struct history_window *window) {
  const struct ui_guide_channel *channel = window->fresh_channel;
  for (int i = channel->first_event; i < channel->first_event + channel->event_count; i++) {
    if (same_programme(previous, event, window->fresh, &window->fresh->events[i])) return 1;
  }
  return 0;
}

static int same_programme(const struct ui_guide *previous, const struct ui_guide_event *event,
  const struct ui_guide *fresh, const struct ui_guide_event *fresh_event) {
  if (event->id == fresh_event->id) return 1;
  const int overlap = event->start < fresh_event->stop && fresh_event->start < event->stop;
  if (!overlap) return 0;
  return !strcmp(pooled_text(previous, event->title), pooled_text(fresh, fresh_event->title));
}

static int copy_fresh(struct guide_builder *builder, int channel, const struct ui_guide *fresh,
  const struct ui_guide_channel *source) {
  for (int i = source->first_event; i < source->first_event + source->event_count; i++) {
    if (copy_event(builder, channel, fresh, &fresh->events[i])) return 1;
  }
  return 0;
}

static int copy_event(struct guide_builder *builder, int channel, const struct ui_guide *source,
  const struct ui_guide_event *event) {
  struct ui_guide *guide = builder->guide;
  if (guide->event_count == builder->event_capacity && grow_events(builder)) return 1;
  struct ui_guide_event *copy = &guide->events[guide->event_count];
  *copy = *event;
  copy->channel = (uint16_t)channel;
  copy->title = pool_text(builder, pooled_text(source, event->title), TITLE_LIMIT);
  copy->subtitle = pool_text(builder, pooled_text(source, event->subtitle), SUBTITLE_LIMIT);
  copy->description = pool_text(builder, pooled_text(source, event->description),
    DESCRIPTION_LIMIT);
  guide->event_count++;
  guide->channels[channel].event_count++;
  return 0;
}

static uint32_t event_text_size(const struct ui_guide *guide, const struct ui_guide_event *event) {
  const size_t title = strlen(pooled_text(guide, event->title));
  const size_t subtitle = strlen(pooled_text(guide, event->subtitle));
  const size_t description = strlen(pooled_text(guide, event->description));
  return (uint32_t)(title + subtitle + description + 3);
}

static const char *pooled_text(const struct ui_guide *guide, uint32_t offset) {
  return offset && offset < guide->text_size ? guide->text + offset : "";
}

static void finish_channel(struct guide_builder *builder, int channel) {
  struct ui_guide_channel *info = &builder->guide->channels[channel];
  qsort(builder->guide->events + info->first_event, (size_t)info->event_count,
    sizeof builder->guide->events[0], compare_events);
  drop_overlaps(builder->guide, info);
  join_short_gaps(builder->guide, info);
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "guide_store.h"
#include "tvh.h"

#define CHANNEL_TEN 10
#define CHANNEL_SEVEN 7
#define CHANNEL_NINE 9

struct programme {
  int hour;
  int minute;
  int end_hour;
  int end_minute;
  const char *title;
};

struct listing {
  int number;
  const struct programme *programmes;
  int count;
};

static int failures;

static int64_t at(int hour, int minute);
static struct ui_guide *guide_of(const struct listing *listings, int count);
static void add_listing(struct guide_builder *builder, const struct listing *listing);
static cJSON *entry_of(const struct programme *programme, uint32_t id);
static uint32_t id_of(int number, const char *title);
static int count_titled(const struct ui_guide *guide, int number, const char *title);
static struct ui_guide *merged(const struct ui_guide *fresh, const struct ui_guide *previous,
  int64_t now);
static const struct ui_guide_channel *channel_numbered(const struct ui_guide *guide, int number);
static const struct ui_guide_event *event_titled(const struct ui_guide *guide, int number,
  const char *title);
static void expect(int condition, const char *test, const char *what);
static void expect_kept(const struct ui_guide *guide, int number, const char *title,
  const char *test);
static void expect_span(const struct ui_guide *guide, int number, const char *title,
  int64_t start, int64_t stop, const char *test);

static const struct programme evening_ten[] = {
  {16, 0, 17, 0, "Bluey"},
  {17, 0, 18, 30, "10 News"},
  {18, 30, 19, 0, "The Project"},
  {19, 0, 20, 0, "MasterChef"},
};

static const struct programme evening_seven[] = {
  {17, 0, 18, 0, "7 News"},
  {18, 0, 19, 0, "Home and Away"},
};

static const struct programme ten_from_half_past_six[] = {
  {18, 30, 19, 0, "The Project"},
  {19, 0, 20, 0, "MasterChef"},
};

static const struct programme ten_news_ran_early[] = {
  {18, 28, 19, 0, "The Project"},
  {19, 0, 20, 0, "MasterChef"},
};

static const struct programme ten_project_moved[] = {
  {18, 35, 19, 5, "The Project"},
  {19, 5, 20, 0, "MasterChef"},
};

static const struct programme ten_now_and_next[] = {
  {17, 0, 18, 30, "10 News"},
  {18, 30, 19, 0, "The Project"},
};

static const struct programme nine_saved_at_different_refreshes[] = {
  {19, 0, 19, 31, "A Current Affair"},
  {19, 33, 20, 33, "Great Getaways"},
  {21, 0, 22, 0, "Late News"},
};

static const struct programme nine_now[] = {
  {22, 0, 23, 0, "Love Island"},
};

static void test_short_gaps_between_past_programmes_close(void) {
  const char *test = "short gap between past programmes";
  const struct listing previous_listings[] = {{CHANNEL_NINE, nine_saved_at_different_refreshes, 3}};
  const struct listing fresh_listings[] = {{CHANNEL_NINE, nine_now, 1}};
  struct ui_guide *previous = guide_of(previous_listings, 1);
  struct ui_guide *fresh = guide_of(fresh_listings, 1);
  struct ui_guide *result = merged(fresh, previous, at(22, 10));
  expect_span(result, CHANNEL_NINE, "A Current Affair", at(19, 0), at(19, 33), test);
  expect_span(result, CHANNEL_NINE, "Great Getaways", at(19, 33), at(20, 33), test);
  expect_span(result, CHANNEL_NINE, "Late News", at(21, 0), at(22, 0), test);
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

static void test_channel_without_fresh_events_keeps_airing_programme(void) {
  const char *test = "no fresh events";
  const struct listing previous_listings[] = {
    {CHANNEL_TEN, evening_ten, 4}, {CHANNEL_SEVEN, evening_seven, 2},
  };
  const struct listing fresh_listings[] = {
    {CHANNEL_TEN, NULL, 0}, {CHANNEL_SEVEN, evening_seven, 2},
  };
  struct ui_guide *previous = guide_of(previous_listings, 2);
  struct ui_guide *fresh = guide_of(fresh_listings, 2);
  struct ui_guide *result = merged(fresh, previous, at(17, 40));
  expect_kept(result, CHANNEL_TEN, "Bluey", test);
  expect_kept(result, CHANNEL_TEN, "10 News", test);
  expect_kept(result, CHANNEL_TEN, "The Project", test);
  expect_kept(result, CHANNEL_TEN, "MasterChef", test);
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

static void test_fresh_starting_later_keeps_airing_programme(void) {
  const char *test = "fresh starts later";
  const struct listing previous_listings[] = {{CHANNEL_TEN, evening_ten, 4}};
  const struct listing fresh_listings[] = {{CHANNEL_TEN, ten_from_half_past_six, 2}};
  struct ui_guide *previous = guide_of(previous_listings, 1);
  struct ui_guide *fresh = guide_of(fresh_listings, 1);
  struct ui_guide *result = merged(fresh, previous, at(18, 10));
  expect_kept(result, CHANNEL_TEN, "10 News", test);
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

static void test_partial_then_full_refresh_keeps_history(void) {
  const char *test = "reboot then full refresh";
  const struct listing cached_listings[] = {
    {CHANNEL_TEN, evening_ten, 4}, {CHANNEL_SEVEN, evening_seven, 2},
  };
  const struct listing after_boot_listings[] = {
    {CHANNEL_TEN, NULL, 0}, {CHANNEL_SEVEN, evening_seven, 2},
  };
  const struct listing later_listings[] = {
    {CHANNEL_TEN, ten_from_half_past_six, 2}, {CHANNEL_SEVEN, evening_seven, 2},
  };
  struct ui_guide *cached = guide_of(cached_listings, 2);
  struct ui_guide *after_boot = guide_of(after_boot_listings, 2);
  struct ui_guide *later = guide_of(later_listings, 2);
  struct ui_guide *first = merged(after_boot, cached, at(17, 40));
  struct ui_guide *second = merged(later, first, at(18, 45));
  expect_kept(second, CHANNEL_TEN, "Bluey", test);
  expect_kept(second, CHANNEL_TEN, "10 News", test);
  guide_store_free(second);
  guide_store_free(first);
  guide_store_free(later);
  guide_store_free(after_boot);
  guide_store_free(cached);
}

static void test_fresh_now_and_next_keeps_later_programmes(void) {
  const char *test = "fresh has now and next only";
  const struct listing previous_listings[] = {{CHANNEL_TEN, evening_ten, 4}};
  const struct listing fresh_listings[] = {{CHANNEL_TEN, ten_now_and_next, 2}};
  struct ui_guide *previous = guide_of(previous_listings, 1);
  struct ui_guide *fresh = guide_of(fresh_listings, 1);
  struct ui_guide *result = merged(fresh, previous, at(17, 40));
  expect_kept(result, CHANNEL_TEN, "Bluey", test);
  expect_kept(result, CHANNEL_TEN, "MasterChef", test);
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

static void test_overlap_with_fresh_start_trims_old_programme(void) {
  const char *test = "old programme overlaps fresh start";
  const struct listing previous_listings[] = {{CHANNEL_TEN, evening_ten, 4}};
  const struct listing fresh_listings[] = {{CHANNEL_TEN, ten_news_ran_early, 2}};
  struct ui_guide *previous = guide_of(previous_listings, 1);
  struct ui_guide *fresh = guide_of(fresh_listings, 1);
  struct ui_guide *result = merged(fresh, previous, at(18, 45));
  expect_span(result, CHANNEL_TEN, "10 News", at(17, 0), at(18, 28), test);
  expect_span(result, CHANNEL_TEN, "The Project", at(18, 28), at(19, 0), test);
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

static void test_moved_programme_is_not_doubled(void) {
  const char *test = "programme moved later";
  const struct listing previous_listings[] = {{CHANNEL_TEN, evening_ten, 4}};
  const struct listing fresh_listings[] = {{CHANNEL_TEN, ten_project_moved, 2}};
  struct ui_guide *previous = guide_of(previous_listings, 1);
  struct ui_guide *fresh = guide_of(fresh_listings, 1);
  struct ui_guide *result = merged(fresh, previous, at(18, 40));
  expect_span(result, CHANNEL_TEN, "10 News", at(17, 0), at(18, 35), test);
  expect(count_titled(result, CHANNEL_TEN, "The Project") == 1, test, "The Project shows once");
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

static void test_removed_channel_drops_history(void) {
  const char *test = "channel removed from the channel list";
  const struct listing previous_listings[] = {
    {CHANNEL_TEN, evening_ten, 4}, {CHANNEL_SEVEN, evening_seven, 2},
  };
  const struct listing fresh_listings[] = {{CHANNEL_SEVEN, evening_seven, 2}};
  struct ui_guide *previous = guide_of(previous_listings, 2);
  struct ui_guide *fresh = guide_of(fresh_listings, 1);
  struct ui_guide *result = merged(fresh, previous, at(18, 45));
  expect(result && !channel_numbered(result, CHANNEL_TEN), test, "channel 10 is gone");
  guide_store_free(result);
  guide_store_free(fresh);
  guide_store_free(previous);
}

int main(void) {
  test_channel_without_fresh_events_keeps_airing_programme();
  test_fresh_starting_later_keeps_airing_programme();
  test_partial_then_full_refresh_keeps_history();
  test_fresh_now_and_next_keeps_later_programmes();
  test_overlap_with_fresh_start_trims_old_programme();
  test_moved_programme_is_not_doubled();
  test_removed_channel_drops_history();
  test_short_gaps_between_past_programmes_close();
  printf(failures ? "GUIDE HISTORY TEST FAILED (%d)\n" : "GUIDE HISTORY TEST PASSED\n", failures);
  return failures != 0;
}

static int64_t at(int hour, int minute) {
  struct tm local = {0};
  local.tm_year = 2026 - 1900;
  local.tm_mon = 11;
  local.tm_mday = 10;
  local.tm_hour = hour;
  local.tm_min = minute;
  local.tm_isdst = -1;
  return (int64_t)mktime(&local);
}

static struct ui_guide *guide_of(const struct listing *listings, int count) {
  struct guide_builder builder;
  if (guide_builder_init(&builder)) return NULL;
  for (int i = 0; i < count; i++) add_listing(&builder, &listings[i]);
  return guide_builder_finish(&builder, 1);
}

static void add_listing(struct guide_builder *builder, const struct listing *listing) {
  char name[16];
  snprintf(name, sizeof name, "Channel %d", listing->number);
  const int channel = guide_builder_add_channel(builder, listing->number, name);
  cJSON *entries = cJSON_CreateArray();
  for (int i = 0; i < listing->count; i++) {
    const struct programme *programme = &listing->programmes[i];
    cJSON_AddItemToArray(entries, entry_of(programme, id_of(listing->number, programme->title)));
  }
  guide_builder_add_events(builder, channel, entries);
  cJSON_Delete(entries);
}

static cJSON *entry_of(const struct programme *programme, uint32_t id) {
  cJSON *entry = cJSON_CreateObject();
  cJSON_AddNumberToObject(entry, "start", (double)at(programme->hour, programme->minute));
  cJSON_AddNumberToObject(entry, "stop", (double)at(programme->end_hour, programme->end_minute));
  cJSON_AddNumberToObject(entry, "eventId", id);
  cJSON_AddStringToObject(entry, "title", programme->title);
  return entry;
}

static uint32_t id_of(int number, const char *title) {
  uint32_t hash = 5381u + (uint32_t)number;
  for (const char *at = title; *at; at++) hash = hash * 33u + (unsigned char)*at;
  return hash ? hash : 1;
}

static int count_titled(const struct ui_guide *guide, int number, const char *title) {
  const struct ui_guide_channel *channel = channel_numbered(guide, number);
  int count = 0;
  for (int i = 0; channel && i < channel->event_count; i++) {
    count += !strcmp(guide->text + guide->events[channel->first_event + i].title, title);
  }
  return count;
}

static struct ui_guide *merged(const struct ui_guide *fresh, const struct ui_guide *previous,
  int64_t now) {
  int carried = 0;
  struct ui_guide *result = guide_store_with_history(fresh, previous, now, &carried);
  if (!result) fprintf(stderr, "merge returned nothing\n");
  return result;
}

static const struct ui_guide_channel *channel_numbered(const struct ui_guide *guide, int number) {
  for (int i = 0; guide && i < guide->channel_count; i++) {
    if (guide->channels[i].number == number) return &guide->channels[i];
  }
  return NULL;
}

static const struct ui_guide_event *event_titled(const struct ui_guide *guide, int number,
  const char *title) {
  const struct ui_guide_channel *channel = channel_numbered(guide, number);
  if (!channel) return NULL;
  for (int i = channel->first_event; i < channel->first_event + channel->event_count; i++) {
    if (!strcmp(guide->text + guide->events[i].title, title)) return &guide->events[i];
  }
  return NULL;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void expect_kept(const struct ui_guide *guide, int number, const char *title,
  const char *test) {
  char what[128];
  snprintf(what, sizeof what, "channel %d keeps %s", number, title);
  expect(event_titled(guide, number, title) != NULL, test, what);
}

static void expect_span(const struct ui_guide *guide, int number, const char *title,
  int64_t start, int64_t stop, const char *test) {
  const struct ui_guide_event *event = event_titled(guide, number, title);
  char what[128];
  snprintf(what, sizeof what, "channel %d shows %s from %lld to %lld", number, title,
    (long long)start, (long long)stop);
  expect(event && event->start == start && event->stop == stop, test, what);
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

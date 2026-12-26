#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "guide.h"
#include "next_airing.h"
#include "next_airing_search.h"

#define FIRST "0123456789abcdef0123456789abcdef"
#define SECOND "abcdef0123456789abcdef0123456789"
#define WAIT_STEPS 5000
#define WAIT_STEP_US 1000

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static volatile int entered;
static int failures;
static uint32_t recorded;
static int scheduled;

static void test_found_airing_records_once(void);
static void test_newest_search_wins(void);
static void test_scheduled_airing_is_not_offered(void);
static int wait_for(char uuid[NEXT_AIRING_UUID], int64_t *start);
static void wait_until_entered(int count);
static void expect(int condition, const char *what);

int main(void) {
  test_found_airing_records_once();
  test_newest_search_wins();
  test_scheduled_airing_is_not_offered();
  if (failures) return 1;
  printf("next_airing_search_test: ok\n");
  return 0;
}

static void test_found_airing_records_once(void) {
  char uuid[NEXT_AIRING_UUID] = "";
  int64_t start = 0;
  expect(!next_airing_search_take(uuid, sizeof uuid, &start), "nothing before a search");
  next_airing_search(FIRST);
  expect(wait_for(uuid, &start) && !strcmp(uuid, FIRST) && start == 1000, "the airing arrives");
  expect(!next_airing_search_take(uuid, sizeof uuid, &start), "once");
  expect(!next_airing_search_record(SECOND) && !recorded, "another recording records nothing");
  expect(next_airing_search_record(FIRST) && recorded == 7, "the found airing records");
  recorded = 0;
  expect(!next_airing_search_record(FIRST) && !recorded, "a second press records nothing");
}

static void test_newest_search_wins(void) {
  char uuid[NEXT_AIRING_UUID] = "";
  int64_t start = 0;
  const int before = entered;
  pthread_mutex_lock(&gate);
  next_airing_search(FIRST);
  wait_until_entered(before + 1);
  next_airing_search(SECOND);
  expect(!next_airing_search_take(uuid, sizeof uuid, &start), "a slow search holds nobody up");
  pthread_mutex_unlock(&gate);
  expect(wait_for(uuid, &start) && !strcmp(uuid, SECOND), "only the newest search answers");
  expect(!next_airing_search_take(uuid, sizeof uuid, &start), "the older one stays silent");
}

static void test_scheduled_airing_is_not_offered(void) {
  char uuid[NEXT_AIRING_UUID] = "";
  int64_t start = 0;
  scheduled = 1;
  const int before = entered;
  next_airing_search(FIRST);
  wait_until_entered(before + 1);
  scheduled = 0;
  next_airing_search(SECOND);
  expect(wait_for(uuid, &start) && !strcmp(uuid, SECOND), "an airing already set is left out");
}

static int wait_for(char uuid[NEXT_AIRING_UUID], int64_t *start) {
  for (int i = 0; i < WAIT_STEPS; i++) {
    if (next_airing_search_take(uuid, NEXT_AIRING_UUID, start)) return 1;
    usleep(WAIT_STEP_US);
  }
  return 0;
}

static void wait_until_entered(int count) {
  for (int i = 0; i < WAIT_STEPS && entered < count; i++) usleep(WAIT_STEP_US);
  expect(entered >= count, "the search starts");
}

enum next_airing_finding next_airing_find(const char *recording_uuid, struct next_airing *out) {
  (void)recording_uuid;
  memset(out, 0, sizeof *out);
  out->event_id = 7;
  out->start = 1000;
  out->scheduled = scheduled;
  __sync_fetch_and_add(&entered, 1);
  pthread_mutex_lock(&gate);
  pthread_mutex_unlock(&gate);
  return NEXT_AIRING_FOUND;
}

void guide_request(enum ui_guide_action action, uint32_t event_id) {
  recorded = action == UI_GUIDE_RECORD ? event_id : 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL next_airing_search_test: %s\n", what);
}

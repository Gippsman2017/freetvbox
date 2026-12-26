#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "guide.h"
#include "next_airing.h"
#include "next_airing_search.h"

static pthread_mutex_t search_lock = PTHREAD_MUTEX_INITIALIZER;
static char wanted[NEXT_AIRING_UUID];
static char found_for[NEXT_AIRING_UUID];
static struct next_airing found;
static int searching;
static int fresh;

static void *search_thread(void *argument);
static int next_wanted(char uuid[NEXT_AIRING_UUID]);
static void publish(const char *uuid, const struct next_airing *airing);

void next_airing_search(const char *recording_uuid) {
  pthread_mutex_lock(&search_lock);
  snprintf(wanted, sizeof wanted, "%s", recording_uuid);
  found_for[0] = 0;
  fresh = 0;
  if (!searching && wanted[0]) {
    pthread_t thread;
    searching = !pthread_create(&thread, NULL, search_thread, NULL);
    if (searching) pthread_detach(thread);
  }
  pthread_mutex_unlock(&search_lock);
}

int next_airing_search_take(char *recording_uuid, size_t size, int64_t *start) {
  pthread_mutex_lock(&search_lock);
  const int ready = fresh;
  if (ready) snprintf(recording_uuid, size, "%s", found_for);
  if (ready) *start = found.start;
  fresh = 0;
  pthread_mutex_unlock(&search_lock);
  return ready;
}

int next_airing_search_record(const char *recording_uuid) {
  pthread_mutex_lock(&search_lock);
  const int known = found_for[0] && !strcmp(found_for, recording_uuid);
  const uint32_t event_id = found.event_id;
  if (known) found_for[0] = 0;
  if (known) fresh = 0;
  pthread_mutex_unlock(&search_lock);
  if (known) guide_request(UI_GUIDE_RECORD, event_id);
  return known;
}

static void *search_thread(void *argument) {
  (void)argument;
  char uuid[NEXT_AIRING_UUID];
  while (next_wanted(uuid)) {
    struct next_airing airing;
    const enum next_airing_finding finding = next_airing_find(uuid, &airing);
    if (finding == NEXT_AIRING_FOUND && !airing.scheduled) publish(uuid, &airing);
  }
  return NULL;
}

static int next_wanted(char uuid[NEXT_AIRING_UUID]) {
  pthread_mutex_lock(&search_lock);
  memcpy(uuid, wanted, sizeof wanted);
  wanted[0] = 0;
  searching = uuid[0] != 0;
  pthread_mutex_unlock(&search_lock);
  return uuid[0] != 0;
}

static void publish(const char *uuid, const struct next_airing *airing) {
  pthread_mutex_lock(&search_lock);
  if (!wanted[0]) {
    snprintf(found_for, sizeof found_for, "%s", uuid);
    found = *airing;
    fresh = 1;
  }
  pthread_mutex_unlock(&search_lock);
}

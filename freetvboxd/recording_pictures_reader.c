#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "jpeg_decode.h"
#include "large_file.h"
#include "monotonic.h"
#include "recording_pictures_file.h"
#include "recording_pictures_reader.h"

#define CACHE_SLOTS 9
#define WANTED_LIMIT 3
#define REFRESH_MS 500
#define INDEX_TRIES 3
#define INDEX_RETRY_US 20000
#define NEAR_MS (PICTURES_STEP_MS * 3 / 2)
#define LEAST_WIDTH 90
#define LEAST_HEIGHT 50
#define PATH_TEXT 640
#define FRACTION_BITS 8

struct cached_picture {
  int slot;
  int width;
  int height;
  int64_t time_ms;
  unsigned used;
  uint32_t *pixels;
};

struct wanted_picture {
  int slot;
  int width;
  int height;
};

struct session {
  char recording[PICTURES_PATH_LIMIT];
  char recording_file[PATH_TEXT];
  char pictures_file[PATH_TEXT];
  int64_t start_ms;
  unsigned id;
  int open;
};

static struct recording_pictures_source source;
static struct session session;
static struct pictures_header header;
static struct pictures_slot slots[PICTURES_SLOT_LIMIT];
static int slot_count;
static struct cached_picture cache[CACHE_SLOTS];
static unsigned uses;
static struct wanted_picture wanted[WANTED_LIMIT];
static int wanted_count;
static pthread_mutex_t reader_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t reader_wake = PTHREAD_COND_INITIALIZER;

static struct session worked;
static struct pictures_header worked_header;
static struct pictures_slot worked_slots[PICTURES_SLOT_LIMIT];
static int worked_fd = -1;

static void *reader_thread(void *argument);
static void wait_for_work(void);
static void follow_session(const struct session *current);
static void refresh_index(void);
static int open_pictures(void);
static void close_pictures(void);
static void publish_index(int count);
static void load(const struct wanted_picture *want);
static int kept(const struct wanted_picture *want);
static void report_damage(void);
static void keep(const struct wanted_picture *want, int64_t time_ms, uint32_t *pixels);
static struct cached_picture *find_cached(int slot, int width, int height);
static void want_picture(int slot, int width, int height);
static void forget_cached_locked(void);
static int size_allowed(int width, int height);
static uint32_t *fit(const uint32_t *pixels, int from_width, int from_height, int width,
  int height);
static uint32_t area_pixel(const uint32_t *pixels, int from_width, const int across[2],
  const int down[2]);
static int covered(int at, const int span[2]);

int recording_pictures_reader_start(const struct recording_pictures_source *given) {
  source = *given;
  pthread_t thread;
  if (pthread_create(&thread, NULL, reader_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

void recording_pictures_reader_open(const char *recording, const char *recording_file,
  const char *pictures_file, int64_t start_ms) {
  pthread_mutex_lock(&reader_lock);
  forget_cached_locked();
  snprintf(session.recording, sizeof session.recording, "%s", recording);
  snprintf(session.recording_file, sizeof session.recording_file, "%s", recording_file);
  snprintf(session.pictures_file, sizeof session.pictures_file, "%s", pictures_file);
  session.start_ms = start_ms;
  session.open = 1;
  session.id++;
  pthread_cond_signal(&reader_wake);
  pthread_mutex_unlock(&reader_lock);
}

void recording_pictures_reader_close(void) {
  pthread_mutex_lock(&reader_lock);
  forget_cached_locked();
  if (session.open) session.id++;
  session.open = 0;
  pthread_cond_signal(&reader_wake);
  pthread_mutex_unlock(&reader_lock);
}

enum recording_picture_state recording_pictures_read(
  const struct recording_picture_request *request, uint32_t *pixels, int64_t *shown_ms) {
  if (!size_allowed(request->width, request->height)) return RECORDING_PICTURE_NONE;
  const int coming = source.coming();
  enum recording_picture_state state = RECORDING_PICTURE_NONE;
  pthread_mutex_lock(&reader_lock);
  const int ready = session.open ? pictures_file_ready_count(slots, slot_count) : 0;
  if (session.open && (ready || coming)) state = RECORDING_PICTURE_WAITING;
  const int outside = request->time_ms < 0 ||
    (slot_count && request->time_ms > (int64_t)header.duration_ms);
  if (state == RECORDING_PICTURE_WAITING && outside) state = RECORDING_PICTURE_OUTSIDE;
  const int slot = state == RECORDING_PICTURE_WAITING
    ? pictures_file_nearest(slots, slot_count, request->time_ms, NEAR_MS)
    : -1;
  if (slot >= 0) {
    struct cached_picture *found = find_cached(slot, request->width, request->height);
    state = found ? RECORDING_PICTURE_READY : RECORDING_PICTURE_LOADING;
    if (!found) want_picture(slot, request->width, request->height);
    if (found) found->used = ++uses;
    if (found && *shown_ms != found->time_ms) {
      memcpy(pixels, found->pixels, (size_t)found->width * found->height * sizeof *pixels);
      *shown_ms = found->time_ms;
    }
  }
  pthread_mutex_unlock(&reader_lock);
  return state;
}

void recording_pictures_prepare(const struct recording_picture_request *request) {
  if (!size_allowed(request->width, request->height)) return;
  pthread_mutex_lock(&reader_lock);
  const int slot = session.open && request->time_ms >= 0
    ? pictures_file_nearest(slots, slot_count, request->time_ms, NEAR_MS)
    : -1;
  struct cached_picture *found = slot >= 0
    ? find_cached(slot, request->width, request->height)
    : NULL;
  if (found) found->used = ++uses;
  else if (slot >= 0) want_picture(slot, request->width, request->height);
  pthread_mutex_unlock(&reader_lock);
}

static void *reader_thread(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&reader_lock);
    if (!wanted_count && session.id == worked.id) wait_for_work();
    const struct session current = session;
    const int taken = wanted_count;
    struct wanted_picture work[WANTED_LIMIT];
    memcpy(work, wanted, sizeof work);
    wanted_count = 0;
    pthread_mutex_unlock(&reader_lock);
    if (current.id != worked.id) follow_session(&current);
    if (!worked.open) continue;
    if (worked_fd < 0 || !worked_header.complete) refresh_index();
    for (int i = 0; i < taken; i++) load(&work[i]);
  }
  return NULL;
}

static void wait_for_work(void) {
  if (!session.open || (worked_fd >= 0 && worked_header.complete)) {
    pthread_cond_wait(&reader_wake, &reader_lock);
    return;
  }
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_nsec += REFRESH_MS * 1000000L;
  until.tv_sec += until.tv_nsec / 1000000000L;
  until.tv_nsec %= 1000000000L;
  pthread_cond_timedwait(&reader_wake, &reader_lock, &until);
}

static void follow_session(const struct session *current) {
  close_pictures();
  worked = *current;
  if (!worked.open) return;
  const int64_t started_us = monotonic_us();
  refresh_index();
  const int count = worked_fd >= 0 ? (int)worked_header.slots : 0;
  const int slot = pictures_file_nearest(worked_slots, count, worked.start_ms, NEAR_MS);
  if (slot >= 0) load(&(struct wanted_picture){slot, PICTURES_WIDTH, PICTURES_HEIGHT});
  printf("FREETVBOXD PICTURES OPEN READY=%d OF=%d COMPLETE=%d FIRST_US=%lld PATH=%s\n",
    pictures_file_ready_count(worked_slots, count), count,
    worked_fd >= 0 && worked_header.complete, (long long)(monotonic_us() - started_us),
    worked.recording);
}

static void refresh_index(void) {
  if (worked_fd < 0 && open_pictures()) return;
  int unreadable = 1;
  for (int i = 0; unreadable && i < INDEX_TRIES; i++) {
    if (i) usleep(INDEX_RETRY_US);
    unreadable = pictures_file_read_header(worked_fd, &worked_header) ||
      pictures_file_read_slots(worked_fd, &worked_header, worked_slots);
  }
  if (unreadable) {
    report_damage();
    return;
  }
  publish_index((int)worked_header.slots);
}

static int open_pictures(void) {
  const int recording = large_file_open(worked.recording_file);
  if (recording < 0) return 1;
  const uint64_t size = large_file_size(recording);
  close(recording);
  worked_fd = open(worked.pictures_file, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (worked_fd < 0) return 1;
  const int unfit = pictures_file_read_header(worked_fd, &worked_header) ||
    worked_header.recording_size != size || strcmp(worked_header.recording, worked.recording_file);
  if (unfit) close_pictures();
  return unfit;
}

static void close_pictures(void) {
  if (worked_fd >= 0) close(worked_fd);
  worked_fd = -1;
  memset(&worked_header, 0, sizeof worked_header);
}

static void publish_index(int count) {
  pthread_mutex_lock(&reader_lock);
  if (session.id == worked.id) {
    header = worked_header;
    memcpy(slots, worked_slots, (size_t)count * sizeof *slots);
    slot_count = count;
  }
  pthread_mutex_unlock(&reader_lock);
}

static void load(const struct wanted_picture *want) {
  static uint8_t bytes[PICTURES_PICTURE_LIMIT];
  if (worked_fd < 0 || want->slot >= (int)worked_header.slots || kept(want)) return;
  const struct pictures_slot *slot = &worked_slots[want->slot];
  if (pictures_file_read_picture(worked_fd, slot, bytes)) {
    report_damage();
    return;
  }
  uint32_t *decoded = NULL;
  int width = 0;
  int height = 0;
  const int unreadable = jpeg_decode(bytes, slot->length, &decoded, &width, &height) ||
    width != PICTURES_WIDTH || height != PICTURES_HEIGHT;
  uint32_t *fitted = unreadable ? NULL : fit(decoded, width, height, want->width, want->height);
  free(decoded);
  if (unreadable) report_damage();
  else if (fitted) keep(want, slot->time_ms, fitted);
}

static int kept(const struct wanted_picture *want) {
  pthread_mutex_lock(&reader_lock);
  const int found = session.id == worked.id && find_cached(want->slot, want->width, want->height);
  pthread_mutex_unlock(&reader_lock);
  return found;
}

static void report_damage(void) {
  printf("FREETVBOXD PICTURES DAMAGED PATH=%s\n", worked.recording);
  close_pictures();
  pthread_mutex_lock(&reader_lock);
  const int current = session.id == worked.id;
  if (current) forget_cached_locked();
  pthread_mutex_unlock(&reader_lock);
  source.damaged(worked.recording);
}

static void keep(const struct wanted_picture *want, int64_t time_ms, uint32_t *pixels) {
  pthread_mutex_lock(&reader_lock);
  if (session.id != worked.id || find_cached(want->slot, want->width, want->height)) {
    pthread_mutex_unlock(&reader_lock);
    free(pixels);
    return;
  }
  struct cached_picture *oldest = &cache[0];
  for (int i = 1; i < CACHE_SLOTS; i++) {
    if (!cache[i].pixels || (oldest->pixels && cache[i].used < oldest->used)) oldest = &cache[i];
  }
  free(oldest->pixels);
  *oldest = (struct cached_picture){want->slot, want->width, want->height, time_ms, ++uses,
    pixels};
  pthread_mutex_unlock(&reader_lock);
}

static struct cached_picture *find_cached(int slot, int width, int height) {
  for (int i = 0; i < CACHE_SLOTS; i++) {
    struct cached_picture *entry = &cache[i];
    if (entry->pixels && entry->slot == slot && entry->width == width &&
      entry->height == height) return entry;
  }
  return NULL;
}

static void want_picture(int slot, int width, int height) {
  for (int i = 0; i < wanted_count; i++) {
    if (wanted[i].slot == slot && wanted[i].width == width && wanted[i].height == height) return;
  }
  if (wanted_count == WANTED_LIMIT) {
    memmove(wanted, wanted + 1, sizeof wanted[0] * (WANTED_LIMIT - 1));
    wanted_count--;
  }
  wanted[wanted_count++] = (struct wanted_picture){slot, width, height};
  pthread_cond_signal(&reader_wake);
}

static void forget_cached_locked(void) {
  for (int i = 0; i < CACHE_SLOTS; i++) {
    free(cache[i].pixels);
    cache[i] = (struct cached_picture){0};
  }
  slot_count = 0;
  wanted_count = 0;
}

static int size_allowed(int width, int height) {
  return width >= LEAST_WIDTH && height >= LEAST_HEIGHT && width <= RECORDING_PICTURE_WIDTH_LIMIT &&
    height <= RECORDING_PICTURE_HEIGHT_LIMIT;
}

static uint32_t *fit(const uint32_t *pixels, int from_width, int from_height, int width,
  int height) {
  uint32_t *fitted = malloc((size_t)width * height * sizeof *fitted);
  if (!fitted) return NULL;
  for (int y = 0; y < height; y++) {
    const int down[2] = {(y * from_height << FRACTION_BITS) / height,
      ((y + 1) * from_height << FRACTION_BITS) / height};
    for (int x = 0; x < width; x++) {
      const int across[2] = {(x * from_width << FRACTION_BITS) / width,
        ((x + 1) * from_width << FRACTION_BITS) / width};
      fitted[y * width + x] = area_pixel(pixels, from_width, across, down);
    }
  }
  return fitted;
}

static uint32_t area_pixel(const uint32_t *pixels, int from_width, const int across[2],
  const int down[2]) {
  uint32_t red = 0;
  uint32_t green = 0;
  uint32_t blue = 0;
  uint32_t total = 0;
  for (int y = down[0] >> FRACTION_BITS; y << FRACTION_BITS < down[1]; y++) {
    for (int x = across[0] >> FRACTION_BITS; x << FRACTION_BITS < across[1]; x++) {
      const uint32_t weight = (uint32_t)(covered(x, across) * covered(y, down));
      const uint32_t pixel = pixels[y * from_width + x];
      red += (pixel >> 16 & 0xff) * weight;
      green += (pixel >> 8 & 0xff) * weight;
      blue += (pixel & 0xff) * weight;
      total += weight;
    }
  }
  const uint32_t half = total / 2;
  return 0xff000000U | (red + half) / total << 16 | (green + half) / total << 8 |
    (blue + half) / total;
}

static int covered(int at, const int span[2]) {
  const int from = at << FRACTION_BITS;
  const int to = from + (1 << FRACTION_BITS);
  return (to < span[1] ? to : span[1]) - (from > span[0] ? from : span[0]);
}

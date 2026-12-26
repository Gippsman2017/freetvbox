#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "channel_heights.h"
#include "library.h"

#define HD_MIN_HEIGHT 720
#define SERVICE_SIZE 40

struct measured {
  char service[SERVICE_SIZE];
  unsigned height;
};

static const char *heights_path;
static struct measured heights[LIBRARY_LIMIT];
static int height_count;
static pthread_mutex_t heights_lock = PTHREAD_MUTEX_INITIALIZER;

static struct measured *find(const char *service);
static struct measured *add(const char *service);
static enum ui_definition definition_of_height(unsigned height);
static void save(void);

void channel_heights_load(const char *path) {
  heights_path = path;
  FILE *file = fopen(path, "r");
  if (!file) return;
  char service[SERVICE_SIZE];
  unsigned height;
  pthread_mutex_lock(&heights_lock);
  while (height_count < LIBRARY_LIMIT && fscanf(file, "%39s %u\n", service, &height) == 2) {
    struct measured *entry = find(service);
    if (!entry) entry = add(service);
    entry->height = height;
  }
  pthread_mutex_unlock(&heights_lock);
  fclose(file);
}

int channel_heights_note(const char *service, unsigned height) {
  if (!service[0] || !height || strlen(service) >= SERVICE_SIZE) return 0;
  pthread_mutex_lock(&heights_lock);
  struct measured *entry = find(service);
  const int known = entry != NULL;
  const int same = known && definition_of_height(entry->height) == definition_of_height(height);
  if (!same && !known) entry = add(service);
  if (!same && entry) {
    entry->height = height;
    save();
  }
  pthread_mutex_unlock(&heights_lock);
  if (same || !entry) return 0;
  printf("FREETVBOXD CHANNEL_HEIGHT SERVICE=%s HEIGHT=%u\n", service, height);
  return 1;
}

void channel_heights_apply(struct ui_channel *channels, int count) {
  pthread_mutex_lock(&heights_lock);
  for (int i = 0; i < count; i++) {
    const struct measured *entry = channels[i].radio ? NULL : find(channels[i].service);
    if (entry) channels[i].definition = definition_of_height(entry->height);
  }
  pthread_mutex_unlock(&heights_lock);
}

unsigned channel_heights_of(const char *service) {
  pthread_mutex_lock(&heights_lock);
  const struct measured *entry = find(service);
  const unsigned height = entry ? entry->height : 0;
  pthread_mutex_unlock(&heights_lock);
  return height;
}

static struct measured *find(const char *service) {
  for (int i = 0; i < height_count; i++) {
    if (!strcmp(heights[i].service, service)) return &heights[i];
  }
  return NULL;
}

static struct measured *add(const char *service) {
  if (height_count == LIBRARY_LIMIT) return NULL;
  struct measured *entry = &heights[height_count++];
  snprintf(entry->service, sizeof entry->service, "%s", service);
  entry->height = 0;
  return entry;
}

static enum ui_definition definition_of_height(unsigned height) {
  return height >= HD_MIN_HEIGHT ? UI_DEFINITION_HD : UI_DEFINITION_SD;
}

static void save(void) {
  if (!heights_path) return;
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", heights_path);
  FILE *file = fopen(temporary, "w");
  if (!file) return;
  for (int i = 0; i < height_count; i++) {
    fprintf(file, "%s %u\n", heights[i].service, heights[i].height);
  }
  const int failed = fflush(file) || fsync(fileno(file));
  if (fclose(file) == 0 && !failed) rename(temporary, heights_path);
}

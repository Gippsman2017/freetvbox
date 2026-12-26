#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "logo_cache.h"

#define PATH_TEXT 256
#define LOGO_KINDS 2

static const char *const logo_kinds[LOGO_KINDS] = {"logo", "logo-large"};

static uint64_t hash_of(const char *text);
static int is_logo_file(const char *name);
static int is_listed(const char *name, const char *directory,
  const struct freeview_channel *channels, int count);

void logo_cache_path(const char *directory, const char *kind, const char *url, char *out,
  size_t size) {
  snprintf(out, size, "%s/%s-%016llx.argb", directory, kind, (unsigned long long)hash_of(url));
}

int logo_cache_remove_unlisted(const char *directory, const struct freeview_channel *channels,
  int count) {
  DIR *handle = opendir(directory);
  if (!handle) return 0;
  int removed = 0;
  struct dirent *entry;
  while ((entry = readdir(handle))) {
    if (!is_logo_file(entry->d_name) || is_listed(entry->d_name, directory, channels, count)) {
      continue;
    }
    char path[PATH_TEXT];
    snprintf(path, sizeof path, "%s/%s", directory, entry->d_name);
    if (!unlink(path)) removed++;
  }
  closedir(handle);
  return removed;
}

static int is_logo_file(const char *name) {
  for (int i = 0; i < LOGO_KINDS; i++) {
    const size_t length = strlen(logo_kinds[i]);
    if (!strncmp(name, logo_kinds[i], length) && name[length] == '-' &&
      strstr(name + length, ".argb")) {
      return 1;
    }
  }
  return 0;
}

static int is_listed(const char *name, const char *directory,
  const struct freeview_channel *channels, int count) {
  for (int i = 0; i < count; i++) {
    if (!channels[i].logo_url[0]) continue;
    for (int kind = 0; kind < LOGO_KINDS; kind++) {
      char path[PATH_TEXT];
      logo_cache_path(directory, logo_kinds[kind], channels[i].logo_url, path, sizeof path);
      const char *listed_name = strrchr(path, '/') + 1;
      if (!strcmp(name, listed_name)) return 1;
    }
  }
  return 0;
}

static uint64_t hash_of(const char *text) {
  uint64_t hash = 1469598103934665603ULL;
  for (const char *at = text; *at; at++) {
    hash ^= (unsigned char)*at;
    hash *= 1099511628211ULL;
  }
  return hash;
}

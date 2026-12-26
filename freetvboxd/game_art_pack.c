#include "game_art_pack.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "game_art_pack_files.h"
#include "settings.h"

#define CHROOT_INCOMING "/var/cache/freetvbox-game-art"
#define NEXT_INCOMING "/var/cache/freetvbox-game-art-next"
#define POLL_SECONDS 60
#define PATH_TEXT 256

static struct kit_download pack = KIT_DOWNLOAD(&game_art_kit_spec, GAME_ART_PACK_DIRECTORY,
  CHROOT_INCOMING, "GAME ART");
static pthread_mutex_t pack_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t keeper_wake = PTHREAD_COND_INITIALIZER;
static int verified[GAME_ART_PACK_FILE_COUNT];
static int damaged;
static int wake_pending;

static void *keep_pack(void *argument);
static void wait_for_wake(void);
static void wake_keeper(void);
static void keep_pack_current(void);
static void remove_pack(void);
static int file_verified(int index);
static void mark_verified(int index);
static int pack_damaged(void);
static void remove_other_tags(void);
static int pack_folder_ready(const char *directory, const char *tag);

void game_art_pack_start(void) {
  mkdir(GAME_ART_PACK_ROOT, 0755);
  kit_start(&pack);
  pthread_t thread;
  if (pthread_create(&thread, NULL, keep_pack, NULL) == 0) pthread_detach(thread);
}

int game_art_pack_ready(void) {
  return !settings_game_simple() && game_art_pack_present();
}

int game_art_pack_present(void) {
  return !pack_damaged() && kit_state(&pack) == KIT_READY;
}

unsigned char *game_art_pack_read_file(const char *name, size_t *size) {
  const int index = game_art_pack_index(name);
  if (index < 0) return NULL;
  unsigned char *bytes = game_art_pack_read(GAME_ART_PACK_DIRECTORY, name, !file_verified(index),
    size);
  if (bytes) {
    mark_verified(index);
    return bytes;
  }
  printf("FREETVBOXD GAME ART FILE_REJECTED=%s\n", name);
  pthread_mutex_lock(&pack_lock);
  damaged = 1;
  pthread_mutex_unlock(&pack_lock);
  wake_keeper();
  return NULL;
}

static void *keep_pack(void *argument) {
  (void)argument;
  remove_other_tags();
  for (;;) {
    keep_pack_current();
    wait_for_wake();
  }
  return NULL;
}

static void wait_for_wake(void) {
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += POLL_SECONDS;
  pthread_mutex_lock(&pack_lock);
  while (!wake_pending) {
    if (pthread_cond_timedwait(&keeper_wake, &pack_lock, &until)) break;
  }
  wake_pending = 0;
  pthread_mutex_unlock(&pack_lock);
}

static void wake_keeper(void) {
  pthread_mutex_lock(&pack_lock);
  wake_pending = 1;
  pthread_cond_signal(&keeper_wake);
  pthread_mutex_unlock(&pack_lock);
}

static void keep_pack_current(void) {
  if (pack_damaged()) remove_pack();
  kit_request(&pack);
}

static void remove_pack(void) {
  if (kit_remove(&pack)) return;
  pthread_mutex_lock(&pack_lock);
  memset(verified, 0, sizeof verified);
  damaged = 0;
  pthread_mutex_unlock(&pack_lock);
}

static int file_verified(int index) {
  pthread_mutex_lock(&pack_lock);
  const int known = verified[index];
  pthread_mutex_unlock(&pack_lock);
  return known;
}

static void mark_verified(int index) {
  pthread_mutex_lock(&pack_lock);
  verified[index] = 1;
  pthread_mutex_unlock(&pack_lock);
}

static int pack_damaged(void) {
  pthread_mutex_lock(&pack_lock);
  const int found = damaged;
  pthread_mutex_unlock(&pack_lock);
  return found;
}

static void remove_other_tags(void) {
  DIR *folder = opendir(GAME_ART_PACK_ROOT);
  if (!folder) return;
  struct dirent *entry;
  while ((entry = readdir(folder))) {
    const int own = !strcmp(entry->d_name, GAME_ART_PACK_TAG);
    if (own || !strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
    char path[PATH_TEXT];
    snprintf(path, sizeof path, "%s/%s", GAME_ART_PACK_ROOT, entry->d_name);
    kit_remove_tree(path);
  }
  closedir(folder);
}

int game_art_pack_prefetch(const char *tag) {
  if (!tag[0] || !strcmp(tag, GAME_ART_PACK_TAG)) return 0;
  char directory[PATH_TEXT];
  snprintf(directory, sizeof directory, "%s/%s", GAME_ART_PACK_ROOT, tag);
  if (pack_folder_ready(directory, tag)) return 0;
  const struct kit_spec spec = {"freetvbox-game-art", tag, "game-art.json", "game-art.sig", NULL,
    0, GAME_ART_PACK_FILE_BYTES_LIMIT, 1};
  struct kit_download next = KIT_DOWNLOAD(&spec, directory, NEXT_INCOMING, "GAME ART NEXT");
  next.seed_directory = GAME_ART_PACK_DIRECTORY;
  return kit_install_now(&next);
}

static int pack_folder_ready(const char *directory, const char *tag) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/kit.tag", directory);
  char found[64] = "";
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  if (!fgets(found, sizeof found, file)) found[0] = 0;
  fclose(file);
  found[strcspn(found, "\r\n")] = 0;
  return !strcmp(found, tag);
}

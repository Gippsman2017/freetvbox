#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "durable_file.h"
#include "update_standby.h"

static pthread_mutex_t marker_lock = PTHREAD_MUTEX_INITIALIZER;
static update_standby_answer_fn standing_by_source;
static update_standby_answer_fn restart_expected_source;
static int boot_done;
static int restart_started;

static int marker_present(void);
static int write_marker(void);
static int remove_marker(void);
static void sync_marker_folder(void);

void update_standby_start(update_standby_answer_fn standing_by,
  update_standby_answer_fn restart_expected) {
  pthread_mutex_lock(&marker_lock);
  standing_by_source = standing_by;
  restart_expected_source = restart_expected;
  pthread_mutex_unlock(&marker_lock);
}

int update_standby_resume_wanted(void) {
  return marker_present();
}

void update_standby_boot_done(void) {
  pthread_mutex_lock(&marker_lock);
  boot_done = 1;
  pthread_mutex_unlock(&marker_lock);
  update_standby_sync();
}

void update_standby_sync(void) {
  pthread_mutex_lock(&marker_lock);
  if (boot_done && standing_by_source && restart_expected_source) {
    const int wanted = standing_by_source() &&
      (restart_started || restart_expected_source());
    const int changed = wanted != marker_present();
    const int failed = changed && (wanted ? write_marker() : remove_marker());
    if (changed) {
      printf("FREETVBOXD UPDATE STANDBY MARKER=%s RC=%d\n", wanted ? "kept" : "removed", failed);
    }
  }
  pthread_mutex_unlock(&marker_lock);
}

void update_standby_keep_for_restart(void) {
  pthread_mutex_lock(&marker_lock);
  restart_started = 1;
  pthread_mutex_unlock(&marker_lock);
  update_standby_sync();
}

static int marker_present(void) {
  return access(UPDATE_RESUME_STANDBY_FILE, F_OK) == 0;
}

static int write_marker(void) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(UPDATE_RESUME_STANDBY_FILE, temporary, sizeof temporary);
  if (!file) return -1;
  fputs("1\n", file);
  if (durable_file_commit(file, temporary, UPDATE_RESUME_STANDBY_FILE)) return -1;
  sync_marker_folder();
  return 0;
}

static int remove_marker(void) {
  if (unlink(UPDATE_RESUME_STANDBY_FILE)) return -1;
  sync_marker_folder();
  return 0;
}

static void sync_marker_folder(void) {
  char folder[] = UPDATE_RESUME_STANDBY_FILE;
  *strrchr(folder, '/') = 0;
  const int handle = open(folder, O_RDONLY | O_DIRECTORY);
  if (handle < 0) return;
  fsync(handle);
  close(handle);
}

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "player.h"
#include "timeshift_experiment.h"

int DTV_player_status_get(void);
int PVR_get_current_sourceType(int *type);
int ymm_pvr_setPVRDirectory(const char *path);
int ymm_pvr_setTimeshiftDirectory(const char *path);
int ymm_rec_startRecordingWhilePlayingTimeshif(int *handle, const char *name, int length);
int ymm_rec_stopRecording(int handle);
int ymm_ts_fileStopTimeshiftMode(int slot);

#define EXPERIMENT_DIRECTORY "/tmp/sda1/freetvbox/vendor-timeshift-test"
#define EXPERIMENT_NAME "freetvbox"
#define DEFAULT_LENGTH 600
#define NO_HANDLE -1

struct report {
  char *out;
  size_t size;
  size_t used;
};

static pthread_mutex_t experiment_lock = PTHREAD_MUTEX_INITIALIZER;
static int handle = NO_HANDLE;
static int started_once;

static void probe(struct report *report);
static void start(struct report *report, int length);
static void stop(struct report *report);
static void list_files(struct report *report);
static int watching_live(void);
static void note(struct report *report, const char *format, ...);

void timeshift_experiment_run(const char *path, char *out, size_t size) {
  struct report report = {out, size, 0};
  out[0] = 0;
  char step[16] = {0};
  int length = DEFAULT_LENGTH;
  sscanf(path, "/experiment/timeshift?step=%15[a-z]&length=%d", step, &length);
  pthread_mutex_lock(&experiment_lock);
  const int live = watching_live();
  if (!strcmp(step, "probe")) probe(&report);
  else if (!strcmp(step, "start") && live) start(&report, length);
  else if (!strcmp(step, "start")) note(&report, "REFUSED reason=not_watching_live");
  else if (!strcmp(step, "stop")) stop(&report);
  else if (!strcmp(step, "files")) list_files(&report);
  else note(&report, "USAGE step=probe|start|stop|files [&length=seconds]");
  pthread_mutex_unlock(&experiment_lock);
}

static void probe(struct report *report) {
  note(report, "PROBE live=%d", watching_live());
  note(report, "CALL DTV_player_status_get");
  note(report, "RESULT DTV_player_status_get=%d", DTV_player_status_get());
  int type = -2;
  note(report, "CALL PVR_get_current_sourceType");
  const int rc = PVR_get_current_sourceType(&type);
  note(report, "RESULT PVR_get_current_sourceType rc=%d type=%d", rc, type);
}

static void start(struct report *report, int length) {
  if (handle != NO_HANDLE) {
    note(report, "REFUSED reason=already_started handle=%d", handle);
    return;
  }
  probe(report);
  int type = -2;
  PVR_get_current_sourceType(&type);
  if (type != 1 && type != -1) {
    note(report, "REFUSED reason=source_type_%d", type);
    return;
  }
  mkdir(EXPERIMENT_DIRECTORY, 0755);
  note(report, "CALL ymm_pvr_setPVRDirectory path=%s", EXPERIMENT_DIRECTORY);
  note(report, "RESULT ymm_pvr_setPVRDirectory rc=%d",
    ymm_pvr_setPVRDirectory(EXPERIMENT_DIRECTORY));
  note(report, "CALL ymm_pvr_setTimeshiftDirectory path=%s", EXPERIMENT_DIRECTORY);
  note(report, "RESULT ymm_pvr_setTimeshiftDirectory rc=%d",
    ymm_pvr_setTimeshiftDirectory(EXPERIMENT_DIRECTORY));
  int started = NO_HANDLE;
  note(report, "CALL ymm_rec_startRecordingWhilePlayingTimeshif name=%s length=%d", EXPERIMENT_NAME,
    length);
  const int rc = ymm_rec_startRecordingWhilePlayingTimeshif(&started, EXPERIMENT_NAME, length);
  note(report, "RESULT ymm_rec_startRecordingWhilePlayingTimeshif rc=%d handle=%d", rc, started);
  if (!rc) {
    handle = started;
    started_once = 1;
  }
  list_files(report);
}

static void stop(struct report *report) {
  if (handle != NO_HANDLE) {
    note(report, "CALL ymm_rec_stopRecording handle=%d", handle);
    note(report, "RESULT ymm_rec_stopRecording rc=%d", ymm_rec_stopRecording(handle));
    handle = NO_HANDLE;
  }
  if (started_once) {
    note(report, "CALL ymm_ts_fileStopTimeshiftMode slot=0");
    note(report, "RESULT ymm_ts_fileStopTimeshiftMode rc=%d", ymm_ts_fileStopTimeshiftMode(0));
    started_once = 0;
  }
  list_files(report);
}

static void list_files(struct report *report) {
  DIR *directory = opendir(EXPERIMENT_DIRECTORY);
  if (!directory) {
    note(report, "FILES none dir=%s", EXPERIMENT_DIRECTORY);
    return;
  }
  struct dirent *entry;
  while ((entry = readdir(directory))) {
    if (entry->d_name[0] == '.') continue;
    char path[320];
    snprintf(path, sizeof path, "%s/%s", EXPERIMENT_DIRECTORY, entry->d_name);
    const int fd = open(path, O_RDONLY);
    const long bytes = fd < 0 ? -1 : (long)lseek(fd, 0, SEEK_END);
    if (fd >= 0) close(fd);
    note(report, "FILE name=%s bytes=%ld", entry->d_name, bytes);
  }
  closedir(directory);
}

static int watching_live(void) {
  struct player_view view;
  player_read(&view);
  return view.watching_live;
}

static void note(struct report *report, const char *format, ...) {
  char line[256];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof line, format, args);
  va_end(args);
  printf("FREETVBOXD TIMESHIFT_EXPERIMENT %s\n", line);
  if (report->used >= report->size) return;
  const int wrote = snprintf(report->out + report->used, report->size - report->used, "%s\n", line);
  if (wrote > 0) report->used += (size_t)wrote;
}

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "child_limits.h"
#include "ad_scan.h"
#include "ad_scan_rules.h"
#include "library.h"
#include "outside_stream.h"
#include "recording_state.h"
#include "schedule.h"
#include "sensors.h"
#include "settings.h"
#include "tvh.h"

#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define STATE_FILE "/tmp/sda1/freetvbox/ad-scan.state"
#define STATE_TEMP_FILE STATE_FILE ".new"
#define OUTPUT_FILE "/tmp/sda1/freetvbox/ad-scan.out"
#define RUNNER_NAME "freetvbox-web"
#define SCAN_FLAG "--scan-ads"
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=200"
#define TVH_CHECK_SECONDS 30
#define FINISHED_GRACE_SECONDS 60
#define SCAN_NICE 19
#define IOPRIO_WHO_PROCESS 1
#define IOPRIO_CLASS_IDLE 3
#define IOPRIO_CLASS_SHIFT 13
#define OUTPUT_LIMIT (1024 * 1024)
#define EDL_FILE_LIMIT 65536
#define EDL_TEXT_LIMIT (AD_BREAK_LIMIT * 40)
#define PATH_TEXT 640
#define FAILURE_SLOTS 64
#define STATE_SAVE_STEP_SECONDS 15

struct running_scan {
  pid_t pid;
  int paused;
  double cpu_counted;
  char recording[PATH_TEXT];
  char edl[PATH_TEXT];
};

struct failure {
  char recording[PATH_TEXT];
  int count;
};

static ad_scan_standby_fn standby_source;
static struct library_snapshot library;
static struct schedule_snapshot schedule;
static struct running_scan scan;
static struct failure failures[FAILURE_SLOTS];
static long night;
static double night_cpu_seconds;
static double night_cpu_saved;
static int too_hot;
static int tvh_recording = 1;
static int64_t tvh_checked_at;
static int last_verdict = -1;
static volatile int working;

static void *scan_thread(void *argument);
static void check_once(void);
static void run_or_wait(void);
static struct ad_scan_inputs gather_inputs(int64_t now);
static int any_recording_now(void);
static int64_t next_recording_start(int64_t now);
static int tvh_reports_recording(int64_t now);
static void note_verdict(enum ad_scan_verdict verdict, const struct ad_scan_inputs *inputs);
static void pause_scan(void);
static void resume_scan(void);
static void stop_scan(void);
static void start_next_scan(int64_t now);
static const struct ui_recording *next_recording(int64_t now);
static int launch_scan(const char *recording);
static void run_scanner(const char *program, const char *recording);
static int runner_path(char *out, size_t size);
static void count_scan_cpu(void);
static void reap_scan(void);
static void finish_scan(int succeeded);
static int write_edl(const char *edl, const struct ad_break *breaks, int count);
static char *read_text(const char *path, long limit);
static double process_cpu_seconds(pid_t pid);
static double rusage_seconds(const struct rusage *usage);
static void roll_night(int64_t now);
static long utc_offset(int64_t now);
static void load_state(void);
static void save_state(void);
static int failed_too_often(const char *recording);
static void note_failure(const char *recording);
static int host_paths(const char *recording, char *host, char *edl);
static int edl_current(const char *host, const char *edl);
static int modified_time(const char *path, long long *seconds);
static void clear_scan(void);

int ad_scan_start(ad_scan_standby_fn standing_by) {
  standby_source = standing_by;
  load_state();
  unlink(OUTPUT_FILE);
  pthread_t thread;
  if (pthread_create(&thread, NULL, scan_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

int ad_scan_working(void) {
  return working;
}

int ad_scan_read_breaks(const char *recording_path, struct ad_break *breaks, int limit) {
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  if (host_paths(recording_path, host, edl) || !edl_current(host, edl)) return 0;
  char *text = read_text(edl, EDL_FILE_LIMIT);
  if (!text) return 0;
  const int count = ad_breaks_parse_edl(text, breaks, limit);
  free(text);
  return count;
}

void ad_scan_forget(const char *recording_path) {
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  if (!host_paths(recording_path, host, edl)) unlink(edl);
}

static void *scan_thread(void *argument) {
  (void)argument;
  for (;;) {
    check_once();
    sleep(AD_SCAN_CHECK_SECONDS);
  }
  return NULL;
}

static void check_once(void) {
  run_or_wait();
  working = scan.pid && !scan.paused;
}

static void run_or_wait(void) {
  const int64_t now = time(NULL);
  roll_night(now);
  count_scan_cpu();
  reap_scan();
  const struct ad_scan_inputs inputs = gather_inputs(now);
  const enum ad_scan_verdict verdict = ad_scan_decide(&inputs, &too_hot);
  note_verdict(verdict, &inputs);
  if (verdict == AD_SCAN_OFF) {
    stop_scan();
    return;
  }
  if (verdict != AD_SCAN_RUN) {
    pause_scan();
    return;
  }
  if (scan.pid) {
    resume_scan();
    return;
  }
  start_next_scan(now);
}

static struct ad_scan_inputs gather_inputs(int64_t now) {
  struct ad_scan_inputs inputs = {0};
  inputs.enabled = settings_ad_break_detection();
  inputs.now = now;
  if (!inputs.enabled) return inputs;
  inputs.standing_by = (standby_source ? standby_source() : 1) && !outside_stream_active();
  library_copy(&library);
  schedule_copy(&schedule);
  inputs.recording_now = any_recording_now() || tvh_reports_recording(now);
  inputs.next_recording_start = next_recording_start(now);
  inputs.celsius = sensors_box_celsius_now();
  inputs.night_cpu_seconds = night_cpu_seconds;
  return inputs;
}

static int any_recording_now(void) {
  for (int i = 0; i < library.recording_count; i++) {
    if (library.recordings[i].recording_now) return 1;
  }
  for (int i = 0; i < schedule.recording_count; i++) {
    if (schedule.recordings[i].recording_now) return 1;
  }
  return 0;
}

static int64_t next_recording_start(int64_t now) {
  int64_t earliest = 0;
  for (int i = 0; i < schedule.recording_count; i++) {
    const struct ui_scheduled *entry = &schedule.recordings[i];
    if (entry->stop && entry->stop <= now) continue;
    if (!earliest || entry->start < earliest) earliest = entry->start;
  }
  return earliest;
}

static int tvh_reports_recording(int64_t now) {
  if (tvh_checked_at && now - tvh_checked_at < TVH_CHECK_SECONDS) return tvh_recording;
  tvh_checked_at = now;
  cJSON *json = tvh_get_json(UPCOMING_PATH);
  const cJSON *entries = json ? cJSON_GetObjectItemCaseSensitive(json, "entries") : NULL;
  if (!cJSON_IsArray(entries)) {
    cJSON_Delete(json);
    tvh_recording = 1;
    return tvh_recording;
  }
  tvh_recording = 0;
  const cJSON *entry = NULL;
  cJSON_ArrayForEach(entry, entries) {
    if (!strcmp(tvh_string(entry, "sched_status"), "recording")) tvh_recording = 1;
  }
  cJSON_Delete(json);
  return tvh_recording;
}

static void note_verdict(enum ad_scan_verdict verdict, const struct ad_scan_inputs *inputs) {
  if ((int)verdict == last_verdict) return;
  last_verdict = (int)verdict;
  printf("FREETVBOXD AD_SCAN STATE=%s CELSIUS=%d NIGHT_CPU_S=%.0f SCANNING=%d\n",
    ad_scan_verdict_name(verdict), inputs->celsius, night_cpu_seconds, scan.pid != 0);
}

static void pause_scan(void) {
  if (!scan.pid || scan.paused) return;
  if (kill(scan.pid, SIGSTOP) == 0) scan.paused = 1;
  printf("FREETVBOXD AD_SCAN PAUSED PID=%d\n", (int)scan.pid);
}

static void resume_scan(void) {
  if (!scan.pid || !scan.paused) return;
  if (kill(scan.pid, SIGCONT) == 0) scan.paused = 0;
  printf("FREETVBOXD AD_SCAN RESUMED PID=%d\n", (int)scan.pid);
}

static void stop_scan(void) {
  if (!scan.pid) return;
  kill(scan.pid, SIGKILL);
  struct rusage usage;
  if (wait4(scan.pid, NULL, 0, &usage) == scan.pid) {
    night_cpu_seconds += rusage_seconds(&usage) - scan.cpu_counted;
  }
  printf("FREETVBOXD AD_SCAN STOPPED PATH=%s\n", scan.recording);
  unlink(OUTPUT_FILE);
  clear_scan();
  save_state();
}

static void start_next_scan(int64_t now) {
  const struct ui_recording *recording = next_recording(now);
  if (!recording || launch_scan(recording->path)) return;
  printf("FREETVBOXD AD_SCAN STARTED PID=%d PATH=%s\n", (int)scan.pid, scan.recording);
}

static const struct ui_recording *next_recording(int64_t now) {
  const struct ui_recording *newest = NULL;
  for (int i = 0; i < library.recording_count; i++) {
    const struct ui_recording *recording = &library.recordings[i];
    char host[PATH_TEXT];
    char edl[PATH_TEXT];
    if (recording->recording_now || !recording->path[0]) continue;
    if (recording_state_gone(recording->uuid)) continue;
    if (recording->stop_time > now - FINISHED_GRACE_SECONDS) continue;
    if (host_paths(recording->path, host, edl)) continue;
    if (edl_current(host, edl) || access(host, R_OK) != 0) continue;
    if (failed_too_often(recording->path)) continue;
    if (!newest || recording->stop_time > newest->stop_time) newest = recording;
  }
  return newest;
}

static int launch_scan(const char *recording) {
  char program[PATH_MAX];
  char host[PATH_TEXT];
  if (runner_path(program, sizeof program)) return 1;
  if (host_paths(recording, host, scan.edl)) return 1;
  const pid_t child = fork();
  if (child < 0) return 1;
  if (child == 0) run_scanner(program, host);
  scan.pid = child;
  scan.paused = 0;
  scan.cpu_counted = 0;
  snprintf(scan.recording, sizeof scan.recording, "%s", recording);
  return 0;
}

static void run_scanner(const char *program, const char *recording) {
  setpriority(PRIO_PROCESS, 0, SCAN_NICE);
  syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, IOPRIO_CLASS_IDLE << IOPRIO_CLASS_SHIFT);
  prctl(PR_SET_PDEATHSIG, SIGKILL);
  child_limits_expendable(CHILD_LIMITS_AD_SCAN_BYTES);
  const int output = open(OUTPUT_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  const int nothing = open("/dev/null", O_RDWR);
  if (output < 0 || nothing < 0) _exit(126);
  dup2(nothing, 0);
  dup2(output, 1);
  dup2(nothing, 2);
  execl(program, RUNNER_NAME, SCAN_FLAG, recording, (char *)NULL);
  _exit(127);
}

static int runner_path(char *out, size_t size) {
  char self[PATH_MAX];
  const ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1);
  if (length <= 0) return 1;
  self[length] = 0;
  char *slash = strrchr(self, '/');
  if (!slash) return 1;
  *slash = 0;
  const int written = snprintf(out, size, "%s/%s", self, RUNNER_NAME);
  return written < 0 || (size_t)written >= size || access(out, X_OK) != 0;
}

static void count_scan_cpu(void) {
  if (!scan.pid) return;
  const double used = process_cpu_seconds(scan.pid);
  if (used <= scan.cpu_counted) return;
  night_cpu_seconds += used - scan.cpu_counted;
  scan.cpu_counted = used;
  if (night_cpu_seconds - night_cpu_saved >= STATE_SAVE_STEP_SECONDS) save_state();
}

static void reap_scan(void) {
  if (!scan.pid) return;
  int status = 0;
  struct rusage usage;
  const pid_t reaped = wait4(scan.pid, &status, WNOHANG, &usage);
  if (reaped == 0) return;
  if (reaped == scan.pid) night_cpu_seconds += rusage_seconds(&usage) - scan.cpu_counted;
  finish_scan(reaped == scan.pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  unlink(OUTPUT_FILE);
  clear_scan();
  save_state();
}

static void finish_scan(int succeeded) {
  char *output = succeeded ? read_text(OUTPUT_FILE, OUTPUT_LIMIT) : NULL;
  static struct ad_silence silences[AD_SILENCE_LIMIT];
  struct ad_break breaks[AD_BREAK_LIMIT];
  int finished = 0;
  const int silence_count = output
    ? ad_breaks_parse_silences(output, silences, AD_SILENCE_LIMIT, &finished)
    : 0;
  free(output);
  char host[PATH_TEXT];
  char edl[PATH_TEXT];
  const int found = finished ? ad_breaks_find(silences, silence_count, breaks, AD_BREAK_LIMIT) : 0;
  const int still_there = !host_paths(scan.recording, host, edl) && access(host, F_OK) == 0;
  if (!finished || !still_there || write_edl(scan.edl, breaks, found)) {
    note_failure(scan.recording);
    printf("FREETVBOXD AD_SCAN FAILED PATH=%s FINISHED=%d PRESENT=%d\n", scan.recording, finished,
      still_there);
    return;
  }
  printf("FREETVBOXD AD_SCAN DONE PATH=%s SILENCES=%d BREAKS=%d NIGHT_CPU_S=%.0f\n",
    scan.recording, silence_count, found, night_cpu_seconds);
}

static int write_edl(const char *edl, const struct ad_break *breaks, int count) {
  char text[EDL_TEXT_LIMIT];
  if (ad_breaks_format_edl(breaks, count, text, sizeof text)) return 1;
  char temporary[PATH_TEXT + 8];
  snprintf(temporary, sizeof temporary, "%s.new", edl);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  const int written = fputs(text, file) >= 0 && !fflush(file) && !fsync(fileno(file));
  if (fclose(file) != 0 || !written) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, edl) != 0;
}

static char *read_text(const char *path, long limit) {
  FILE *file = fopen(path, "r");
  if (!file) return NULL;
  char *text = malloc((size_t)limit + 1);
  const size_t size = text ? fread(text, 1, (size_t)limit, file) : 0;
  fclose(file);
  if (text) text[size] = 0;
  return text;
}

static double process_cpu_seconds(pid_t pid) {
  char path[48];
  snprintf(path, sizeof path, "/proc/%d/stat", (int)pid);
  char *text = read_text(path, 1024);
  const char *after_name = text ? strrchr(text, ')') : NULL;
  unsigned long user = 0;
  unsigned long system = 0;
  const int read = after_name && sscanf(after_name + 2,
    "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &user, &system) == 2;
  free(text);
  const long ticks = sysconf(_SC_CLK_TCK);
  return read && ticks > 0 ? (double)(user + system) / (double)ticks : 0;
}

static double rusage_seconds(const struct rusage *usage) {
  return usage->ru_utime.tv_sec + usage->ru_stime.tv_sec +
    (usage->ru_utime.tv_usec + usage->ru_stime.tv_usec) / 1e6;
}

static void roll_night(int64_t now) {
  const long current = ad_scan_night_of(now, utc_offset(now));
  if (current == night) return;
  night = current;
  night_cpu_seconds = 0;
  save_state();
}

static long utc_offset(int64_t now) {
  const time_t moment = (time_t)now;
  struct tm local;
  return localtime_r(&moment, &local) ? local.tm_gmtoff : 0;
}

static void load_state(void) {
  FILE *file = fopen(STATE_FILE, "r");
  if (!file) return;
  long saved_night = 0;
  double saved_cpu = 0;
  if (fscanf(file, "night=%ld cpu=%lf", &saved_night, &saved_cpu) == 2 && saved_cpu >= 0) {
    night = saved_night;
    night_cpu_seconds = saved_cpu;
  }
  fclose(file);
}

static void save_state(void) {
  FILE *file = fopen(STATE_TEMP_FILE, "w");
  if (!file) return;
  fprintf(file, "night=%ld cpu=%.0f\n", night, night_cpu_seconds);
  if (fclose(file) == 0) rename(STATE_TEMP_FILE, STATE_FILE);
  night_cpu_saved = night_cpu_seconds;
}

static int failed_too_often(const char *recording) {
  for (int i = 0; i < FAILURE_SLOTS; i++) {
    if (!strcmp(failures[i].recording, recording)) return failures[i].count >= AD_SCAN_FAILURE_LIMIT;
  }
  return 0;
}

static void note_failure(const char *recording) {
  int empty = -1;
  for (int i = 0; i < FAILURE_SLOTS; i++) {
    if (!strcmp(failures[i].recording, recording)) {
      failures[i].count++;
      return;
    }
    if (empty < 0 && !failures[i].recording[0]) empty = i;
  }
  const int slot = empty >= 0 ? empty : 0;
  snprintf(failures[slot].recording, sizeof failures[slot].recording, "%s", recording);
  failures[slot].count = 1;
}

static int host_paths(const char *recording, char *host, char *edl) {
  const int written = snprintf(host, PATH_TEXT, "%s%s", ALPINE_ROOT, recording);
  if (written < 0 || written >= PATH_TEXT || recording[0] != '/') return 1;
  return ad_breaks_edl_path(host, edl, PATH_TEXT);
}

static int edl_current(const char *host, const char *edl) {
  long long recording = 0;
  long long markers = 0;
  if (modified_time(edl, &markers)) return 0;
  return modified_time(host, &recording) || markers >= recording;
}

static int modified_time(const char *path, long long *seconds) {
  struct stat64 status;
  if (syscall(SYS_stat64, path, &status) != 0) return 1;
  *seconds = (long long)status.st_mtime;
  return 0;
}

static void clear_scan(void) {
  memset(&scan, 0, sizeof scan);
}

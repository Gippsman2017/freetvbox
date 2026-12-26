#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bluetooth.h"
#include "bt_service.h"
#include "headphones_capture.h"
#include "headphones_experiment.h"

#define STEP_BYTES 16
#define ADDRESS_BYTES 18
#define COMMAND_BYTES 64
#define SCAN_WAIT_MS 13000
#define CONNECT_WAIT_MS 15000
#define SETTLE_MS 500
#define POLL_MS 250
#define TONE_LONGEST_SECONDS 20
#define TONE_DEFAULT_SECONDS 5
#define TONE_SLACK_MS 4000
#define PROBE_DEFAULT_SECONDS 3
#define PROBE_LONGEST_SECONDS 10
#define LIVE_DEFAULT_SECONDS 30
#define LIVE_LONGEST_SECONDS 300
#define STATUS_BYTES 2048
#define USAGE "Use /experiment/bt-audio?step=status|scan|connect[&address=AA:BB:CC:DD:EE:FF]|" \
  "tone[&seconds=N]|probe[&seconds=N]|live[&seconds=N][&shift=16|8]|stop|disconnect\n"

static void run_bluetooth_step(const char *command, int wait_ms, const char *busy_prefix,
  char *out, size_t size);
static void wait_while_result(const char *busy_prefix, int wait_ms);
static void read_status(char *out, size_t size);
static int read_number(const char *path, const char *name, int fallback, int lowest, int highest);
static void read_text(const char *path, const char *name, char *out, size_t size);
static void append_capture_status(char *out, size_t size);
static void sleep_ms(int ms);

void headphones_experiment_run(const char *path, int playing, char *out, size_t size) {
  char step[STEP_BYTES] = "";
  sscanf(path, "/experiment/bt-audio?step=%15[a-z-]", step);
  char command[COMMAND_BYTES];
  if (!strcmp(step, "status")) {
    read_status(out, size);
    append_capture_status(out, size);
  } else if (!strcmp(step, "scan")) {
    run_bluetooth_step("audio-scan", SCAN_WAIT_MS, "scanning", out, size);
  } else if (!strcmp(step, "connect")) {
    char address[ADDRESS_BYTES] = "";
    read_text(path, "address=", address, sizeof address);
    snprintf(command, sizeof command, "audio-connect %s", address);
    run_bluetooth_step(command, CONNECT_WAIT_MS, "connecting", out, size);
  } else if (!strcmp(step, "tone")) {
    const int seconds = read_number(path, "seconds=", TONE_DEFAULT_SECONDS, 1,
      TONE_LONGEST_SECONDS);
    snprintf(command, sizeof command, "audio-tone %d", seconds);
    run_bluetooth_step(command, seconds * 1000 + TONE_SLACK_MS, "tone_starting", out, size);
  } else if (!strcmp(step, "probe")) {
    const int seconds = read_number(path, "seconds=", PROBE_DEFAULT_SECONDS, 1,
      PROBE_LONGEST_SECONDS);
    headphones_capture_probe(seconds, playing, out, size);
  } else if (!strcmp(step, "live")) {
    const int seconds = read_number(path, "seconds=", LIVE_DEFAULT_SECONDS, 1,
      LIVE_LONGEST_SECONDS);
    const int shift = read_number(path, "shift=", 16, 8, 16) == 8 ? 8 : 16;
    snprintf(command, sizeof command, "audio-live %d", seconds);
    bluetooth_send_audio_command(command);
    headphones_capture_live(seconds, shift, playing, out, size);
  } else if (!strcmp(step, "stop")) {
    headphones_capture_stop();
    run_bluetooth_step("audio-stop", SETTLE_MS * 2, "", out, size);
  } else if (!strcmp(step, "disconnect")) {
    run_bluetooth_step("audio-disconnect", SETTLE_MS * 6, "", out, size);
  } else {
    snprintf(out, size, USAGE);
  }
}

static void run_bluetooth_step(const char *command, int wait_ms, const char *busy_prefix,
  char *out, size_t size) {
  bluetooth_send_audio_command(command);
  sleep_ms(SETTLE_MS);
  if (*busy_prefix) wait_while_result(busy_prefix, wait_ms - SETTLE_MS);
  else sleep_ms(wait_ms - SETTLE_MS);
  read_status(out, size);
}

static void wait_while_result(const char *busy_prefix, int wait_ms) {
  char status[STATUS_BYTES];
  const size_t prefix_length = strlen(busy_prefix);
  for (int waited = 0; waited < wait_ms; waited += POLL_MS) {
    read_status(status, sizeof status);
    const int busy = !strncmp(status, "result=", 7) &&
      !strncmp(status + 7, busy_prefix, prefix_length);
    const int streaming = !strncmp(status, "result=streaming", 16);
    if (!busy && !streaming) return;
    sleep_ms(POLL_MS);
  }
}

static void read_status(char *out, size_t size) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", BT_RUN_DIRECTORY, BT_AUDIO_STATUS_FILE);
  FILE *file = fopen(path, "r");
  if (!file) {
    snprintf(out, size, "result=no_status_file errno=%d (run a step first, or freetvbox-bt "
      "is older than this freetvboxd)\n", errno);
    return;
  }
  const size_t got = fread(out, 1, size - 1, file);
  out[got] = 0;
  fclose(file);
}

static int read_number(const char *path, const char *name, int fallback, int lowest, int highest) {
  char text[16] = "";
  read_text(path, name, text, sizeof text);
  const int value = text[0] ? atoi(text) : fallback;
  return value < lowest || value > highest ? fallback : value;
}

static void read_text(const char *path, const char *name, char *out, size_t size) {
  const char *start = strstr(path, name);
  if (!start) return;
  start += strlen(name);
  size_t length = strcspn(start, "& \r\n");
  if (length >= size) length = size - 1;
  memcpy(out, start, length);
  out[length] = 0;
}

static void append_capture_status(char *out, size_t size) {
  const size_t used = strlen(out);
  if (used + 9 >= size) return;
  memcpy(out + used, "capture ", 9);
  headphones_capture_status(out + used + 8, size - used - 8);
}

static void sleep_ms(int ms) {
  if (ms <= 0) return;
  struct timespec wait = {ms / 1000, (long)(ms % 1000) * 1000000};
  while (nanosleep(&wait, &wait) && errno == EINTR) {}
}

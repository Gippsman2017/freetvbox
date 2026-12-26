#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "install_hold.h"

#define STOPPED_WORD "stopped\n"

static int read_flag(const char *path, char *content, size_t size);
static int rewrite_flag(const char *path, const char *content);

void install_hold_start(struct install_hold *hold, const char *path) {
  memset(hold, 0, sizeof *hold);
  hold->path = path;
  hold->state = INSTALL_HOLD_OFF;
}

enum install_hold_state install_hold_poll(struct install_hold *hold, int64_t now_ms) {
  if (now_ms < hold->next_poll_ms) return hold->state;
  hold->next_poll_ms = now_ms + INSTALL_HOLD_POLL_MS;
  char content[INSTALL_HOLD_CONTENT_BYTES];
  if (read_flag(hold->path, content, sizeof content)) {
    hold->seen = 0;
    hold->state = INSTALL_HOLD_OFF;
    return hold->state;
  }
  if (!hold->seen || strcmp(content, hold->content)) {
    memcpy(hold->content, content, sizeof hold->content);
    hold->changed_ms = now_ms;
    hold->seen = 1;
  }
  const int stopped = !strcmp(content, STOPPED_WORD) ||
    now_ms - hold->changed_ms >= INSTALL_HOLD_STALE_MS;
  hold->state = stopped ? INSTALL_HOLD_STOPPED : INSTALL_HOLD_ON;
  return hold->state;
}

int install_hold_dismiss(struct install_hold *hold) {
  if (hold->state != INSTALL_HOLD_STOPPED) return 0;
  install_hold_clear(hold->path);
  hold->state = INSTALL_HOLD_OFF;
  hold->seen = 0;
  return 1;
}

int install_hold_beat(const char *path, int64_t now_ms) {
  char beat[32];
  snprintf(beat, sizeof beat, "%lld\n", (long long)now_ms);
  return rewrite_flag(path, beat);
}

int install_hold_stop(const char *path) {
  return rewrite_flag(path, STOPPED_WORD);
}

int install_hold_clear(const char *path) {
  return unlink(path) && errno != ENOENT ? -1 : 0;
}

static int rewrite_flag(const char *path, const char *content) {
  const int file = open(path, O_WRONLY | O_TRUNC);
  if (file < 0) return -1;
  const ssize_t length = (ssize_t)strlen(content);
  const ssize_t written = write(file, content, (size_t)length);
  close(file);
  return written == length ? 0 : -1;
}

static int read_flag(const char *path, char *content, size_t size) {
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  const size_t length = fread(content, 1, size - 1, file);
  fclose(file);
  memset(content + length, 0, size - length);
  return 0;
}

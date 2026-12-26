#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include "recording_sharing.h"

#define OFF_MARKER "/tmp/sda1/freetvbox/dlna-disabled"
#define PAUSED_MARKER "/tmp/sda1/freetvbox/dlna-parental"

static const char *off_marker = OFF_MARKER;

static int write_marker(const char *marker);

void recording_sharing_use_marker(const char *marker) {
  off_marker = marker;
}

int recording_sharing_on(void) {
  return access(off_marker, F_OK) != 0;
}

int recording_sharing_set(int on) {
  const int failed = on ? unlink(off_marker) && errno != ENOENT : write_marker(off_marker);
  printf("FREETVBOXD RECORDING_SHARING %s%s\n", on ? "ON" : "OFF", failed ? " FAILED" : "");
  return failed ? -1 : 0;
}

int recording_sharing_pause(int paused) {
  const int failed = paused ? write_marker(PAUSED_MARKER)
    : unlink(PAUSED_MARKER) && errno != ENOENT;
  return failed ? -1 : 0;
}

static int write_marker(const char *marker) {
  const int fd = open(marker, O_WRONLY | O_CREAT, 0644);
  if (fd < 0) return -1;
  close(fd);
  return 0;
}

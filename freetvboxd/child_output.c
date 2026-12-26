#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "child_output.h"
#include "monotonic.h"

#define REAP_STEP_MS 20

static int more_waits(int input, int64_t deadline);
static int ended_by(pid_t child, int64_t deadline);

int child_output_read(pid_t child, int input, int limit_ms, char *out, size_t size) {
  size_t used = 0;
  const int stuck = child_output_read_bytes(child, input, limit_ms, out, size - 1, &used);
  out[used] = 0;
  return stuck;
}

int child_output_read_bytes(pid_t child, int input, int limit_ms, void *out, size_t size,
  size_t *taken) {
  const int64_t deadline = monotonic_ms() + limit_ms;
  size_t used = 0;
  while (used < size) {
    const int64_t left = deadline - monotonic_ms();
    if (left <= 0) break;
    struct pollfd wait = {input, POLLIN, 0};
    const int ready = poll(&wait, 1, (int)left);
    if (ready < 0 && errno == EINTR) continue;
    if (ready <= 0) break;
    const ssize_t got = read(input, (char *)out + used, size - used);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    used += (size_t)got;
  }
  *taken = used;
  if (!(used == size && more_waits(input, deadline)) && ended_by(child, deadline)) return 0;
  kill(child, SIGKILL);
  while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {
  }
  return 1;
}

static int more_waits(int input, int64_t deadline) {
  char extra;
  for (;;) {
    const int64_t left = deadline - monotonic_ms();
    struct pollfd wait = {input, POLLIN, 0};
    const int ready = left > 0 ? poll(&wait, 1, (int)left) : 0;
    if (ready < 0 && errno == EINTR) continue;
    if (ready <= 0) return 0;
    const ssize_t got = read(input, &extra, 1);
    if (got < 0 && errno == EINTR) continue;
    return got > 0;
  }
}

static int ended_by(pid_t child, int64_t deadline) {
  for (;;) {
    const pid_t ended = waitpid(child, NULL, WNOHANG);
    if (ended == child || (ended < 0 && errno != EINTR)) return 1;
    if (monotonic_ms() >= deadline) return 0;
    usleep(REAP_STEP_MS * 1000);
  }
}

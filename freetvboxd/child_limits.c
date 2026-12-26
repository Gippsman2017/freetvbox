#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>
#include "child_limits.h"

static void set_oom_score(const char *score, size_t length);

void child_limits_expendable(long long address_space_bytes) {
  set_oom_score("800", 3);
  if (address_space_bytes <= 0) return;
  const struct rlimit limit = {(rlim_t)address_space_bytes, (rlim_t)address_space_bytes};
  setrlimit(RLIMIT_AS, &limit);
}

void child_limits_ordinary(void) {
  set_oom_score("0", 1);
}

static void set_oom_score(const char *score, size_t length) {
  const int file = open(CHILD_LIMITS_OOM_SCORE_FILE, O_WRONLY);
  if (file < 0) return;
  const ssize_t written = write(file, score, length);
  (void)written;
  close(file);
}

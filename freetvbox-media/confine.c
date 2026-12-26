#define _GNU_SOURCE
#include <grp.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>
#include "confine.h"

#define HIGHEST_INHERITED_FILE 1024

static int set_limit(int what, rlim_t value);

int confine_to(const char *root, int id) {
  setpriority(PRIO_PROCESS, 0, CONFINE_NICE);
  if (getuid()) return 0;
  if (!root || chroot(root) || chdir("/") || setgroups(0, NULL)) return -1;
  if (setresgid(id, id, id) || setresuid(id, id, id)) return -1;
  return getuid() == (uid_t)id && setuid(0) ? 0 : -1;
}

int confine_lock(const struct confine_limits *limits) {
  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) return -1;
  prctl(PR_SET_DUMPABLE, 0);
  prctl(PR_SET_PDEATHSIG, SIGKILL);
  return set_limit(RLIMIT_CORE, 0) || set_limit(RLIMIT_FSIZE, 0) || set_limit(RLIMIT_NPROC, 0) ||
    set_limit(RLIMIT_AS, (rlim_t)limits->memory_mb << 20) ||
    set_limit(RLIMIT_NOFILE, (rlim_t)limits->open_files);
}

void confine_close_from(int first) {
  for (int file = first; file < HIGHEST_INHERITED_FILE; file++) close(file);
}

static int set_limit(int what, rlim_t value) {
  return setrlimit(what, &(struct rlimit){value, value});
}

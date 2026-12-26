#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#define MARKER "/tmp/.freetvbox-boot-started"
#define SCRIPT "/root/freetvbox/boot.sh"
#define COMMITTED "/tmp/.freetvbox-boot-committed"
#define LAUNCH "if sh -n " SCRIPT "; then " \
  "grep -q " COMMITTED " " SCRIPT " || exec sh " SCRIPT "; " \
  "sh " SCRIPT "; case $? in 0|3) exit 0 ;; esac; " \
  "[ -f " COMMITTED " ] && exit 0; fi; " \
  "[ -f " SCRIPT ".good ] && exec sh " SCRIPT ".good"

static int claim_marker(void) {
  const int fd = open(MARKER, O_CREAT | O_EXCL | O_WRONLY, 0644);
  if (fd < 0) return 0;
  close(fd);
  return 1;
}

static void launch_boot_script(void) {
  const pid_t child = fork();
  if (child != 0) return;
  setsid();
  const pid_t grandchild = fork();
  if (grandchild != 0) _exit(0);
  unsetenv("LD_PRELOAD");
  const int null = open("/dev/null", O_RDWR);
  if (null >= 0) {
    dup2(null, 0);
    dup2(null, 1);
    dup2(null, 2);
  }
  execl("/bin/sh", "sh", "-c", LAUNCH, (char *)0);
  _exit(127);
}

__attribute__((constructor)) static void start_freetvbox_boot(void) {
  if (access(SCRIPT, R_OK) != 0) return;
  if (!claim_marker()) return;
  launch_boot_script();
}

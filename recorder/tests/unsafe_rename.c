#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>

#define KEPT 4096
#define REPORT "/tmp/unsafe-renames"

static ino_t written_out[KEPT];
static unsigned count;

static void remember(int fd);
static int was_written_out(const char *path);

int sync_file_range(int fd, off_t offset, off_t bytes, unsigned flags) {
  int (*real)(int, off_t, off_t, unsigned) = dlsym(RTLD_NEXT, "sync_file_range");
  remember(fd);
  return real(fd, offset, bytes, flags);
}

int fsync(int fd) {
  int (*real)(int) = dlsym(RTLD_NEXT, "fsync");
  remember(fd);
  return real(fd);
}

int rename(const char *from, const char *to) {
  int (*real)(const char *, const char *) = dlsym(RTLD_NEXT, "rename");
  if (!was_written_out(from)) {
    FILE *report = fopen(REPORT, "a");
    if (report) fprintf(report, "%s\n", to);
    if (report) fclose(report);
  }
  return real(from, to);
}

static void remember(int fd) {
  struct stat status;
  if (!fstat(fd, &status)) written_out[__sync_fetch_and_add(&count, 1) % KEPT] = status.st_ino;
}

static int was_written_out(const char *path) {
  struct stat status;
  if (stat(path, &status)) return 1;
  for (unsigned i = 0; i < KEPT; i++) if (written_out[i] == status.st_ino) return 1;
  return 0;
}

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <mbedtls/entropy.h>
#include "random_source.h"

#define DEVICE_MAJOR 1
#define SEEDED_DEVICE_MINOR 8
#define FAST_DEVICE_MINOR 9
#define SEEDED_WAIT_MS 10000

static int seeded_device = -1;
static int fast_device = -1;
static int seeded;
static int failed;

int __wrap_mbedtls_platform_entropy_poll(void *context, unsigned char *out, size_t size,
  size_t *written);
static int open_device(const char *path, unsigned minor_number);
static int fill(unsigned char *out, size_t size);
static int fill_from_device(unsigned char *out, size_t size);
static int device_is_seeded(void);

void random_source_open(void) {
  seeded_device = open_device("/dev/random", SEEDED_DEVICE_MINOR);
  fast_device = open_device("/dev/urandom", FAST_DEVICE_MINOR);
}

void random_source_forget_failure(void) {
  failed = 0;
}

int random_source_failed(void) {
  return failed;
}

int __wrap_mbedtls_platform_entropy_poll(void *context, unsigned char *out, size_t size,
  size_t *written) {
  (void)context;
  *written = 0;
  if (fill(out, size)) {
    failed = 1;
    return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
  }
  *written = size;
  return 0;
}

static int open_device(const char *path, unsigned minor_number) {
  const int device = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  struct stat found;
  if (device < 0) return -1;
  if (!fstat(device, &found) && S_ISCHR(found.st_mode) && major(found.st_rdev) == DEVICE_MAJOR &&
    minor(found.st_rdev) == minor_number) return device;
  close(device);
  return -1;
}

static int fill(unsigned char *out, size_t size) {
  size_t used = 0;
  while (used < size) {
    const long got = syscall(SYS_getrandom, out + used, size - used, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got < 0 && errno == ENOSYS) return fill_from_device(out, size);
    if (got <= 0) return -1;
    used += (size_t)got;
  }
  return 0;
}

static int fill_from_device(unsigned char *out, size_t size) {
  if (fast_device < 0 || !device_is_seeded()) return -1;
  size_t used = 0;
  while (used < size) {
    const ssize_t got = read(fast_device, out + used, size - used);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return -1;
    used += (size_t)got;
  }
  return 0;
}

static int device_is_seeded(void) {
  if (seeded || seeded_device < 0) return seeded;
  struct pollfd wait = {seeded_device, POLLIN, 0};
  seeded = poll(&wait, 1, SEEDED_WAIT_MS) == 1 && wait.revents & POLLIN;
  return seeded;
}

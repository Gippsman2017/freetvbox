#include <fcntl.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include "bt_connect_scan.h"
#include "sha256.h"

#define SIGNATURE_BYTES 32

struct code_signature {
  uint32_t address;
  const char *sha256;
};

static const struct code_signature set_conn_scan_params = {
  0x5d89a,
  "56b83b4e88df3cc2cdcc6bbbf7ccbb7bdffb47f70f062ae93cd3137a808b7b20",
};

static const struct code_signature start_auto_conn = {
  0x60594,
  "f3ea10e44ee009ca656f7d7422cc3df82ca8477209afb0ecb825bf299aaacb4d",
};

static enum bt_connect_scan_status open_known_server(const char *memory_path, int flags, int *fd);
static enum bt_connect_scan_status replace_default(int fd, struct bt_connect_scan before,
  struct bt_connect_scan wanted);
static int matches(int fd, const struct code_signature *signature);
static int read_fields(int fd, struct bt_connect_scan *out);
static int write_u16(int fd, uint32_t address, uint16_t value);

enum bt_connect_scan_status bt_connect_scan_set(const char *memory_path,
  struct bt_connect_scan wanted, struct bt_connect_scan *now) {
  *now = (struct bt_connect_scan){0, 0};
  int fd;
  const enum bt_connect_scan_status opened = open_known_server(memory_path, O_RDWR, &fd);
  if (opened != BT_CONNECT_SCAN_SET) return opened;
  struct bt_connect_scan before;
  enum bt_connect_scan_status status = read_fields(fd, &before)
    ? BT_CONNECT_SCAN_NO_MEMORY
    : replace_default(fd, before, wanted);
  if (read_fields(fd, now)) status = BT_CONNECT_SCAN_NO_MEMORY;
  const int took = now->interval == wanted.interval && now->window == wanted.window;
  if (status == BT_CONNECT_SCAN_SET && !took) status = BT_CONNECT_SCAN_WRITE_FAILED;
  close(fd);
  return status;
}

enum bt_connect_scan_status bt_connect_scan_read(const char *memory_path,
  struct bt_connect_scan *now) {
  *now = (struct bt_connect_scan){0, 0};
  int fd;
  const enum bt_connect_scan_status opened = open_known_server(memory_path, O_RDONLY, &fd);
  if (opened != BT_CONNECT_SCAN_SET) return opened;
  const int failed = read_fields(fd, now);
  close(fd);
  return failed ? BT_CONNECT_SCAN_NO_MEMORY : BT_CONNECT_SCAN_SET;
}

const char *bt_connect_scan_status_name(enum bt_connect_scan_status status) {
  switch (status) {
    case BT_CONNECT_SCAN_SET: return "set";
    case BT_CONNECT_SCAN_NO_MEMORY: return "no_memory";
    case BT_CONNECT_SCAN_UNKNOWN_SERVER: return "unknown_server";
    case BT_CONNECT_SCAN_NOT_DEFAULT: return "not_default";
    case BT_CONNECT_SCAN_WRITE_FAILED: return "write_failed";
  }
  return "unknown";
}

static enum bt_connect_scan_status open_known_server(const char *memory_path, int flags, int *fd) {
  *fd = open(memory_path, flags);
  if (*fd < 0) return BT_CONNECT_SCAN_NO_MEMORY;
  if (matches(*fd, &set_conn_scan_params) && matches(*fd, &start_auto_conn)) {
    return BT_CONNECT_SCAN_SET;
  }
  close(*fd);
  *fd = -1;
  return BT_CONNECT_SCAN_UNKNOWN_SERVER;
}

static enum bt_connect_scan_status replace_default(int fd, struct bt_connect_scan before,
  struct bt_connect_scan wanted) {
  const int is_wanted = before.interval == wanted.interval && before.window == wanted.window;
  if (is_wanted) return BT_CONNECT_SCAN_SET;
  const int is_default = before.interval == BT_CONNECT_SCAN_UNSET &&
    before.window == BT_CONNECT_SCAN_UNSET;
  if (!is_default) return BT_CONNECT_SCAN_NOT_DEFAULT;
  const int failed = write_u16(fd, BT_CONNECT_SCAN_WINDOW_ADDRESS, wanted.window) ||
    write_u16(fd, BT_CONNECT_SCAN_INTERVAL_ADDRESS, wanted.interval);
  return failed ? BT_CONNECT_SCAN_WRITE_FAILED : BT_CONNECT_SCAN_SET;
}

static int matches(int fd, const struct code_signature *signature) {
  uint8_t live[SIGNATURE_BYTES];
  const ssize_t got = pread(fd, live, sizeof live, (off_t)signature->address);
  if (got != (ssize_t)sizeof live) return 0;
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, live, sizeof live);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  return !strcmp(hex, signature->sha256);
}

static int read_fields(int fd, struct bt_connect_scan *out) {
  uint8_t bytes[4];
  if (pread(fd, bytes, sizeof bytes, (off_t)BT_CONNECT_SCAN_INTERVAL_ADDRESS) != sizeof bytes) {
    return 1;
  }
  out->interval = (uint16_t)(bytes[0] | bytes[1] << 8);
  out->window = (uint16_t)(bytes[2] | bytes[3] << 8);
  return 0;
}

static int write_u16(int fd, uint32_t address, uint16_t value) {
  const uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
  return pwrite(fd, bytes, sizeof bytes, (off_t)address) != sizeof bytes;
}

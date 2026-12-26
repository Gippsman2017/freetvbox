#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "pin_gate.h"

#define FAIR_DRAW_LIMIT 4294000000U

static int same_text(const char *a, const char *b, size_t length);
static int window_full(const struct pin_gate *gate, long now, long *oldest);
static void start_lockout(struct pin_gate *gate, long now);
static int random_bytes(void *out, size_t size);

int pin_gate_issue(struct pin_gate *gate, long now, int life_seconds,
  char pin[PIN_GATE_DIGITS + 1]) {
  uint32_t draw = UINT32_MAX;
  while (draw >= FAIR_DRAW_LIMIT) {
    if (random_bytes(&draw, sizeof draw)) return -1;
  }
  snprintf(gate->pin, sizeof gate->pin, "%06u", (unsigned)(draw % 1000000U));
  gate->expires_at = now + life_seconds;
  gate->code_wrongs = 0;
  memcpy(pin, gate->pin, sizeof gate->pin);
  return 0;
}

enum pin_gate_answer pin_gate_check(struct pin_gate *gate, long now, const char *pin,
  int *retry_after_seconds) {
  pin_gate_settle(gate, now);
  *retry_after_seconds = pin_gate_wait_seconds(gate, now);
  if (*retry_after_seconds) return PIN_GATE_LOCKED;
  if (!pin_gate_active(gate, now)) return PIN_GATE_NO_PIN;
  const int matches = pin && strlen(pin) == PIN_GATE_DIGITS &&
    same_text(pin, gate->pin, PIN_GATE_DIGITS);
  if (matches) {
    pin_gate_clear(gate);
    return PIN_GATE_MATCH;
  }
  gate->failures[gate->failure_next] = now;
  gate->failure_next = (gate->failure_next + 1) % PIN_GATE_ATTEMPTS;
  gate->code_wrongs++;
  gate->failure_total++;
  gate->last_failure_at = now;
  if (gate->lockouts && gate->failure_total >= PIN_GATE_ATTEMPTS) start_lockout(gate, now);
  if (gate->wrong_limit && gate->code_wrongs >= gate->wrong_limit) pin_gate_clear(gate);
  *retry_after_seconds = pin_gate_wait_seconds(gate, now);
  if (*retry_after_seconds) pin_gate_clear(gate);
  return PIN_GATE_WRONG;
}

int pin_gate_wait_seconds(const struct pin_gate *gate, long now) {
  if (gate->lockouts) return gate->locked_until > now ? (int)(gate->locked_until - now) : 0;
  long oldest = now;
  if (!window_full(gate, now, &oldest)) return 0;
  return (int)(oldest + gate->window_seconds - now);
}

static int window_full(const struct pin_gate *gate, long now, long *oldest) {
  int recent = 0;
  for (int i = 0; i < PIN_GATE_ATTEMPTS; i++) {
    const long failed_at = gate->failures[i];
    if (!failed_at || now - failed_at >= gate->window_seconds) continue;
    recent++;
    if (failed_at < *oldest) *oldest = failed_at;
  }
  return recent >= PIN_GATE_ATTEMPTS;
}

static void start_lockout(struct pin_gate *gate, long now) {
  const int level = gate->lockout_level < gate->lockout_count
    ? gate->lockout_level
    : gate->lockout_count - 1;
  gate->locked_until = now + gate->lockouts[level];
  if (gate->lockout_level < gate->lockout_count) gate->lockout_level++;
  gate->failure_total = 0;
  memset(gate->failures, 0, sizeof gate->failures);
  pin_gate_clear(gate);
}

void pin_gate_settle(struct pin_gate *gate, long now) {
  if (!gate->decay_seconds || !gate->last_failure_at || gate->locked_until > now) return;
  const long quiet = now - (gate->locked_until > gate->last_failure_at
    ? gate->locked_until
    : gate->last_failure_at);
  if (quiet < gate->decay_seconds) return;
  const long steps = quiet / gate->decay_seconds;
  gate->lockout_level = steps >= gate->lockout_level ? 0 : gate->lockout_level - (int)steps;
  gate->failure_total = 0;
  gate->last_failure_at = gate->lockout_level ? now : 0;
}

int pin_gate_active(const struct pin_gate *gate, long now) {
  return gate->pin[0] && now < gate->expires_at;
}

void pin_gate_clear(struct pin_gate *gate) {
  memset(gate->pin, 0, sizeof gate->pin);
}

long pin_gate_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long)now.tv_sec + 1;
}

static int same_text(const char *a, const char *b, size_t length) {
  unsigned char difference = 0;
  for (size_t i = 0; i < length; i++) difference |= (unsigned char)(a[i] ^ b[i]);
  return difference == 0;
}

static int random_bytes(void *out, size_t size) {
  const int fd = open("/dev/urandom", O_RDONLY);
  if (fd < 0) return -1;
  size_t have = 0;
  while (have < size) {
    const ssize_t got = read(fd, (unsigned char *)out + have, size - have);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    have += (size_t)got;
  }
  close(fd);
  return have == size ? 0 : -1;
}

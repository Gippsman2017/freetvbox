#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "computer_pairing.h"

#define START_GAP_SECONDS 5
#define TAILNET_NETWORK 0x64400000u
#define TAILNET_MASK 0xffc00000u
#define JSON_TYPE "application/json"

static pthread_mutex_t pairing_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t answered = PTHREAD_COND_INITIALIZER;
static const int lockouts[] = COMPUTER_PAIRING_LOCKOUTS;
#define FRESH_GATE {.window_seconds = COMPUTER_PAIRING_WINDOW_SECONDS, .lockouts = lockouts, \
  .lockout_count = (int)(sizeof lockouts / sizeof lockouts[0]), \
  .wrong_limit = COMPUTER_PAIRING_WRONG_LIMIT, .decay_seconds = COMPUTER_PAIRING_DECAY_SECONDS}
static const struct pin_gate fresh_gate = FRESH_GATE;
static struct pin_gate gate = FRESH_GATE;
static struct computer_pairing_hooks hooks;
static long last_start_at = -START_GAP_SECONDS;
static int confirm_waiting;
static int confirm_answer;
static char started_by[COMPUTER_PAIRING_WHO_LIMIT];

static enum computer_pairing_answer confirm_then_add(const char *key, const char *name,
  const char *address);
static int wait_for_answer(void);
static enum computer_pairing_answer add_key(const char *key, const char *name,
  const char *address);
static const char *header_value(const char *request_text, const char *name);
static void clean_name(const char *name, char *out, size_t size);
static void load_state(void);
static void save_state(void);
static long wall_offset(void);
static long now_seconds(void);
static long wall_seconds(void);

void computer_pairing_configure(const struct computer_pairing_hooks *chosen) {
  pthread_mutex_lock(&pairing_lock);
  hooks = *chosen;
  gate = fresh_gate;
  load_state();
  pthread_mutex_unlock(&pairing_lock);
}

enum computer_pairing_answer computer_pairing_start(const char *name, const char *address,
  int *retry_after_seconds) {
  pthread_mutex_lock(&pairing_lock);
  const long now = now_seconds();
  enum computer_pairing_answer answer = COMPUTER_PAIRING_SHOWN;
  pin_gate_settle(&gate, now);
  *retry_after_seconds = pin_gate_wait_seconds(&gate, now);
  char pin[PIN_GATE_DIGITS + 1];
  if (*retry_after_seconds) answer = COMPUTER_PAIRING_LOCKED;
  else if (hooks.standing_by && hooks.standing_by()) answer = COMPUTER_PAIRING_STANDBY;
  else if (confirm_waiting || (pin_gate_active(&gate, now) &&
    now - last_start_at < START_GAP_SECONDS)) {
    answer = COMPUTER_PAIRING_TOO_SOON;
  } else if (pin_gate_issue(&gate, now, COMPUTER_PAIRING_SECONDS, pin)) {
    answer = COMPUTER_PAIRING_FAILED;
  }
  if (answer == COMPUTER_PAIRING_SHOWN) {
    last_start_at = now;
    snprintf(started_by, sizeof started_by, "%s", address ? address : "");
    save_state();
    char who[COMPUTER_PAIRING_WHO_LIMIT];
    computer_pairing_describe(name, address, who, sizeof who);
    if (hooks.show) hooks.show(pin, who);
    printf("FREETVBOXD COMPUTER_PAIRING SHOWN FOR=%s\n", who);
  }
  memset(pin, 0, sizeof pin);
  pthread_mutex_unlock(&pairing_lock);
  return answer;
}

enum computer_pairing_answer computer_pairing_finish(const char *pin, const char *key,
  const char *name, const char *address, int *retry_after_seconds) {
  pthread_mutex_lock(&pairing_lock);
  const long now = now_seconds();
  const int was_active = pin_gate_active(&gate, now);
  *retry_after_seconds = 0;
  if (hooks.standing_by && hooks.standing_by()) {
    pthread_mutex_unlock(&pairing_lock);
    return COMPUTER_PAIRING_STANDBY;
  }
  if (was_active && strcmp(address ? address : "", started_by)) {
    printf("FREETVBOXD COMPUTER_PAIRING FINISH REFUSED OTHER_ADDRESS\n");
    pthread_mutex_unlock(&pairing_lock);
    return COMPUTER_PAIRING_WRONG_CODE;
  }
  const enum pin_gate_answer checked = pin_gate_check(&gate, now, pin, retry_after_seconds);
  static const enum computer_pairing_answer answers[] = {
    [PIN_GATE_MATCH] = COMPUTER_PAIRING_ADDED, [PIN_GATE_LOCKED] = COMPUTER_PAIRING_LOCKED,
    [PIN_GATE_NO_PIN] = COMPUTER_PAIRING_NO_CODE, [PIN_GATE_WRONG] = COMPUTER_PAIRING_WRONG_CODE,
  };
  enum computer_pairing_answer answer = answers[checked];
  if (checked == PIN_GATE_MATCH) answer = confirm_then_add(key, name, address);
  else if (was_active && !pin_gate_active(&gate, now) && hooks.hide) hooks.hide();
  if (checked == PIN_GATE_WRONG) save_state();
  printf("FREETVBOXD COMPUTER_PAIRING FINISH ANSWER=%d\n", answer);
  pthread_mutex_unlock(&pairing_lock);
  return answer;
}

void computer_pairing_confirmed(int accepted) {
  pthread_mutex_lock(&pairing_lock);
  if (confirm_waiting) {
    confirm_answer = accepted ? 1 : -1;
    pthread_cond_broadcast(&answered);
  }
  pthread_mutex_unlock(&pairing_lock);
}

int computer_pairing_headers_ok(const char *request_text) {
  if (header_value(request_text, "Origin")) return 0;
  const char *type = header_value(request_text, "Content-Type");
  if (!type || strncasecmp(type, JSON_TYPE, strlen(JSON_TYPE))) return 0;
  const char after = type[strlen(JSON_TYPE)];
  return after == '\r' || after == ';' || after == ' ' || !after;
}

void computer_pairing_describe(const char *name, const char *address, char *out, size_t size) {
  char clean[COMPUTER_PAIRING_NAME_LIMIT + 1];
  clean_name(name, clean, sizeof clean);
  const char *shown = address && address[0] ? address : "an unknown address";
  if (clean[0]) snprintf(out, size, "%s (%s)", shown, clean);
  else snprintf(out, size, "%s", shown);
}

int computer_pairing_allowed_peer(unsigned address, int from_this_box) {
  if (from_this_box || !address) return 0;
  if ((address & TAILNET_MASK) == TAILNET_NETWORK) return 0;
  return hooks.lan_contains && hooks.lan_contains(address);
}

static enum computer_pairing_answer confirm_then_add(const char *key, const char *name,
  const char *address) {
  char who[COMPUTER_PAIRING_WHO_LIMIT];
  computer_pairing_describe(name, address, who, sizeof who);
  confirm_waiting = 1;
  confirm_answer = 0;
  if (hooks.confirm) hooks.confirm(who);
  const int accepted = wait_for_answer() > 0;
  confirm_waiting = 0;
  if (hooks.hide) hooks.hide();
  if (!accepted) return COMPUTER_PAIRING_DECLINED;
  char clean[COMPUTER_PAIRING_NAME_LIMIT + 1];
  clean_name(name, clean, sizeof clean);
  return add_key(key, clean[0] ? clean : "Computer", address);
}

static int wait_for_answer(void) {
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += COMPUTER_PAIRING_CONFIRM_SECONDS;
  while (!confirm_answer) {
    if (pthread_cond_timedwait(&answered, &pairing_lock, &until) == ETIMEDOUT) break;
  }
  return confirm_answer;
}

static enum computer_pairing_answer add_key(const char *key, const char *name,
  const char *address) {
  if (!hooks.add_key) return COMPUTER_PAIRING_FAILED;
  const enum developer_add_result added = hooks.add_key(key, name, address);
  if (added == DEVELOPER_ADDED) return COMPUTER_PAIRING_ADDED;
  if (added == DEVELOPER_ALREADY_ADDED) return COMPUTER_PAIRING_ALREADY_ADDED;
  if (added == DEVELOPER_INVALID_KEY) return COMPUTER_PAIRING_BAD_KEY;
  return COMPUTER_PAIRING_FAILED;
}

static const char *header_value(const char *request_text, const char *name) {
  const char *end = strstr(request_text, "\r\n\r\n");
  const size_t length = strlen(name);
  for (const char *line = strstr(request_text, "\r\n"); line && (!end || line < end);
    line = strstr(line + 2, "\r\n")) {
    if (strncasecmp(line + 2, name, length) || line[2 + length] != ':') continue;
    const char *value = line + 3 + length;
    while (*value == ' ' || *value == '\t') value++;
    return value;
  }
  return NULL;
}

static void clean_name(const char *name, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = name ? name : ""; *at && used + 1 < size; at++) {
    const char c = *at;
    const int allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
      (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '-';
    if (allowed) out[used++] = c;
  }
  while (used && out[used - 1] == ' ') used--;
  out[used] = 0;
}

static void load_state(void) {
  if (!hooks.state_path) return;
  FILE *file = fopen(hooks.state_path, "r");
  if (!file) return;
  int level = 0;
  int total = 0;
  long locked_until = 0;
  long last_failure = 0;
  if (fscanf(file, "%d %d %ld %ld", &level, &total, &locked_until, &last_failure) == 4 &&
    level >= 0 && level <= gate.lockout_count && total >= 0 && total < PIN_GATE_ATTEMPTS) {
    const long now = now_seconds();
    const long floor = hooks.clock_floor ? hooks.clock_floor : COMPUTER_PAIRING_CLOCK_FLOOR;
    const long longest = gate.lockouts[gate.lockout_count - 1];
    gate.lockout_level = level;
    gate.failure_total = total;
    gate.locked_until = 0;
    gate.last_failure_at = last_failure || level ? now : 0;
    if (wall_seconds() < floor) {
      const int index = level > 0 ? level - 1 : 0;
      if (locked_until) gate.locked_until = now + gate.lockouts[index];
    } else if (locked_until) {
      const long remaining = locked_until - wall_seconds();
      gate.locked_until = remaining > 0 ? now + (remaining < longest ? remaining : longest) : 0;
    }
  }
  fclose(file);
}

static void save_state(void) {
  if (!hooks.state_path) return;
  char temporary[512];
  snprintf(temporary, sizeof temporary, "%s.new", hooks.state_path);
  FILE *file = fopen(temporary, "w");
  if (!file) return;
  const long offset = wall_offset();
  fprintf(file, "%d %d %ld %ld\n", gate.lockout_level, gate.failure_total,
    gate.locked_until ? gate.locked_until + offset : 0,
    gate.last_failure_at ? gate.last_failure_at + offset : 0);
  const int failed = fflush(file) || fsync(fileno(file));
  fclose(file);
  if (failed || rename(temporary, hooks.state_path)) remove(temporary);
}

static long wall_offset(void) {
  return wall_seconds() - now_seconds();
}

static long now_seconds(void) {
  return hooks.monotonic_seconds ? hooks.monotonic_seconds() : pin_gate_now();
}

static long wall_seconds(void) {
  return hooks.wall_seconds ? hooks.wall_seconds() : (long)time(NULL);
}

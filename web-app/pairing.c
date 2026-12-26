#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../freetvboxd/pin_gate.h"
#include "pairing.h"

#define TOKENS_FILE "tokens.txt"
#define LABEL_LIMIT 40
#define START_GAP_SECONDS 5
#define LINE_LIMIT 256

static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static char tokens_path[512];
static struct pin_gate gate = {.window_seconds = PAIRING_ATTEMPT_WINDOW_SECONDS};
static int pin_on_tv;
static long last_start_at = -START_GAP_SECONDS;

static int random_bytes(void *out, size_t size);
static int make_directory_path(const char *path);
static int tv_pin_showing(long now);
static enum pairing_result replace_pin(long now, char pin[PAIRING_PIN_DIGITS + 1]);
static int same_text(const char *a, const char *b, size_t length);
static int valid_token_text(const char *token);
static void clean_label(const char *label, char *out, size_t size);
static int create_token(const char *label, char token[PAIRING_TOKEN_HEX + 1]);
static int rewrite_without(const char *token);

int pairing_init(const char *data_dir) {
  if (snprintf(tokens_path, sizeof tokens_path, "%s/%s", data_dir, TOKENS_FILE) >=
    (int)sizeof tokens_path) return -1;
  return make_directory_path(data_dir);
}

enum pairing_result pairing_start(char pin[PAIRING_PIN_DIGITS + 1]) {
  pthread_mutex_lock(&state_lock);
  const long now = pin_gate_now();
  enum pairing_result result = PAIRING_OK;
  if (pin_gate_wait_seconds(&gate, now)) result = PAIRING_LOCKED;
  else if (tv_pin_showing(now) && now - last_start_at < START_GAP_SECONDS) {
    result = PAIRING_TOO_SOON;
  }
  else result = replace_pin(now, pin);
  if (result == PAIRING_OK) {
    last_start_at = now;
    pin_on_tv = 1;
  }
  pthread_mutex_unlock(&state_lock);
  return result;
}

enum pairing_result pairing_invite(char pin[PAIRING_PIN_DIGITS + 1], int *replaced_tv_pin) {
  pthread_mutex_lock(&state_lock);
  const long now = pin_gate_now();
  const int tv_pin_live = tv_pin_showing(now);
  *replaced_tv_pin = 0;
  enum pairing_result result = PAIRING_LOCKED;
  if (!pin_gate_wait_seconds(&gate, now)) result = replace_pin(now, pin);
  if (result == PAIRING_OK) {
    *replaced_tv_pin = tv_pin_live;
    pin_on_tv = 0;
  }
  pthread_mutex_unlock(&state_lock);
  return result;
}

enum pairing_result pairing_redeem(const char *pin, const char *label,
  char token[PAIRING_TOKEN_HEX + 1], int *retry_after_seconds) {
  pthread_mutex_lock(&state_lock);
  const long now = pin_gate_now();
  static const enum pairing_result results[] = {
    [PIN_GATE_MATCH] = PAIRING_OK, [PIN_GATE_LOCKED] = PAIRING_LOCKED,
    [PIN_GATE_NO_PIN] = PAIRING_NO_PIN, [PIN_GATE_WRONG] = PAIRING_WRONG_PIN,
  };
  enum pairing_result result = results[pin_gate_check(&gate, now, pin, retry_after_seconds)];
  if (result == PAIRING_OK && create_token(label, token)) result = PAIRING_FAILED;
  pthread_mutex_unlock(&state_lock);
  return result;
}

int pairing_token_valid(const char *token) {
  if (!valid_token_text(token)) return 0;
  pthread_mutex_lock(&state_lock);
  FILE *file = fopen(tokens_path, "r");
  int found = 0;
  char line[LINE_LIMIT];
  while (file && fgets(line, sizeof line, file)) {
    if (strlen(line) > PAIRING_TOKEN_HEX && line[PAIRING_TOKEN_HEX] == ' ' &&
      same_text(line, token, PAIRING_TOKEN_HEX)) found = 1;
  }
  if (file) fclose(file);
  pthread_mutex_unlock(&state_lock);
  return found;
}

int pairing_new_token(const char *label, char token[PAIRING_TOKEN_HEX + 1]) {
  pthread_mutex_lock(&state_lock);
  const int failed = create_token(label, token);
  pthread_mutex_unlock(&state_lock);
  return failed;
}

int pairing_forget(const char *token) {
  if (!valid_token_text(token)) return -1;
  pthread_mutex_lock(&state_lock);
  const int failed = rewrite_without(token);
  pthread_mutex_unlock(&state_lock);
  return failed;
}

int pairing_forget_all(void) {
  if (unlink(tokens_path) && errno != ENOENT) return -1;
  return 0;
}

int pairing_list(void) {
  FILE *file = fopen(tokens_path, "r");
  if (!file) return 0;
  char line[LINE_LIMIT];
  int count = 0;
  while (fgets(line, sizeof line, file)) {
    char token[PAIRING_TOKEN_HEX + 1];
    long created = 0;
    char label[LABEL_LIMIT + 1] = "";
    if (sscanf(line, "%64s %ld %40[^\n]", token, &created, label) < 2) continue;
    const time_t when = (time_t)created;
    char date[32];
    strftime(date, sizeof date, "%Y-%m-%d %H:%M", localtime(&when));
    printf("%.8s  %s  %s\n", token, date, label);
    count++;
  }
  fclose(file);
  return count;
}

static int create_token(const char *label, char token[PAIRING_TOKEN_HEX + 1]) {
  unsigned char bytes[PAIRING_TOKEN_HEX / 2];
  if (random_bytes(bytes, sizeof bytes)) return -1;
  for (size_t i = 0; i < sizeof bytes; i++) snprintf(token + i * 2, 3, "%02x", bytes[i]);
  char clean[LABEL_LIMIT + 1];
  clean_label(label, clean, sizeof clean);
  const int fd = open(tokens_path, O_WRONLY | O_APPEND | O_CREAT, 0600);
  if (fd < 0) return -1;
  char line[LINE_LIMIT];
  const int length = snprintf(line, sizeof line, "%s %ld %s\n", token, (long)time(NULL), clean);
  const int failed = write(fd, line, (size_t)length) != length;
  fsync(fd);
  close(fd);
  return failed ? -1 : 0;
}

static int rewrite_without(const char *token) {
  char temporary[sizeof tokens_path + 8];
  snprintf(temporary, sizeof temporary, "%s.new", tokens_path);
  FILE *source = fopen(tokens_path, "r");
  if (!source) return 0;
  const int fd = open(temporary, O_WRONLY | O_TRUNC | O_CREAT, 0600);
  FILE *target = fd < 0 ? NULL : fdopen(fd, "w");
  if (!target) {
    if (fd >= 0) close(fd);
    fclose(source);
    return -1;
  }
  char line[LINE_LIMIT];
  while (fgets(line, sizeof line, source)) {
    if (!same_text(line, token, PAIRING_TOKEN_HEX)) fputs(line, target);
  }
  fclose(source);
  const int failed = fflush(target) || fsync(fileno(target));
  fclose(target);
  if (failed || rename(temporary, tokens_path)) {
    unlink(temporary);
    return -1;
  }
  return 0;
}

static int tv_pin_showing(long now) {
  return pin_on_tv && pin_gate_active(&gate, now);
}

static enum pairing_result replace_pin(long now, char pin[PAIRING_PIN_DIGITS + 1]) {
  return pin_gate_issue(&gate, now, PAIRING_PIN_SECONDS, pin) ? PAIRING_FAILED : PAIRING_OK;
}

static int same_text(const char *a, const char *b, size_t length) {
  unsigned char difference = 0;
  for (size_t i = 0; i < length; i++) difference |= (unsigned char)(a[i] ^ b[i]);
  return difference == 0;
}

static int valid_token_text(const char *token) {
  return strlen(token) == PAIRING_TOKEN_HEX &&
    strspn(token, "0123456789abcdef") == PAIRING_TOKEN_HEX;
}

static void clean_label(const char *label, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = label ? label : ""; *at && used + 1 < size; at++) {
    const unsigned char c = (unsigned char)*at;
    if (isalnum(c) || strchr(" -._'", c)) out[used++] = (char)c;
  }
  out[used] = 0;
  if (!used) snprintf(out, size, "device");
}

static int make_directory_path(const char *path) {
  char partial[512];
  snprintf(partial, sizeof partial, "%s", path);
  for (char *at = partial + 1; *at; at++) {
    if (*at != '/') continue;
    *at = 0;
    if (mkdir(partial, 0755) && errno != EEXIST) return -1;
    *at = '/';
  }
  if (mkdir(partial, 0700) && errno != EEXIST) return -1;
  return 0;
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


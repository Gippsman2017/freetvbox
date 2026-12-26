#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "agent_access.h"
#include "sha256.h"

#define KEYS_FILE_NAME "keys"
#define SWITCH_FILE_NAME "access"
#define PATH_LIMIT 256
#define HASH_DIGITS (2 * SHA256_BYTES)
#define FILE_HEADER "freetvbox-agents 1"
#define LINE_LIMIT (AGENT_ID_DIGITS + HASH_DIGITS + 64 + UI_AGENT_NAME_BYTES)
#define TEXT_LIMIT (LINE_LIMIT * (AGENT_LIMIT + 2))
#define SWITCH_TEXT_LIMIT 64

struct stored_agent {
  struct agent agent;
  char hash[HASH_DIGITS + 1];
};

static pthread_mutex_t switches_write_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t keys_write_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char folder[PATH_LIMIT - 16];
static struct stored_agent stored[AGENT_LIMIT];
static int stored_count;
static int enabled;
static int delete_allowed;
static int use_unsaved;
static unsigned generation;

static void set_switches(int access, int deletes);
static void load_switches(void);
static void load_keys(void);
static int read_agents(char *text, struct stored_agent *out);
static int read_agent(const char *line, struct stored_agent *out);
static int all_hex(const char *text, size_t length);
static int save_switches(int access, int deletes);
static char *keys_text(int count);
static int save_keys_text(char *text);
static int find_agent(const char *id);
static void save_use(void);
static int save_text(const char *name, const char *text);
static int rewrite_text(const char *name, const char *text);
static int remove_file(const char *name);
static int read_text(const char *name, char *out, size_t size);
static void path_of(const char *name, char *out);
static void sync_folder(void);
static int write_whole(int file, const char *text, size_t size);
static int random_hex(char *out, size_t digits);
static void hash_of(const char *key, char out[HASH_DIGITS + 1]);
static int same_hash(const char *one, const char *other);
static int note_use(struct stored_agent *used, int64_t now);
static int name_in_use(const char *name);

void agent_access_start(const char *directory) {
  pthread_mutex_lock(&lock);
  snprintf(folder, sizeof folder, "%s", directory);
  if (mkdir(folder, 0700) && errno != EEXIST) {
    printf("FREETVBOXD AGENTS MKDIR_FAILED errno=%d\n", errno);
  }
  load_switches();
  load_keys();
  generation++;
  printf("FREETVBOXD AGENTS START ENABLED=%d DELETE=%d KEYS=%d\n", enabled, delete_allowed,
    stored_count);
  pthread_mutex_unlock(&lock);
}

void agent_access_view(struct agent_access_view *view) {
  memset(view, 0, sizeof *view);
  pthread_mutex_lock(&lock);
  view->enabled = enabled;
  view->delete_allowed = delete_allowed;
  view->count = stored_count;
  view->generation = generation;
  for (int i = 0; i < stored_count; i++) view->agents[i] = stored[i].agent;
  pthread_mutex_unlock(&lock);
}

int agent_access_enabled(void) {
  pthread_mutex_lock(&lock);
  const int on = enabled;
  pthread_mutex_unlock(&lock);
  return on;
}

int agent_access_delete_allowed(void) {
  pthread_mutex_lock(&lock);
  const int allowed = delete_allowed;
  pthread_mutex_unlock(&lock);
  return allowed;
}

enum agent_access_answer agent_access_admits(const char *id) {
  pthread_mutex_lock(&lock);
  const enum agent_access_answer answer = !enabled ? AGENT_ACCESS_OFF
    : id[0] && find_agent(id) < 0 ? AGENT_ACCESS_UNKNOWN : AGENT_ACCESS_OK;
  pthread_mutex_unlock(&lock);
  return answer;
}

int agent_access_set_enabled(int wanted) {
  pthread_mutex_lock(&switches_write_lock);
  if (!wanted) set_switches(0, 0);
  const int failed = save_switches(wanted, wanted && agent_access_delete_allowed());
  if (wanted) set_switches(!failed, !failed && agent_access_delete_allowed());
  printf("FREETVBOXD AGENTS ENABLED=%d SAVE_FAILED=%d\n", wanted && !failed, failed != 0);
  pthread_mutex_unlock(&switches_write_lock);
  return failed;
}

int agent_access_set_delete(int allowed) {
  pthread_mutex_lock(&switches_write_lock);
  const int on = agent_access_enabled();
  const int refused = allowed && !on;
  if (!allowed) set_switches(on, 0);
  const int failed = refused || save_switches(on, allowed != 0);
  if (allowed) set_switches(on, !failed);
  printf("FREETVBOXD AGENTS DELETE=%d FAILED=%d\n", allowed && !failed, failed != 0);
  pthread_mutex_unlock(&switches_write_lock);
  return failed ? -1 : 0;
}

enum agent_access_answer agent_access_add(const char *name, int64_t now, struct agent *added,
  char key[AGENT_KEY_SIZE]) {
  struct stored_agent fresh = {.agent = {.added_at = now}};
  const int named = ui_agent_name_clean(name, fresh.agent.name, sizeof fresh.agent.name) > 0;
  const int refused = !named || !ui_agent_name_allowed(fresh.agent.name) ||
    ui_agent_name_taken_by_box(fresh.agent.name);
  if (refused) return AGENT_ACCESS_BAD_NAME;
  char digits[AGENT_KEY_DIGITS + 1];
  if (random_hex(digits, AGENT_KEY_DIGITS) || random_hex(fresh.agent.id, AGENT_ID_DIGITS)) {
    return AGENT_ACCESS_SAVE_FAILED;
  }
  snprintf(key, AGENT_KEY_SIZE, AGENT_KEY_PREFIX "%s", digits);
  hash_of(key, fresh.hash);
  pthread_mutex_lock(&keys_write_lock);
  pthread_mutex_lock(&lock);
  enum agent_access_answer answer = !enabled ? AGENT_ACCESS_OFF
    : name_in_use(fresh.agent.name) ? AGENT_ACCESS_NAME_TAKEN
    : stored_count == AGENT_LIMIT ? AGENT_ACCESS_FULL : AGENT_ACCESS_OK;
  const int fits = answer == AGENT_ACCESS_OK;
  if (fits) stored[stored_count] = fresh;
  char *text = fits ? keys_text(stored_count + 1) : NULL;
  pthread_mutex_unlock(&lock);
  if (fits && save_keys_text(text)) answer = AGENT_ACCESS_SAVE_FAILED;
  pthread_mutex_lock(&lock);
  if (answer == AGENT_ACCESS_OK) {
    stored_count++;
    generation++;
  }
  printf("FREETVBOXD AGENTS ADD RESULT=%d KEYS=%d\n", answer, stored_count);
  pthread_mutex_unlock(&lock);
  pthread_mutex_unlock(&keys_write_lock);
  if (answer == AGENT_ACCESS_OK) *added = fresh.agent;
  else memset(key, 0, AGENT_KEY_SIZE);
  memset(digits, 0, sizeof digits);
  return answer;
}

enum agent_access_answer agent_access_remove(const char *id) {
  pthread_mutex_lock(&keys_write_lock);
  pthread_mutex_lock(&lock);
  const int found = find_agent(id);
  const struct stored_agent removed = found < 0 ? (struct stored_agent){0} : stored[found];
  const size_t later = found < 0 ? 0 : sizeof stored[0] * (size_t)(stored_count - found - 1);
  if (found >= 0) {
    memmove(&stored[found], &stored[found + 1], later);
    stored_count--;
    generation++;
  }
  char *text = found < 0 ? NULL : keys_text(stored_count);
  pthread_mutex_unlock(&lock);
  const int failed = found >= 0 && save_keys_text(text);
  pthread_mutex_lock(&lock);
  if (failed) {
    memmove(&stored[found + 1], &stored[found], later);
    stored[found] = removed;
    stored_count++;
    generation++;
  }
  const enum agent_access_answer answer = found < 0 ? AGENT_ACCESS_UNKNOWN
    : failed ? AGENT_ACCESS_SAVE_FAILED : AGENT_ACCESS_OK;
  printf("FREETVBOXD AGENTS REMOVE RESULT=%d KEYS=%d\n", answer, stored_count);
  pthread_mutex_unlock(&lock);
  pthread_mutex_unlock(&keys_write_lock);
  return answer;
}

enum agent_access_answer agent_access_check(const char *key, int64_t now, struct agent *found) {
  char hash[HASH_DIGITS + 1];
  hash_of(key, hash);
  int match = -1;
  pthread_mutex_lock(&lock);
  for (int i = 0; i < stored_count; i++) if (same_hash(stored[i].hash, hash)) match = i;
  const int allowed = enabled && match >= 0;
  const int use_changed = allowed && note_use(&stored[match], now);
  if (allowed) {
    *found = stored[match].agent;
  }
  const enum agent_access_answer answer = !enabled ? AGENT_ACCESS_OFF
    : allowed ? AGENT_ACCESS_OK : AGENT_ACCESS_UNKNOWN;
  pthread_mutex_unlock(&lock);
  if (use_changed) save_use();
  return answer;
}

int agent_access_forget_all(void) {
  static const char *const names[] = {KEYS_FILE_NAME, KEYS_FILE_NAME ".new", SWITCH_FILE_NAME,
    SWITCH_FILE_NAME ".new"};
  set_switches(0, 0);
  pthread_mutex_lock(&switches_write_lock);
  pthread_mutex_lock(&keys_write_lock);
  pthread_mutex_lock(&lock);
  enabled = 0;
  delete_allowed = 0;
  memset(stored, 0, sizeof stored);
  stored_count = 0;
  use_unsaved = 0;
  generation++;
  pthread_mutex_unlock(&lock);
  int failed = 0;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    failed |= remove_file(names[i]);
  }
  sync_folder();
  printf("FREETVBOXD AGENTS FORGET_ALL FAILED=%d\n", failed);
  pthread_mutex_unlock(&keys_write_lock);
  pthread_mutex_unlock(&switches_write_lock);
  return failed ? -1 : 0;
}

static int name_in_use(const char *name) {
  for (int i = 0; i < stored_count; i++) {
    if (ui_agent_names_match(stored[i].agent.name, name)) return 1;
  }
  return 0;
}

static int find_agent(const char *id) {
  for (int i = 0; i < stored_count; i++) if (!strcmp(stored[i].agent.id, id)) return i;
  return -1;
}

static int note_use(struct stored_agent *used, int64_t now) {
  const int64_t since = now - used->agent.used_at;
  if (now <= 0 || (since >= 0 && since < AGENT_USE_STEP_SECONDS)) return 0;
  used->agent.used_at = now;
  use_unsaved = 1;
  return 1;
}

static void save_use(void) {
  pthread_mutex_lock(&keys_write_lock);
  pthread_mutex_lock(&lock);
  const int wanted = use_unsaved;
  char *text = wanted ? keys_text(stored_count) : NULL;
  pthread_mutex_unlock(&lock);
  if (wanted && save_keys_text(text)) {
    printf("FREETVBOXD AGENTS USE_NOT_SAVED errno=%d\n", errno);
  }
  pthread_mutex_unlock(&keys_write_lock);
}

static void set_switches(int access, int deletes) {
  pthread_mutex_lock(&lock);
  enabled = access;
  delete_allowed = deletes;
  generation++;
  pthread_mutex_unlock(&lock);
}

static void load_switches(void) {
  char text[SWITCH_TEXT_LIMIT];
  enabled = 0;
  delete_allowed = 0;
  if (read_text(SWITCH_FILE_NAME, text, sizeof text)) return;
  enabled = !strncmp(text, "access=1\n", 9);
  delete_allowed = enabled && !strcmp(text + 9, "delete=1\n");
}

static void load_keys(void) {
  char *text = malloc(TEXT_LIMIT);
  stored_count = 0;
  if (text && !read_text(KEYS_FILE_NAME, text, TEXT_LIMIT)) {
    stored_count = read_agents(text, stored);
    if (stored_count < 0) printf("FREETVBOXD AGENTS KEYS_DAMAGED\n");
  }
  if (stored_count <= 0) {
    stored_count = 0;
    memset(stored, 0, sizeof stored);
  }
  free(text);
}

static int read_agents(char *text, struct stored_agent *out) {
  char *rest = NULL;
  const char *line = strtok_r(text, "\n", &rest);
  if (!line || strcmp(line, FILE_HEADER)) return -1;
  int count = 0;
  while ((line = strtok_r(NULL, "\n", &rest))) {
    int written = -1;
    if (sscanf(line, "end %d", &written) == 1) {
      return written == count && !strtok_r(NULL, "\n", &rest) ? count : -1;
    }
    if (count == AGENT_LIMIT || read_agent(line, &out[count])) return -1;
    count++;
  }
  return -1;
}

static int read_agent(const char *line, struct stored_agent *out) {
  long long added = -1;
  long long used = -1;
  int name_at = 0;
  memset(out, 0, sizeof *out);
  const int read = sscanf(line, "%16s %64s %lld %lld %n", out->agent.id, out->hash, &added, &used,
    &name_at);
  if (read != 4 || !name_at || added < 0 || used < 0) return -1;
  if (!all_hex(out->agent.id, AGENT_ID_DIGITS) || !all_hex(out->hash, HASH_DIGITS)) return -1;
  out->agent.added_at = added;
  out->agent.used_at = used;
  const int named = ui_agent_name_clean(line + name_at, out->agent.name, sizeof out->agent.name);
  return named && !strcmp(out->agent.name, line + name_at) ? 0 : -1;
}

static int all_hex(const char *text, size_t length) {
  return strlen(text) == length && strspn(text, "0123456789abcdef") == length;
}

static int save_switches(int access, int deletes) {
  char text[SWITCH_TEXT_LIMIT];
  snprintf(text, sizeof text, "access=%d\ndelete=%d\n", access != 0, deletes);
  if (!save_text(SWITCH_FILE_NAME, text) || !rewrite_text(SWITCH_FILE_NAME, text)) return 0;
  if (access) return -1;
  const int kept = remove_file(SWITCH_FILE_NAME);
  sync_folder();
  return kept;
}

static char *keys_text(int count) {
  char *text = malloc(TEXT_LIMIT);
  if (!text) return NULL;
  size_t used = (size_t)snprintf(text, TEXT_LIMIT, FILE_HEADER "\n");
  for (int i = 0; i < count; i++) {
    const struct agent *agent = &stored[i].agent;
    used += (size_t)snprintf(text + used, TEXT_LIMIT - used, "%s %s %lld %lld %s\n", agent->id,
      stored[i].hash, (long long)agent->added_at, (long long)agent->used_at, agent->name);
  }
  snprintf(text + used, TEXT_LIMIT - used, "end %d\n", count);
  use_unsaved = 0;
  return text;
}

static int save_keys_text(char *text) {
  const int failed = !text || save_text(KEYS_FILE_NAME, text);
  free(text);
  return failed;
}

static int save_text(const char *name, const char *text) {
  char path[PATH_LIMIT];
  char fresh[PATH_LIMIT + 8];
  path_of(name, path);
  snprintf(fresh, sizeof fresh, "%s.new", path);
  if (unlink(fresh) && errno != ENOENT) return -1;
  const int file = open(fresh, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (file < 0) return -1;
  const int unwritten = write_whole(file, text, strlen(text)) || fsync(file);
  const int unclosed = close(file);
  if (unwritten || unclosed || rename(fresh, path)) {
    unlink(fresh);
    return -1;
  }
  sync_folder();
  return 0;
}

static int rewrite_text(const char *name, const char *text) {
  char path[PATH_LIMIT];
  path_of(name, path);
  const int file = open(path, O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
  if (file < 0) return -1;
  const size_t size = strlen(text);
  const int failed = write_whole(file, text, size) || ftruncate(file, (off_t)size) || fsync(file);
  return close(file) || failed ? -1 : 0;
}

static int remove_file(const char *name) {
  char path[PATH_LIMIT];
  path_of(name, path);
  return unlink(path) && errno != ENOENT ? -1 : 0;
}

static int read_text(const char *name, char *out, size_t size) {
  char path[PATH_LIMIT];
  path_of(name, path);
  const int file = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (file < 0) return -1;
  size_t used = 0;
  ssize_t got = 0;
  while (used + 1 < size && (got = read(file, out + used, size - 1 - used)) > 0) {
    used += (size_t)got;
  }
  close(file);
  out[used] = 0;
  return got < 0 || strlen(out) != used ? -1 : 0;
}

static void path_of(const char *name, char *out) {
  snprintf(out, PATH_LIMIT, "%s/%s", folder, name);
}

static void sync_folder(void) {
  const int directory = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (directory < 0) return;
  fsync(directory);
  close(directory);
}

static int write_whole(int file, const char *text, size_t size) {
  while (size > 0) {
    const ssize_t written = write(file, text, size);
    if (written < 0 && errno == EINTR) continue;
    if (written <= 0) return -1;
    text += written;
    size -= (size_t)written;
  }
  return 0;
}

static int random_hex(char *out, size_t digits) {
  unsigned char bytes[AGENT_KEY_DIGITS / 2];
  const int source = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
  if (source < 0) return -1;
  const ssize_t got = read(source, bytes, digits / 2);
  close(source);
  if (got != (ssize_t)(digits / 2)) return -1;
  for (size_t i = 0; i < digits / 2; i++) snprintf(out + 2 * i, 3, "%02x", bytes[i]);
  memset(bytes, 0, sizeof bytes);
  return 0;
}

static void hash_of(const char *key, char out[HASH_DIGITS + 1]) {
  uint8_t digest[SHA256_BYTES];
  struct sha256 hash;
  sha256_start(&hash);
  sha256_add(&hash, key, strlen(key));
  sha256_finish(&hash, digest);
  sha256_hex(digest, out);
}

static int same_hash(const char *one, const char *other) {
  volatile unsigned char difference = 0;
  for (size_t i = 0; i < HASH_DIGITS; i++) difference |= (unsigned char)(one[i] ^ other[i]);
  return difference == 0;
}

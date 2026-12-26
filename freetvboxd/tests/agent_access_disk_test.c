#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int note_fsync(int file);
static ssize_t limited_write(int file, const void *bytes, size_t size);

#define fsync note_fsync
#define write limited_write
#include "agent_access.c"
#undef fsync
#undef write

#define NOW 1766480000

static char test_folder[128];
static int syncs;
static int syncs_with_lock;
static int disk_full;
static int failures;

static void test_no_disk_under_the_lock(void);
static void test_a_late_use_keeps_a_removal(void);
static void test_off_on_a_full_disk(void);
static void test_off_in_a_read_only_folder(void);
static int on_after_a_restart(void);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(test_folder, sizeof test_folder, "/tmp/agent-access-disk-test-%d", (int)getpid());
  agent_access_start(test_folder);
  test_no_disk_under_the_lock();
  test_a_late_use_keeps_a_removal();
  test_off_on_a_full_disk();
  test_off_in_a_read_only_folder();
  agent_access_forget_all();
  rmdir(test_folder);
  if (failures) return 1;
  printf("agent_access_disk_test: ok\n");
  return 0;
}

static int note_fsync(int file) {
  syncs++;
  if (pthread_mutex_trylock(&lock)) syncs_with_lock++;
  else pthread_mutex_unlock(&lock);
  return fsync(file);
}

static ssize_t limited_write(int file, const void *bytes, size_t size) {
  if (!disk_full) return write(file, bytes, size);
  errno = ENOSPC;
  return -1;
}

static void test_no_disk_under_the_lock(void) {
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  int seen = 0;
  agent_access_set_enabled(1);
  expect(syncs > seen, "the switch goes to the disk");
  seen = syncs;
  expect(agent_access_add("Claude Code", NOW, &agent, key) == AGENT_ACCESS_OK && syncs > seen,
    "a new key goes to the disk");
  seen = syncs;
  expect(agent_access_check(key, NOW + 100, &agent) == AGENT_ACCESS_OK && syncs > seen,
    "a time of use goes to the disk");
  agent_access_set_delete(1);
  seen = syncs;
  expect(agent_access_remove(agent.id) == AGENT_ACCESS_OK && syncs > seen,
    "a removal goes to the disk");
  agent_access_set_enabled(0);
  agent_access_forget_all();
  expect(!syncs_with_lock, "the TV never waits for the disk to read the keys");
}

static void test_a_late_use_keeps_a_removal(void) {
  struct agent first;
  struct agent second;
  char key[AGENT_KEY_SIZE];
  agent_access_set_enabled(1);
  agent_access_add("One", NOW, &first, key);
  agent_access_add("Two", NOW, &second, key);
  pthread_mutex_lock(&lock);
  note_use(&stored[0], NOW + 100);
  pthread_mutex_unlock(&lock);
  agent_access_remove(first.id);
  save_use();
  agent_access_start(test_folder);
  expect(agent_access_admits(first.id) == AGENT_ACCESS_UNKNOWN &&
    agent_access_admits(second.id) == AGENT_ACCESS_OK, "a late time of use brings no key back");
  pthread_mutex_lock(&lock);
  note_use(&stored[0], NOW + 200);
  pthread_mutex_unlock(&lock);
  agent_access_forget_all();
  save_use();
  char path[PATH_LIMIT];
  path_of(KEYS_FILE_NAME, path);
  expect(access(path, F_OK) != 0, "nor the file after a reset");
}

static void test_off_on_a_full_disk(void) {
  agent_access_set_enabled(1);
  expect(on_after_a_restart(), "it is on");
  disk_full = 1;
  expect(!agent_access_set_enabled(0) && !agent_access_enabled(), "off is saved on a full disk");
  expect(!on_after_a_restart(), "and stays after a restart");
  expect(agent_access_set_enabled(1) && !agent_access_enabled(), "on is not");
  disk_full = 0;
}

static void test_off_in_a_read_only_folder(void) {
  if (!geteuid()) return;
  agent_access_set_enabled(1);
  agent_access_set_delete(1);
  chmod(test_folder, 0500);
  expect(!agent_access_set_delete(0), "no delete is saved with no new file");
  agent_access_start(test_folder);
  expect(agent_access_enabled() && !agent_access_delete_allowed(), "and only that turns off");
  expect(!agent_access_set_enabled(0) && !on_after_a_restart(), "off needs no new file");
  chmod(test_folder, 0700);
}

static int on_after_a_restart(void) {
  agent_access_start(test_folder);
  return agent_access_enabled();
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL agent access disk: %s\n", what);
}

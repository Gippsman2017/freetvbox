#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "games_runner.h"
#include "sha256.h"

const char games_runner_sha256[] = "";

static int failures;
static char root[] = "/tmp/games-runner-test-XXXXXX";
static char data[PATH_MAX];
static char next[PATH_MAX];
static char runner_b[2 * SHA256_BYTES + 1];
static char runner_c[2 * SHA256_BYTES + 1];
static char runner_d[2 * SHA256_BYTES + 1];

static void expect(int condition, const char *test, const char *what);
static void reset(void);
static void release(const char *contents);
static void installed(const char *name, const char *contents);
static int holds(const char *name, const char *contents);
static int exists(const char *name);
static void hash_text(const char *text, char out[2 * SHA256_BYTES + 1]);
static const char *chosen_by(const char *own, int *result);
static void test_first_runner_from_combined_release(void);
static void test_unchanged_runner_left_alone(void);
static void test_rollback_finds_own_runner(void);
static void test_own_runner_kept_after_failed_trial(void);
static void test_release_without_runner(void);
static void test_choose_without_match(void);

int main(void) {
  if (!mkdtemp(root)) return 1;
  snprintf(data, sizeof data, "%s/data", root);
  snprintf(next, sizeof next, "%s/next", root);
  hash_text("runner b", runner_b);
  hash_text("runner c", runner_c);
  hash_text("runner d", runner_d);
  test_first_runner_from_combined_release();
  test_unchanged_runner_left_alone();
  test_rollback_finds_own_runner();
  test_own_runner_kept_after_failed_trial();
  test_release_without_runner();
  test_choose_without_match();
  char command[PATH_MAX + 16];
  snprintf(command, sizeof command, "rm -rf %s", root);
  if (system(command)) return 1;
  if (failures) {
    printf("games_runner_test: %d failures\n", failures);
    return 1;
  }
  printf("games_runner_test: all passed\n");
  return 0;
}

static void test_first_runner_from_combined_release(void) {
  const char *test = "a combined release installs the first runner";
  reset();
  release("runner b");
  expect(!games_runner_place(data, next, ""), test, "placed");
  expect(holds(GAMES_RUNNER_NAME, "runner b"), test, "runner in place");
  expect(!exists(GAMES_RUNNER_PREVIOUS_NAME), test, "no previous runner");
  struct stat info;
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s/%s", data, GAMES_RUNNER_NAME);
  expect(!stat(path, &info) && (info.st_mode & 0777) == 0755, test, "runner can run");
  int result;
  expect(!strcmp(chosen_by(runner_b, &result), GAMES_RUNNER_NAME), test, "split release finds it");
  expect(result == GAMES_RUNNER_CHOSEN, test, "split release match");
}

static void test_unchanged_runner_left_alone(void) {
  const char *test = "an unchanged runner stays as it is";
  reset();
  installed(GAMES_RUNNER_NAME, "runner b");
  installed(GAMES_RUNNER_PREVIOUS_NAME, "runner a");
  release("runner b");
  expect(!games_runner_place(data, next, runner_b), test, "placed");
  expect(holds(GAMES_RUNNER_NAME, "runner b"), test, "runner kept");
  expect(holds(GAMES_RUNNER_PREVIOUS_NAME, "runner a"), test, "previous runner kept");
}

static void test_rollback_finds_own_runner(void) {
  const char *test = "a rollback finds the runner of the restored version";
  reset();
  installed(GAMES_RUNNER_NAME, "runner b");
  release("runner c");
  expect(!games_runner_place(data, next, runner_b), test, "placed");
  expect(holds(GAMES_RUNNER_NAME, "runner c"), test, "new runner in place");
  expect(holds(GAMES_RUNNER_PREVIOUS_NAME, "runner b"), test, "running version's runner kept");
  int result;
  expect(!strcmp(chosen_by(runner_c, &result), GAMES_RUNNER_NAME), test, "new version");
  expect(!strcmp(chosen_by(runner_b, &result), GAMES_RUNNER_PREVIOUS_NAME), test,
    "restored version");
  expect(result == GAMES_RUNNER_CHOSEN, test, "restored version match");
}

static void test_own_runner_kept_after_failed_trial(void) {
  const char *test = "a second release after a failed trial keeps the running runner";
  reset();
  installed(GAMES_RUNNER_NAME, "runner c");
  installed(GAMES_RUNNER_PREVIOUS_NAME, "runner b");
  release("runner d");
  expect(!games_runner_place(data, next, runner_b), test, "placed");
  expect(holds(GAMES_RUNNER_NAME, "runner d"), test, "new runner in place");
  expect(holds(GAMES_RUNNER_PREVIOUS_NAME, "runner b"), test, "running version's runner kept");
  int result;
  expect(!strcmp(chosen_by(runner_b, &result), GAMES_RUNNER_PREVIOUS_NAME), test,
    "restored version");
}

static void test_release_without_runner(void) {
  const char *test = "a release without a runner changes nothing";
  reset();
  installed(GAMES_RUNNER_NAME, "runner b");
  expect(!games_runner_place(data, next, runner_b), test, "nothing to place");
  expect(holds(GAMES_RUNNER_NAME, "runner b"), test, "runner kept");
  expect(!exists(GAMES_RUNNER_PREVIOUS_NAME), test, "no previous runner");
}

static void test_choose_without_match(void) {
  const char *test = "choose without a matching runner";
  reset();
  int result;
  chosen_by(runner_b, &result);
  expect(result == GAMES_RUNNER_MISSING, test, "no runner");
  installed(GAMES_RUNNER_NAME, "runner c");
  expect(!strcmp(chosen_by(runner_b, &result), GAMES_RUNNER_NAME), test, "falls back");
  expect(result == GAMES_RUNNER_MISMATCH, test, "mismatch reported");
  expect(!strcmp(chosen_by("", &result), GAMES_RUNNER_NAME), test, "no own hash");
  expect(result == GAMES_RUNNER_CHOSEN, test, "no own hash is not a mismatch");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void reset(void) {
  char command[PATH_MAX * 2 + 32];
  snprintf(command, sizeof command, "rm -rf %s %s", data, next);
  if (system(command)) exit(1);
  mkdir(data, 0755);
  mkdir(next, 0755);
}

static void write_text(const char *path, const char *text, mode_t mode) {
  FILE *file = fopen(path, "w");
  if (!file) exit(1);
  fputs(text, file);
  fclose(file);
  chmod(path, mode);
}

static void release(const char *contents) {
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s/%s", next, GAMES_RUNNER_NAME);
  write_text(path, contents, 0755);
}

static void installed(const char *name, const char *contents) {
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s/%s", data, name);
  write_text(path, contents, 0755);
}

static int holds(const char *name, const char *contents) {
  char path[PATH_MAX];
  char expected[2 * SHA256_BYTES + 1];
  snprintf(path, sizeof path, "%s/%s", data, name);
  hash_text(contents, expected);
  return games_runner_matches(path, expected);
}

static int exists(const char *name) {
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s/%s", data, name);
  return !access(path, F_OK);
}

static void hash_text(const char *text, char out[2 * SHA256_BYTES + 1]) {
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  sha256_start(&hash);
  sha256_add(&hash, text, strlen(text));
  sha256_finish(&hash, digest);
  sha256_hex(digest, out);
}

static const char *chosen_by(const char *own, int *result) {
  static char path[PATH_MAX];
  *result = games_runner_choose(data, own, path, sizeof path);
  const char *slash = strrchr(path, '/');
  return slash ? slash + 1 : path;
}

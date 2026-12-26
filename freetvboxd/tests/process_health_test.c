#include <stdio.h>
#include <string.h>
#include "process_health.h"

static const char status_text[] =
  "Name:\tfreetvboxd\n"
  "State:\tS (sleeping)\n"
  "VmPeak:\t  120000 kB\n"
  "VmHWM:\t   32656 kB\n"
  "VmRSS:\t   26224 kB\n"
  "Threads:\t32\n";

static int failures;

static void test_parse(void);
static void test_missing_field(void);
static void test_format(void);
static void test_count_fds(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_parse();
  test_missing_field();
  test_format();
  test_count_fds();
  if (failures) {
    printf("process_health_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("process_health_test: all passed\n");
  return 0;
}

static void test_parse(void) {
  const char *test = "parse";
  struct process_health health = {0};
  expect(!process_health_parse_status(status_text, &health), test, "reads a full status");
  expect(health.rss_kb == 26224, test, "RSS");
  expect(health.hwm_kb == 32656, test, "peak RSS");
  expect(health.threads == 32, test, "threads");
}

static void test_missing_field(void) {
  struct process_health health = {0};
  expect(process_health_parse_status("Name:\tx\nVmRSS:\t10 kB\n", &health), "missing field",
    "fails without VmHWM and Threads");
}

static void test_format(void) {
  const char *test = "format";
  const struct process_health health = {26224, 32656, 32, 25};
  char line[160];
  expect(!process_health_format(&health, 1048576, line, sizeof line), test, "fits");
  expect(!strcmp(line, "FREETVBOXD HEALTH RSS_KB=26224 HWM_KB=32656 FDS=25 THREADS=32 "
    "LV_MEM_USED=1048576"), test, "line text");
  char short_line[20];
  expect(process_health_format(&health, 0, short_line, sizeof short_line), test,
    "reports a cut line");
}

static void test_count_fds(void) {
  const char *test = "count fds";
  FILE *extra = fopen("freetvboxd/process_health.c", "r");
  const int before = process_health_count_fds("/dev/fd");
  if (extra) fclose(extra);
  const int after = process_health_count_fds("/dev/fd");
  expect(before >= 3, test, "counts at least the standard streams");
  expect(!extra || before == after + 1, test, "counts an open file");
  expect(process_health_count_fds("/no/such/folder") == -1, test, "fails without the folder");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}

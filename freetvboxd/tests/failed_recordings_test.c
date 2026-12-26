#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "failed_recordings.h"

#define FIELDS(uuid, errors, code, size, extra) "{\"uuid\":\"" uuid "\",\"data_errors\":" errors \
  ",\"errorcode\":" code ",\"filesize\":" size ",\"stop\":1000,\"filename\":\"/a.ts\"" extra "}"

static int failures;
static int64_t ended = 1600;
static char shown[128];

static const char *next(const char *entries);
static int gone(const char *uuid);
static int64_t ended_at(const char *filename);
static void expect(int condition, const char *what);

int main(void) {
  char folder[] = "/tmp/failed_recordings_test.XXXXXX";
  if (!mkdtemp(folder)) return 1;
  snprintf(shown, sizeof shown, "%s/shown", folder);
  expect(!strcmp(next(FIELDS("a", "10000", "0", "5", "")), "a"), "too many errors");
  expect(!next(FIELDS("a", "9999", "0", "5", ""))[0], "fewer errors");
  expect(!next(FIELDS("a", "20000", "0", "0", ""))[0], "an empty file");
  expect(!next(FIELDS("a", "20000", "0", "5", ",\"fileremoved\":1"))[0], "a removed file");
  expect(!next(FIELDS("a", "20000", "3", "5", ""))[0], "another failure");
  expect(!next("{\"uuid\":\"a\",\"data_errors\":20000,\"filesize\":5,\"stop\":1000,"
    "\"filename\":\"/a.ts\"}")[0], "an unknown reason");
  expect(!next(FIELDS("a", "20000", "0", "5", ",\"norerecord\":true"))[0], "stopped by the user");
  expect(!next(FIELDS("deleted", "20000", "0", "5", ""))[0], "in Deleted");
  ended = 900;
  expect(!next(FIELDS("a", "20000", "0", "5", ""))[0], "stopped before the end elsewhere");
  ended = 1600;
  const char *two = FIELDS("a", "20000", "0", "5", "") "," FIELDS("b", "20000", "0", "5", "");
  expect(!strcmp(next(two), "a") && !failed_recordings_remember(shown, "a"), "one at a time");
  expect(!strcmp(next(two), "b") && !failed_recordings_remember(shown, "b"), "then the other");
  expect(!next(two)[0], "never the same one twice");
  expect(!failed_recordings_next(NULL, shown, gone, ended_at, (char[FAILED_RECORDING_UUID]){0}),
    "no answer");
  if (failures) return 1;
  printf("failed_recordings_test: ok\n");
  return 0;
}

static const char *next(const char *entries) {
  static char uuid[FAILED_RECORDING_UUID];
  char text[2048];
  snprintf(text, sizeof text, "{\"entries\":[%s]}", entries);
  cJSON *failed = cJSON_Parse(text);
  const int found = failed_recordings_next(failed, shown, gone, ended_at, uuid);
  expect(failed != NULL && found == (uuid[0] != 0), "the answer matches the id");
  cJSON_Delete(failed);
  return uuid;
}

static int gone(const char *uuid) {
  return !strcmp(uuid, "deleted");
}

static int64_t ended_at(const char *filename) {
  return filename[0] ? ended : 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL failed_recordings_test: %s\n", what);
}

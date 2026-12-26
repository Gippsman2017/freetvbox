#include <stdio.h>
#include <string.h>
#include "recorder_question.h"

static int questions;
static int records;
static int failures;

static int answer(const char *uuid);
static void expect(int condition, const char *what);

int main(void) {
  expect(!recorder_question_wait(1, answer) && !questions, "no question, no request");
  records = 1;
  recorder_question_ask("abc");
  recorder_question_ask("abc");
  expect(!recorder_question_wait(1, answer), "a recording that goes on changes nothing");
  expect(questions == 1, "two quick questions make one request");
  records = 0;
  recorder_question_ask("abc");
  expect(recorder_question_wait(30, answer) && questions == 2,
    "a recording that ended ends the wait at once");
  if (failures) return 1;
  printf("recorder_question_test: ok\n");
  return 0;
}

static int answer(const char *uuid) {
  expect(!strcmp(uuid, "abc"), "the question names the recording");
  questions++;
  return records;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

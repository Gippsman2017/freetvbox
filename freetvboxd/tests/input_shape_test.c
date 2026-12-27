#include <stdio.h>
#include <string.h>
#include "input_shape.h"

static int failures;

static void expect(int holds, const char *what) {
  if (holds) return;
  failures++;
  printf("input shape: failed: %s\n", what);
}

static void expect_text(const uint32_t event[INPUT_SHAPE_WORDS], const char *wanted) {
  char text[INPUT_SHAPE_TEXT];
  input_shape_text(event, text, sizeof text);
  expect(!strcmp(text, wanted), text);
}

static void test_no_answer(void) {
  struct input_notes notes = {0};
  int logged = 0;
  int asked = 0;
  for (int i = 0; i < 1000; i++) {
    asked += input_wants_raw_button(INPUT_TIMED_OUT, 0, 1);
    logged += input_result_is_new(&notes, INPUT_TIMED_OUT, 0);
  }
  expect(!asked && !logged, "a second without a button writes nothing");
}

static void test_unknown_buttons(void) {
  struct input_notes notes = {0};
  int logged = 0;
  for (int i = 0; i < 50; i++) logged += input_result_is_new(&notes, INPUT_NOT_TRANSLATED, 0);
  expect(logged == INPUT_NOTES, "the notes on unknown buttons stop");
  expect(!input_wants_raw_button(INPUT_NOT_TRANSLATED, 0, 0),
    "the raw button is not read when no other remote is in use");
  expect(input_wants_raw_button(INPUT_NOT_TRANSLATED, 0, 1), "another remote still works");
  expect(!input_wants_raw_button(INPUT_NOT_TRANSLATED, 1, 1) &&
    !input_result_is_new(&(struct input_notes){0}, INPUT_NOT_TRANSLATED, 1),
    "an interrupted wait is no button");
  expect(input_result_is_new(&notes, -7, 0) && !input_result_is_new(&notes, -7, 0),
    "another result is noted once");
}

int main(void) {
  test_no_answer();
  test_unknown_buttons();
  expect(input_shape_known(0, 0xc400) && input_shape_known(1, 0xc400) &&
    input_shape_known(2, 0x2f), "a press, a release and a repeat are known");
  expect(!input_shape_known(0xc400, 0x10c44664), "words in other places are odd");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 1, 0, 0xc400, 0x10c44664}, "7,9,1,0,c400,10c44664,0,0");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 1, 0, 0x0433}, "digit");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 0x04330000}, "digit");
  expect_text((uint32_t[INPUT_SHAPE_WORDS]){7, 9, 0x3304}, "digit");
  expect(input_shape_remote(0x10c44664) == 0x4664, "only the remote is kept, not the button");
  printf("input shape: %s\n", failures ? "FAILED" : "all passed");
  return failures != 0;
}

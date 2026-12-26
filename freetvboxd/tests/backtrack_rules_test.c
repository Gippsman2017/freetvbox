#include <stdio.h>
#include "ui_backtrack_rules.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

int main(void) {
  expect(ui_backtrack_seconds(2) == 2, "2x jumps back 2 seconds");
  expect(ui_backtrack_seconds(4) == 2, "4x jumps back 2 seconds");
  expect(ui_backtrack_seconds(8) == 4, "8x jumps back 4 seconds");
  expect(ui_backtrack_seconds(16) == 4, "16x jumps back 4 seconds");
  expect(ui_backtrack_seconds(1) == 0, "normal speed does not jump");
  expect(ui_backtrack_seconds(-2) == 0, "rewind 2x does not jump");
  expect(ui_backtrack_seconds(-16) == 0, "rewind 16x does not jump");
  if (failures) return 1;
  printf("backtrack rules: all passed\n");
  return 0;
}

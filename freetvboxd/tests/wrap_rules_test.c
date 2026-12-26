#include <stdio.h>
#include "ui_wrap_rules.h"

#define CHANNELS 9
#define SHORT_LIST 4

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static int press(int row, int count, int delta, int times) {
  for (int i = 0; i < times; i++) row = ui_wrap_row(row, count, delta);
  return row;
}

int main(void) {
  expect(ui_wrap_row(CHANNELS - 1, CHANNELS, 1) == 0,
    "wrap: Down on the last row goes to the first");
  expect(ui_wrap_row(0, CHANNELS, -1) == CHANNELS - 1,
    "wrap: Up on the first row goes to the last");
  expect(ui_wrap_row(3, CHANNELS, 1) == 4, "wrap: Down inside the list moves one row");
  expect(ui_wrap_row(3, CHANNELS, -1) == 2, "wrap: Up inside the list moves one row");
  expect(press(2, CHANNELS, 1, CHANNELS) == 2, "wrap: a held Down goes round to the same row");
  expect(press(2, CHANNELS, -1, CHANNELS) == 2, "wrap: a held Up goes round to the same row");
  expect(ui_wrap_row(SHORT_LIST - 1, SHORT_LIST, 1) == 0, "wrap: a short list wraps too");
  expect(ui_wrap_row(0, 1, 1) == 0, "wrap: a one-row list stays on its row");
  expect(ui_wrap_row(5, 0, 1) == 0, "wrap: an empty list gives row 0");
  expect(ui_step_row(CHANNELS - 1, CHANNELS, 1) == 0, "step: Down on the last row goes to the first");
  expect(ui_step_row(0, CHANNELS, -1) == CHANNELS - 1, "step: Up on the first row goes to the last");
  expect(ui_step_row(0, 2, -1) == 1 && ui_step_row(1, 2, 1) == 0, "step: a two-row list wraps");
  expect(ui_step_row(0, 1, -1) == 0, "step: a one-row list stays on its row");
  expect(ui_step_row(CHANNELS + 3, CHANNELS, -1) == CHANNELS - 2,
    "step: a row past the end steps from the last row");
  expect(ui_step_row(-2, CHANNELS, 1) == 1, "step: a row before the start steps from the first");
  expect(ui_step_row(3, 0, 1) == 0, "step: an empty list gives row 0");
  if (failures) return 1;
  printf("wrap_rules_test passed\n");
  return 0;
}

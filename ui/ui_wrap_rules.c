#include "ui_wrap_rules.h"

int ui_wrap_row(int row, int count, int delta) {
  if (count <= 0) return 0;
  const int rest = (row + delta) % count;
  return rest < 0 ? rest + count : rest;
}

int ui_step_row(int row, int count, int delta) {
  if (count <= 0) return 0;
  const int inside = row < 0 ? 0 : row >= count ? count - 1 : row;
  return ui_wrap_row(inside, count, delta);
}

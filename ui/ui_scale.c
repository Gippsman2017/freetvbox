#include "ui.h"

static int sharp;

void ui_set_sharp(int enabled) {
  sharp = enabled != 0;
}

int ui_sharp(void) {
  return sharp;
}

int ui_px(int design_px) {
  if (!sharp) return design_px;
  return design_px < 0 ? -UI_SHARP_PX(-design_px) : UI_SHARP_PX(design_px);
}

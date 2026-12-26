#ifndef FREETVBOX_BUTTON_CAPTURE_H
#define FREETVBOX_BUTTON_CAPTURE_H

#include <stdint.h>
#include "ui.h"

#define BUTTON_CAPTURE_SECONDS 10
#define BUTTON_CAPTURE_SETTLE_MS 1000

enum button_capture_step {
  BUTTON_CAPTURE_IGNORED, BUTTON_CAPTURE_IN_USE, BUTTON_CAPTURE_CANCELLED, BUTTON_CAPTURE_LEARNT,
  BUTTON_CAPTURE_FAILED,
};

struct button_press {
  uint32_t code;
  enum ui_key key;
  int infrared;
  int repeated;
  int64_t at_ms;
};

struct button_capture_result {
  enum button_capture_step step;
  int button;
};

void button_capture_start(int64_t now_ms);
void button_capture_stop(void);
int button_capture_active(void);
int button_capture_seconds_left(int64_t now_ms);
enum ui_key button_capture_key_in_use(void);
struct button_capture_result button_capture_take(const struct button_press *press);

#endif

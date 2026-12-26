#include "voice_press.h"

enum voice_press_report voice_press_report(struct voice_press *press, long long now) {
  press->last_report = now;
  if (press->skipping) return VOICE_PRESS_SKIP;
  if (!press->listening && press->decoding) {
    press->skipping = 1;
    return VOICE_PRESS_SKIP;
  }
  if (press->listening) return VOICE_PRESS_TAKE;
  press->listening = 1;
  press->full = 0;
  return VOICE_PRESS_START;
}

void voice_press_mark_full(struct voice_press *press) {
  press->full = 1;
}

int voice_press_ended(struct voice_press *press, long long now, int gap_ms) {
  const int released = now - press->last_report >= gap_ms;
  if (press->skipping && released) press->skipping = 0;
  if (!press->listening || (!released && !press->full)) return 0;
  press->listening = 0;
  press->skipping = !released;
  return 1;
}

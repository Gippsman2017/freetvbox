#include "key_dedupe.h"

int key_dedupe_accept(struct key_dedupe *last, enum ui_key key, enum key_source source,
  const struct remote_signal *signal) {
  if (key == UI_KEY_NONE) return 1;
  const int held_infrared = signal->repeated && source == KEY_SOURCE_INFRARED &&
    signal->at_ms - last->heard_at_ms < KEY_DEDUPE_HELD_MS;
  const int echo = key == last->key && source != last->source &&
    (held_infrared || signal->at_ms - last->at_ms < KEY_DEDUPE_WINDOW_MS);
  if (echo) {
    last->heard_at_ms = signal->at_ms;
    return 0;
  }
  *last = (struct key_dedupe){key, source, signal->at_ms, signal->at_ms};
  return 1;
}

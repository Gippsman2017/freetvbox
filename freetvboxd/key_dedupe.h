#ifndef FREETVBOX_KEY_DEDUPE_H
#define FREETVBOX_KEY_DEDUPE_H

#include <stdint.h>
#include "remote.h"
#include "ui.h"

#define KEY_DEDUPE_WINDOW_MS 250
#define KEY_DEDUPE_HELD_MS 1000

enum key_source { KEY_SOURCE_INFRARED, KEY_SOURCE_BLUETOOTH, KEY_SOURCE_TV_REMOTE };

struct key_dedupe {
  enum ui_key key;
  enum key_source source;
  int64_t at_ms;
  int64_t heard_at_ms;
};

int key_dedupe_accept(struct key_dedupe *last, enum ui_key key, enum key_source source,
  const struct remote_signal *signal);

#endif

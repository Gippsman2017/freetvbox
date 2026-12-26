#ifndef FREETVBOX_VOICE_H
#define FREETVBOX_VOICE_H

#include <stddef.h>
#include "voice_protocol.h"

enum voice_event_kind {
  VOICE_EVENT_LISTENING,
  VOICE_EVENT_LEVEL,
  VOICE_EVENT_WORKING,
  VOICE_EVENT_TEXT,
  VOICE_EVENT_NO_SPEECH,
  VOICE_EVENT_UNAVAILABLE,
  VOICE_EVENT_FAILED,
};

struct voice_event {
  enum voice_event_kind kind;
  int level;
  char text[VOICE_TEXT_BYTES];
};

void voice_start(void);
int voice_note_message(const char *message);
int voice_take_event(struct voice_event *event);
void voice_stop_when_off(void);
void voice_status_json(char *out, size_t size);

#endif

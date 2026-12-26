#ifndef FREETVBOX_VOICE_PRESS_H
#define FREETVBOX_VOICE_PRESS_H

enum voice_press_report {
  VOICE_PRESS_START,
  VOICE_PRESS_TAKE,
  VOICE_PRESS_SKIP,
};

struct voice_press {
  int listening;
  int decoding;
  int full;
  int skipping;
  long long last_report;
};

enum voice_press_report voice_press_report(struct voice_press *press, long long now);
void voice_press_mark_full(struct voice_press *press);
int voice_press_ended(struct voice_press *press, long long now, int gap_ms);

#endif

#ifndef FREETVBOX_GUIDE_H
#define FREETVBOX_GUIDE_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define GUIDE_MARK_LIMIT 512

struct guide_live_clash {
  uint32_t event_id;
  int channel_number;
  int minutes;
  char service[UI_TEXT];
};

struct guide_manual_recording {
  int channel_number;
  int64_t stop;
};

typedef void (*guide_tuner_view_fn)(struct ui_tuner *tuners, int count);

int guide_start(const char *cache_path);
struct ui_guide *guide_take(void);
void guide_free(struct ui_guide *guide);
unsigned guide_marks_generation(void);
int guide_copy_marks(struct ui_guide_mark *marks, int limit, unsigned *generation);
void guide_request(enum ui_guide_action action, uint32_t event_id);
void guide_record(enum ui_guide_action action, uint32_t event_id,
  const struct ui_recording_rules *padding);
void guide_record_live(uint32_t event_id, const char *service, int forced);
void guide_record_manual(int channel_number, int minutes, const char *service, int forced);
void guide_set_tuner_view(guide_tuner_view_fn view);
int guide_take_live_clash(struct guide_live_clash *out);
struct guide_manual_recording guide_manual_recording(void);
void guide_watch_words(const char *words, int descriptions);
void guide_set_series_rules(const char *uuid, const struct ui_recording_rules *rules);
void guide_set_recording_padding(const char *uuid, const struct ui_recording_rules *padding);
void guide_refresh_marks(void);
int guide_take_message(char *out, size_t size);
void guide_update_now(void);
void guide_copy_status(struct ui_guide_status *status);

#endif

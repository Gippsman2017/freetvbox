#ifndef FREETVBOX_UI_GUIDE_INTERNAL_H
#define FREETVBOX_UI_GUIDE_INTERNAL_H

#include <stddef.h>
#include "ui_internal.h"

enum ui_guide_choice {
  UI_GUIDE_CHOICE_NONE,
  UI_GUIDE_CHOICE_START_OVER,
  UI_GUIDE_CHOICE_WATCH,
  UI_GUIDE_CHOICE_RECORD,
  UI_GUIDE_CHOICE_RECORD_SERIES,
  UI_GUIDE_CHOICE_CANCEL,
  UI_GUIDE_CHOICE_CANCEL_SERIES,
  UI_GUIDE_CHOICE_REMIND,
  UI_GUIDE_CHOICE_CANCEL_REMINDER,
  UI_GUIDE_CHOICE_FIND,
};

enum ui_guide_confirm_answer {
  UI_GUIDE_CONFIRM_PENDING,
  UI_GUIDE_CONFIRM_KEEP,
  UI_GUIDE_CONFIRM_STOP,
};

struct ui_guide_sheet_view {
  uint32_t event_id;
  int channel_number;
  const char *channel_name;
  const char *title;
  const char *when;
  enum ui_rating rating;
  unsigned advice;
  const char *subtitle;
  const char *description;
  int on_now;
  int aired;
  int mark_state;
  int series_mark;
  int is_one_off;
  int reminder;
  int start_over;
  const char *start_over_note;
  const char *catch_up;
};

void ui_guide_sheet_create(lv_obj_t *parent);
void ui_guide_sheet_show(const struct ui_guide_sheet_view *view, int keep_choice);
void ui_guide_sheet_hide(void);
void ui_guide_sheet_set_details(const struct ui_programme_details *details);
enum ui_guide_choice ui_guide_sheet_handle_key(enum ui_key key);
int ui_guide_sheet_on_first_choice(void);
void ui_guide_sheet_set_back_hint(const char *parent_name);

struct ui_guide_channel_view {
  const struct ui_guide *guide;
  int channel;
  int first;
  int count;
  int selected;
  int64_t now;
  int clock_24_hour;
  int focused;
};

void ui_guide_channel_create(lv_obj_t *parent);
void ui_guide_channel_show(const struct ui_guide_channel_view *view);
void ui_guide_channel_hide(void);
void ui_guide_channel_glide(void);
void ui_guide_channel_scroll_to(int row);
const struct ui_guide_mark *ui_guide_mark_for(uint32_t event_id);

const struct ui_guide *ui_guide_source(void);

void ui_guide_catch_up_show(lv_obj_t *screen, const char *channel_name, const char *programme);
void ui_guide_catch_up_hide(void);
int ui_guide_catch_up_showing(void);

void ui_guide_confirm_create(lv_obj_t *parent);
void ui_guide_confirm_show(const char *programme);
void ui_guide_confirm_hide(void);
enum ui_guide_confirm_answer ui_guide_confirm_handle_key(enum ui_key key);

void ui_guide_format_time(int64_t moment, int clock_24_hour, int compact, char *out, size_t size);
void ui_guide_format_span(int64_t start, int64_t stop, int clock_24_hour, char *out, size_t size);
void ui_guide_format_day(int64_t moment, int64_t now, int long_form, char *out, size_t size);
void ui_guide_format_length(int64_t seconds, char *out, size_t size);
int ui_guide_days_between(int64_t from, int64_t to);
int64_t ui_guide_day_start(int64_t moment, int days);
int64_t ui_guide_today_at(int64_t moment, int hour);

#endif

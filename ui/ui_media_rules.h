#ifndef FREETVBOX_UI_MEDIA_RULES_H
#define FREETVBOX_UI_MEDIA_RULES_H

#include <stddef.h>
#include "ui_media.h"
#include "ui_parental_rules.h"

#define UI_STICK_START_MS 20000
#define UI_STICK_UNREADABLE_MS 12000
#define UI_STICK_MISSING_MS 3000

enum ui_stick_notice {
  UI_STICK_NOTICE_MEDIA,
  UI_STICK_NOTICE_GAMES,
  UI_STICK_NOTICE_BOTH,
  UI_STICK_NOTICE_NOTHING,
  UI_STICK_NOTICE_UNREADABLE,
};

struct ui_stick {
  char id[UI_MEDIA_PLACE_ID];
  int64_t first_ms;
  int64_t last_ms;
  int told;
};

struct ui_stick_watch {
  struct ui_stick sticks[UI_MEDIA_PLACE_LIMIT];
  int count;
  int started;
  int64_t started_ms;
};

struct ui_media_shelf {
  struct ui_media_item *items;
  char *text;
  int count;
  int has_games;
  int names_are_paths;
  char folder[UI_MEDIA_PATH];
};

struct ui_media_problem {
  char title[64];
  char detail[UI_MEDIA_PATH];
};

int ui_stick_watch_step(struct ui_stick_watch *watch, const struct ui_media_place *places,
  int count, int64_t now_ms);
int ui_stick_settled(const struct ui_stick_watch *watch, const struct ui_media_place *place,
  int64_t now_ms);
enum ui_stick_notice ui_stick_notice_of(int readable, int has_media, int has_games);
const char *ui_stick_notice_text(enum ui_stick_notice notice);

int ui_media_needs_pin(const struct ui_parental *parental, enum ui_media_kind kind,
  int minute_of_day);
void ui_media_unlock_key(const struct ui_media_play *file, int64_t bytes, unsigned visit,
  char *out, size_t size);
int ui_media_stick_changed(const struct ui_media_place *before, int before_count,
  const struct ui_media_place *after, int after_count);
int ui_media_next(int at, int count, int step, int repeats);
void ui_media_fill_order(int *order, int count, int first, int shuffled, uint32_t seed);
int ui_media_shows_grid(const struct ui_media_shelf *shelf);
enum ui_media_kind ui_media_best_kind(const struct ui_media_shelf *shelf);
int ui_media_place_away(const struct ui_media_place *place);
int ui_media_place_is_drive(const struct ui_media_place *place);

int ui_media_shelf_fill(struct ui_media_shelf *shelf, const struct ui_media_list *list,
  const char *folder);
void ui_media_shelf_take_details(struct ui_media_shelf *shelf, int index,
  const struct ui_media_details *details);
void ui_media_shelf_free(struct ui_media_shelf *shelf);
int ui_media_shelf_path(const struct ui_media_shelf *shelf, int index, char *out, size_t size);

void ui_media_title(const struct ui_media_item *item, char *out, size_t size);
void ui_media_place_line(const struct ui_media_place *place, char *out, size_t size);
void ui_media_item_line(const struct ui_media_item *item, char *out, size_t size);
void ui_media_item_end(const struct ui_media_item *item, char *out, size_t size);
void ui_media_track_line(const char *artist, const char *album, char *out, size_t size);
void ui_media_length(int seconds, char *out, size_t size);
void ui_media_problem_of(enum ui_media_kind kind, const char *file_name, const char *refusal,
  int on_stick, struct ui_media_problem *out);
int ui_media_name_order(const char *one, const char *other);
const char *ui_media_order_name(enum ui_media_order order);
const char *ui_slide_order_name(enum ui_slide_order order);
const char *ui_slide_seconds_name(int seconds);
int ui_slide_seconds_step(int seconds, int step);
struct ui_slideshow_choices ui_slideshow_checked(struct ui_slideshow_choices choices);

#endif

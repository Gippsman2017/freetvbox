#ifndef FREETVBOX_UI_MEDIA_H
#define FREETVBOX_UI_MEDIA_H

#include <stdint.h>

#define UI_MEDIA_PLACE_ID 48
#define UI_MEDIA_PLACE_NAME 128
#define UI_MEDIA_PLACE_LIMIT 16
#define UI_MEDIA_MAKER 24
#define UI_MEDIA_PATH 2048
#define UI_MEDIA_REFUSAL 24
#define UI_MEDIA_UNKNOWN -1

enum ui_media_kind {
  UI_MEDIA_KIND_FOLDER,
  UI_MEDIA_KIND_VIDEO,
  UI_MEDIA_KIND_MUSIC,
  UI_MEDIA_KIND_PHOTO,
};

enum ui_media_order { UI_MEDIA_BY_NAME, UI_MEDIA_BY_DATE, UI_MEDIA_BY_SIZE, UI_MEDIA_ORDER_COUNT };

enum ui_media_answer {
  UI_MEDIA_ANSWER_OK,
  UI_MEDIA_ANSWER_PLACE_GONE,
  UI_MEDIA_ANSWER_FAILED,
};

struct ui_media_place {
  char id[UI_MEDIA_PLACE_ID];
  char name[UI_MEDIA_PLACE_NAME];
  char maker[UI_MEDIA_MAKER];
  int64_t bytes;
  int home;
  int readable;
};

struct ui_media_item {
  const char *name;
  const char *title;
  const char *artist;
  const char *album;
  enum ui_media_kind kind;
  int children;
  int seconds;
  int position_seconds;
  int64_t bytes;
  int64_t modified;
  char refusal[UI_MEDIA_REFUSAL];
  char *details;
  int asked;
};

struct ui_media_list {
  enum ui_media_answer answer;
  const struct ui_media_item *items;
  int count;
  int has_games;
  int names_are_paths;
};

struct ui_media_details {
  int children;
  int seconds;
  int position_seconds;
  const char *title;
  const char *artist;
  const char *album;
  const char *refusal;
};

struct ui_media_play {
  char place[UI_MEDIA_PLACE_ID];
  char path[UI_MEDIA_PATH];
  enum ui_media_kind kind;
  int from_seconds;
  int video_allowed;
};

struct ui_media_file {
  const char *place;
  const char *path;
  const char *title;
  enum ui_media_kind kind;
  int64_t bytes;
  int from_seconds;
};

struct ui_media_facts {
  const char *title;
  const char *artist;
  const char *album;
  enum ui_media_kind kind;
  int seconds;
  int sound_refused;
};

struct ui_media_picture {
  unsigned request;
  int width;
  int height;
  uint32_t *pixels;
};

enum ui_media_end {
  UI_MEDIA_END_FINISHED,
  UI_MEDIA_END_PLACE_GONE,
  UI_MEDIA_END_REFUSED,
  UI_MEDIA_END_LOCKED,
};

enum ui_slide_order { UI_SLIDES_BY_NAME, UI_SLIDES_BY_DATE, UI_SLIDES_SHUFFLED, UI_SLIDE_ORDER_COUNT };

struct ui_slideshow_choices {
  int seconds;
  enum ui_slide_order order;
  int repeats;
};

struct ui_media_handlers {
  void (*open)(void);
  void (*scan)(void);
  void (*list)(unsigned request, const char *place, const char *folder,
    enum ui_media_order order, int folders_too);
  void (*details)(unsigned request, int index, const char *place, const char *path,
    enum ui_media_kind kind, const char *name, int64_t bytes);
  void (*picture)(unsigned request, const char *place, const char *path, int width, int height,
    int cover);
  void (*forget_pictures)(void);
  void (*play)(const struct ui_media_play *play);
  void (*forget_place)(const char *place);
  void (*save_slideshow)(const struct ui_slideshow_choices *choices);
};

void ui_set_media_handlers(const struct ui_media_handlers *handlers);
void ui_media_set_places(const struct ui_media_place *places, int count, int scanning);
void ui_media_set_list(unsigned request, const struct ui_media_list *list);
void ui_media_set_details(unsigned request, int index, const struct ui_media_details *details);
void ui_media_set_picture(const struct ui_media_picture *picture);
void ui_media_set_facts(const struct ui_media_facts *facts);
void ui_media_set_progress(int position_seconds, int length_seconds);
void ui_media_ended(enum ui_media_end end, const char *refusal);
int ui_media_play_file(const struct ui_media_file *file);
void ui_set_slideshow_choices(const struct ui_slideshow_choices *choices);

#endif

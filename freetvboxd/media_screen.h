#ifndef FREETVBOX_MEDIA_SCREEN_H
#define FREETVBOX_MEDIA_SCREEN_H

#include "player.h"
#include "ui_media.h"

typedef void (*media_screen_request_fn)(unsigned request);

struct media_screen_hooks {
  media_screen_request_fn playing;
  void (*save_slideshow)(const struct ui_slideshow_choices *choices);
  int (*refused)(void);
  int (*no_notices)(void);
  void (*own_address)(char *out, size_t size);
};

void media_screen_start(const struct media_screen_hooks *hooks);
void media_screen_apply(void);
int media_screen_follow(const struct player_view *view);
void media_screen_stop(void);

#endif

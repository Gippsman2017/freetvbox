#ifndef FREETVBOX_WELCOME_VIDEO_RULES_H
#define FREETVBOX_WELCOME_VIDEO_RULES_H

#include "ui.h"
#include "welcome_video.h"

struct welcome_turn {
  int waits;
  int start_asked;
};

struct welcome_facts {
  enum welcome_video_state video;
  int standing_by;
  int installing;
  int learning_remote;
  int kids_menu;
  int has_room;
};

enum welcome_step {
  WELCOME_STEP_NONE,
  WELCOME_STEP_PLAY,
  WELCOME_STEP_LEAVE,
  WELCOME_STEP_CANNOT_PLAY,
};

enum ui_welcome_page welcome_turn_page(const struct welcome_turn *turn,
  const struct welcome_facts *facts);
enum welcome_step welcome_turn_step(struct welcome_turn *turn, const struct welcome_facts *facts,
  enum ui_welcome_answer answer);

int welcome_video_finished(int picture_started, unsigned picture_still_ms, int paused);
int welcome_video_tag_matches(const char *tag_text, const char *wanted_tag, char *sha256, long *bytes);

#endif

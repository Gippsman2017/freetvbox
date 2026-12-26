#include <stdio.h>
#include <string.h>
#include "welcome_video_rules.h"

#define PICTURE_STILL_MS 2500
#define SHA256_HEX 64

static enum welcome_step end_turn(struct welcome_turn *turn, enum welcome_step step);

enum ui_welcome_page welcome_turn_page(const struct welcome_turn *turn,
  const struct welcome_facts *facts) {
  const int covered = facts->installing || facts->learning_remote || facts->kids_menu ||
    !facts->has_room;
  if (!turn->waits || covered) return UI_WELCOME_PAGE_NONE;
  return facts->video == WELCOME_VIDEO_MISSING ? UI_WELCOME_PAGE_NO_VIDEO : UI_WELCOME_PAGE_VIDEO;
}

enum welcome_step welcome_turn_step(struct welcome_turn *turn, const struct welcome_facts *facts,
  enum ui_welcome_answer answer) {
  if (facts->standing_by || welcome_turn_page(turn, facts) == UI_WELCOME_PAGE_NONE) {
    turn->start_asked = 0;
    return WELCOME_STEP_NONE;
  }
  if (answer == UI_WELCOME_ANSWER_SKIP) return end_turn(turn, WELCOME_STEP_LEAVE);
  const int start_wanted = turn->start_asked || answer == UI_WELCOME_ANSWER_START;
  if (!start_wanted) return WELCOME_STEP_NONE;
  if (facts->video == WELCOME_VIDEO_READY) return end_turn(turn, WELCOME_STEP_PLAY);
  if (facts->video == WELCOME_VIDEO_MISSING) {
    return end_turn(turn, turn->start_asked ? WELCOME_STEP_CANNOT_PLAY : WELCOME_STEP_LEAVE);
  }
  turn->start_asked = 1;
  return WELCOME_STEP_NONE;
}

static enum welcome_step end_turn(struct welcome_turn *turn, enum welcome_step step) {
  *turn = (struct welcome_turn){0};
  return step;
}

int welcome_video_finished(int picture_started, unsigned picture_still_ms, int paused) {
  return picture_started && !paused && picture_still_ms >= PICTURE_STILL_MS;
}

int welcome_video_tag_matches(const char *tag_text, const char *wanted_tag, char *sha256, long *bytes) {
  char tag[32] = "";
  char digest[SHA256_HEX + 1] = "";
  long size = 0;
  if (sscanf(tag_text, "%31s %64s %ld", tag, digest, &size) != 3) return 0;
  if (strcmp(tag, wanted_tag) || strlen(digest) != SHA256_HEX || size < 1) return 0;
  memcpy(sha256, digest, SHA256_HEX + 1);
  *bytes = size;
  return 1;
}

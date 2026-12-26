#ifndef FREETVBOX_AGENT_API_H
#define FREETVBOX_AGENT_API_H

#include "agent_access.h"
#include "media_session.h"
#include "ui_agent.h"

#define AGENT_API_PREFIX "/agent/"
#define AGENTS_API_PATH "/agents"
#define AGENT_PICTURE_PATH "/agent/screen.bmp "
#define AGENT_CALLER_HEADER "X-Freetvbox-Agent:"
#define AGENT_CALLER_SIZE (AGENT_ID_DIGITS + 1)

enum agent_action {
  AGENT_READ_STATE,
  AGENT_PLAY,
  AGENT_PLAYBACK,
  AGENT_STANDBY,
  AGENT_PRESS_KEY,
  AGENT_COPY_SCREEN,
  AGENT_SHOW_MESSAGE,
};

struct agent_play_order {
  enum ui_agent_play_kind kind;
  char uuid[UI_TEXT];
  int game;
  struct ui_media_file file;
  int from_start;
  int tv_wanted;
};

struct agent_state {
  int standing_by;
  int kids_menu;
  int kids_unlocked;
  int game_open;
  const char *screen;
  int sleep_minutes_left;
  int pressed_seconds_ago;
  struct ui_now_playing playing;
};

struct agent_screen_copy {
  uint32_t *pixels;
  int width;
  int height;
  int hidden;
};

struct agent_request {
  enum agent_action action;
  char caller[AGENT_CALLER_SIZE];
  struct agent_play_order play;
  struct ui_agent_playback_order playback;
  enum ui_key key;
  int seconds;
  char by[UI_AGENT_NAME_BYTES];
  char text[UI_AGENT_MESSAGE_BYTES];
  struct agent_state state;
  int woke;
  char replaced[UI_LONG_TEXT * 2];
  int standby_seconds;
  struct agent_screen_copy copy;
};

struct agent_api_hooks {
  int (*run)(struct agent_request *request, enum ui_agent_answer *answer);
  enum media_answer (*read_file)(const char *place, const char *path, struct media_facts *facts,
    int64_t *bytes);
  char *(*recording_states)(void);
  int64_t (*now)(void);
  const char *caller;
};

struct agent_api_call {
  const char *method;
  const char *path;
  const char *body;
};

int agent_api_answer(const struct agent_api_call *call, const struct agent_api_hooks *hooks,
  char **json);
int agents_api_answer(const struct agent_api_call *call, const struct agent_api_hooks *hooks,
  char **json);
void agent_api_caller(const char *request_text, char out[AGENT_CALLER_SIZE]);
enum ui_agent_answer agent_api_admission(const char *caller);
int agent_api_refusal(enum ui_agent_answer answer, char **json);

#endif

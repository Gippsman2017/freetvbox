#ifndef FREETVBOX_UI_AGENT_RULES_H
#define FREETVBOX_UI_AGENT_RULES_H

#include <stddef.h>
#include "ui.h"

#define UI_AGENT_NAME_CHARACTERS 40
#define UI_AGENT_NAME_BYTES (UI_AGENT_NAME_CHARACTERS * 4 + 1)
#define UI_AGENT_MESSAGE_CHARACTERS 100
#define UI_AGENT_MESSAGE_BYTES (UI_AGENT_MESSAGE_CHARACTERS * 4 + 1)
#define UI_AGENT_FALLBACK_NAME "AI agent"

enum ui_agent_screen {
  UI_AGENT_SCREEN_UNKNOWN,
  UI_AGENT_SCREEN_LIVE_TV,
  UI_AGENT_SCREEN_LISTENING,
  UI_AGENT_SCREEN_WATCHING_RECORDING,
  UI_AGENT_SCREEN_NEXT_EPISODE,
  UI_AGENT_SCREEN_WATCHING_FILE,
  UI_AGENT_SCREEN_PHOTOS,
  UI_AGENT_SCREEN_LOCK_PAGE,
  UI_AGENT_SCREEN_CHANNEL_LIST,
  UI_AGENT_SCREEN_RADIO_LIST,
  UI_AGENT_SCREEN_GUIDE,
  UI_AGENT_SCREEN_RADIO_GUIDE,
  UI_AGENT_SCREEN_GUIDE_CHANNEL,
  UI_AGENT_SCREEN_PROGRAMME,
  UI_AGENT_SCREEN_CATCH_UP_CODE,
  UI_AGENT_SCREEN_RECORDINGS,
  UI_AGENT_SCREEN_SCHEDULED,
  UI_AGENT_SCREEN_DELETED,
  UI_AGENT_SCREEN_YOUR_MEDIA,
  UI_AGENT_SCREEN_CHOICES,
  UI_AGENT_SCREEN_GAMES,
  UI_AGENT_SCREEN_GAME_COVER,
  UI_AGENT_SCREEN_GAME,
  UI_AGENT_SCREEN_MENU_LIVE_TV,
  UI_AGENT_SCREEN_MENU_GUIDE,
  UI_AGENT_SCREEN_MENU_RADIO,
  UI_AGENT_SCREEN_MENU_RECORDINGS,
  UI_AGENT_SCREEN_MENU_GAMES,
  UI_AGENT_SCREEN_MENU_KIDS,
  UI_AGENT_SCREEN_MENU_SETTINGS,
  UI_AGENT_SCREEN_SETTINGS,
  UI_AGENT_SCREEN_KEYBOARD,
  UI_AGENT_SCREEN_VOICE,
  UI_AGENT_SCREEN_HELP,
  UI_AGENT_SCREEN_QUESTION,
  UI_AGENT_SCREEN_PIN,
  UI_AGENT_SCREEN_PAIRING,
  UI_AGENT_SCREEN_REMOTE_SETUP,
  UI_AGENT_SCREEN_UPDATING,
  UI_AGENT_SCREEN_UNINSTALL,
  UI_AGENT_SCREEN_RESETTING,
  UI_AGENT_SCREEN_INSTALLING,
  UI_AGENT_SCREEN_INTRO,
  UI_AGENT_SCREEN_WELCOME_VIDEO,
  UI_AGENT_SCREEN_WELCOME_PAGE,
  UI_AGENT_SCREEN_KIDS_MENU,
  UI_AGENT_SCREEN_COUNT,
};

enum ui_agent_keys {
  UI_AGENT_KEYS_NONE,
  UI_AGENT_KEYS_LEAVE,
  UI_AGENT_KEYS_STAY_IN_MENU,
  UI_AGENT_KEYS_ALL,
};

struct ui_agent_screen_rule {
  const char *place;
  enum ui_agent_keys keys;
  int picture;
  int message;
  int play;
  int has_sheet;
};

enum ui_agent_act {
  UI_AGENT_PLAY,
  UI_AGENT_PLAYBACK,
  UI_AGENT_KEY,
  UI_AGENT_PICTURE,
  UI_AGENT_MESSAGE,
  UI_AGENT_ACT_COUNT,
};

enum ui_agent_answer {
  UI_AGENT_OK,
  UI_AGENT_KIDS_MENU,
  UI_AGENT_KIDS_OPEN,
  UI_AGENT_BLOCKED,
  UI_AGENT_PRIVATE_SCREEN,
  UI_AGENT_KEY_REFUSED,
  UI_AGENT_IN_STANDBY,
  UI_AGENT_IS_UPDATING,
  UI_AGENT_GAME_OPEN,
  UI_AGENT_NOTHING_PLAYS,
  UI_AGENT_CANNOT_PAUSE,
  UI_AGENT_CANNOT_SKIP,
  UI_AGENT_CANNOT_PLAY,
  UI_AGENT_NO_CHANNEL,
  UI_AGENT_NO_RECORDING,
  UI_AGENT_PLACE_GONE,
  UI_AGENT_BUSY,
  UI_AGENT_OFF,
  UI_AGENT_KEY_GONE,
  UI_AGENT_ANSWER_COUNT,
};

struct ui_agent_box {
  int standing_by;
  int kids_menu;
  int kids_unlocked;
  int installing;
};

const struct ui_agent_screen_rule *ui_agent_rule(enum ui_agent_screen screen);
int ui_agent_key_allowed(enum ui_agent_screen screen, enum ui_key key);
enum ui_agent_answer ui_agent_refusal(enum ui_agent_act act, const struct ui_agent_box *box,
  enum ui_agent_screen screen);
enum ui_key ui_agent_key_named(const char *name);
int ui_agent_game_named(const char *name);
int ui_agent_name_clean(const char *text, char *out, size_t size);
int ui_agent_name_allowed(const char *name);
int ui_agent_name_taken_by_box(const char *name);
int ui_agent_names_match(const char *one, const char *other);
int ui_agent_text_clean(const char *text, char *out, size_t size);
void ui_agent_message_text(const char *name, const char *text, char *out, size_t size);
void ui_agent_started_text(const char *title, const char *name, char *out, size_t size);

#endif

#ifndef FREETVBOX_SEARCH_EVERYWHERE_H
#define FREETVBOX_SEARCH_EVERYWHERE_H

#include "voice_intent.h"

#define SEARCH_EXACT 100
#define SEARCH_STARTS 90
#define SEARCH_PHRASE 85
#define SEARCH_WORDS 80
#define SEARCH_FUZZY_SHORTEST 4
#define SEARCH_GUESS_DISCOUNT 5
#define SEARCH_GUESS_MOST 94
#define SEARCH_WINNER_LEAD 20

enum search_group {
  SEARCH_GROUP_MENU,
  SEARCH_GROUP_LIVE,
  SEARCH_GROUP_GUIDE,
  SEARCH_GROUP_RECORDINGS,
  SEARCH_GROUP_SCHEDULED,
  SEARCH_GROUP_GAMES,
  SEARCH_GROUP_SETTINGS,
  SEARCH_GROUPS,
};

enum search_item {
  SEARCH_CHANNEL,
  SEARCH_PROGRAMME,
  SEARCH_RECORDING,
  SEARCH_RECORDING_FOLDER,
  SEARCH_SCHEDULED,
  SEARCH_GAME_FILE,
  SEARCH_BUILT_IN_GAME,
  SEARCH_SETTING,
  SEARCH_MENU,
};

struct search_scheduled {
  const char *title;
  int64_t start;
};

struct search_sources {
  const struct voice_catalogue *catalogue;
  const struct search_scheduled *scheduled;
  int scheduled_count;
  const char *const *games;
  int game_count;
  const char *const *place_titles;
  const char *const *place_paths;
  int games_only;
  int spoken;
};

struct search_hit {
  enum search_group group;
  enum search_item item;
  int index;
  int score;
  int count;
};

int search_score(const char *query, const char *text);
int search_everywhere(const char *query, const struct search_sources *sources,
  struct search_hit *hits, int limit);
int search_clear_winner(const struct search_hit *hits, int count);

#endif

#include <stdio.h>
#include <string.h>
#include "search_everywhere.h"
#include "spoken_guess.h"

#define NOW 1765440000
#define HOUR 3600
#define HIT_ROOM 32
#define KEY_ROOM 160
#define MISHEARINGS 3
#define SHORTEST_MISHEARD 4

enum outcome {
  OPENS,
  LISTS_FIRST,
  NOT_OPENED,
  NOTHING_FOUND,
};

struct heard_case {
  const char *heard;
  const char *wanted;
  enum outcome outcome;
  int on_the_box;
};

struct channel_case {
  const char *heard;
  int number;
};

static int failures;
static const char *every_place_title[UI_PLACE_COUNT];
static const char *every_place_path[UI_PLACE_COUNT];
static int misheard_games_compared;

static const struct voice_channel channels[] = {
  {2, "ABC TV"}, {20, "ABCTV HD"}, {22, "ABC Kids/ABC Family"}, {23, "ABC Entertains"},
  {24, "ABC NEWS"}, {3, "SBS ONE"}, {30, "SBS ONE HD"}, {32, "SBS World Movies"},
  {33, "SBS Food"}, {34, "NITV"}, {7, "7 Sydney"}, {72, "7two Sydney"}, {73, "7mate Sydney"},
  {74, "7Bravo Sydney"}, {75, "7flix Sydney"}, {9, "9HD Sydney"}, {92, "9GemHD Sydney"},
  {93, "9Go!HD Sydney"}, {94, "9LifeHD Sydney"}, {95, "9Rush Sydney"}, {10, "10 HD"},
  {11, "10 comedy"}, {12, "10 drama"}, {13, "Nickelodeon"},
};

static const struct voice_programme programmes[] = {
  {"Gogglebox Australia", 10, NOW + HOUR, NOW + 2 * HOUR, 1},
  {"The Block", 9, NOW + 2 * HOUR, NOW + 3 * HOUR, 2},
  {"Bluey", 22, NOW - HOUR / 2, NOW + HOUR / 2, 3},
  {"Peppa Pig", 22, NOW + HOUR, NOW + 2 * HOUR, 4},
  {"PAW Patrol", 13, NOW + HOUR, NOW + 2 * HOUR, 5},
  {"SpongeBob SquarePants", 13, NOW + 2 * HOUR, NOW + 3 * HOUR, 6},
  {"Seinfeld", 11, NOW + HOUR, NOW + 2 * HOUR, 7},
  {"Frasier", 11, NOW + 2 * HOUR, NOW + 3 * HOUR, 8},
  {"MasterChef Australia", 10, NOW + 3 * HOUR, NOW + 4 * HOUR, 9},
  {"Four Corners", 2, NOW + 4 * HOUR, NOW + 5 * HOUR, 10},
  {"Antiques Roadshow", 2, NOW + 5 * HOUR, NOW + 6 * HOUR, 11},
  {"The Big Bang Theory", 9, NOW + 5 * HOUR, NOW + 6 * HOUR, 12},
  {"Deal Or No Deal", 7, NOW + HOUR, NOW + 2 * HOUR, 13},
  {"Tipping Point", 9, NOW + 3 * HOUR, NOW + 4 * HOUR, 14},
  {"Hard Quiz", 2, NOW + 6 * HOUR, NOW + 7 * HOUR, 15},
  {"Test Cricket", 9, NOW - HOUR, NOW + 5 * HOUR, 16},
  {"Tennis: Australian Open", 7, NOW + HOUR, NOW + 9 * HOUR, 17},
  {"Two And A Half Men", 9, NOW + 7 * HOUR, NOW + 8 * HOUR, 18},
  {"Nine Perfect Strangers", 9, NOW + 8 * HOUR, NOW + 9 * HOUR, 19},
};

static const char *const recordings[] = {
  "Gogglebox Australia", "The Block", "The Traitors", "Take 5 With Zan Rowe",
};

static const char *const games[] = {
  "2048gb", "Airaki", "Big2Small", "Breksta's Cat", "Carazu", "CrossConnect", "Domination",
  "GB-Wordyl", "Game (Boy) of Life", "Max Pirate", "Max Pirate Extra Boom",
  "Moki, the Monster Kid", "PostBot", "Rebound", "Renegade Rush", "Rex Runner GB",
  "Sushi Nights", "Thwaite", "Tobu Tobu Girl", "Tobu Tobu Girl Deluxe",
};

static const char *place_titles[UI_PLACE_COUNT] = {
  [UI_PLACE_SETTINGS] = "Settings", [UI_PLACE_WIFI] = "Wi-Fi", [UI_PLACE_NETWORK] = "Network",
  [UI_PLACE_SCREENSAVER] = "Screensaver", [UI_PLACE_SUBTITLES] = "Subtitles and audio",
  [UI_PLACE_CLOCK] = "Clock", [UI_PLACE_RESTART] = "Restart", [UI_PLACE_TENNIS] = "Tennis",
  [UI_PLACE_STATUS] = "Status",
};

static const char *place_paths[UI_PLACE_COUNT] = {
  [UI_PLACE_SETTINGS] = "", [UI_PLACE_WIFI] = "Settings › Network",
  [UI_PLACE_NETWORK] = "Settings", [UI_PLACE_SCREENSAVER] = "Settings › Picture and sound",
  [UI_PLACE_SUBTITLES] = "Settings › Picture and sound", [UI_PLACE_CLOCK] = "Settings › System",
  [UI_PLACE_RESTART] = "Settings › System", [UI_PLACE_TENNIS] = "Games",
  [UI_PLACE_STATUS] = "Settings › System",
};

static const struct voice_catalogue catalogue = {
  channels, sizeof channels / sizeof *channels, programmes,
  sizeof programmes / sizeof *programmes, recordings, sizeof recordings / sizeof *recordings, NOW,
  games, sizeof games / sizeof *games,
};

static const struct search_sources spoken = {
  &catalogue, NULL, 0, games, sizeof games / sizeof *games, place_titles, place_paths, 0, 1,
};

static const struct heard_case heard_cases[] = {
  {"Thwaighted.", "Thwaite", LISTS_FIRST, 0},
  {"Thwaite weight,", "Thwaite", NOT_OPENED, 0},
  {"Thwaite,", "Thwaite", OPENS, 0},
  {"Thwart.", "Thwaite", LISTS_FIRST, 0},
  {"Titus.", NULL, NOTHING_FOUND, 1},
  {"Settling.", "Settings", LISTS_FIRST, 0},
  {"Mocky the monster,", "Moki, the Monster Kid", OPENS, 0},
  {"Thwote.", "Thwaite", OPENS, 0},
  {"thwate", "Thwaite", OPENS, 0},
  {"Thway te.", "Thwaite", OPENS, 0},
  {"Thwite", "Thwaite", OPENS, 0},
  {"thwaited", "Thwaite", LISTS_FIRST, 0},
  {"Pirate extra broom.", "Max Pirate Extra Boom", OPENS, 0},
  {"Max pirate extra broom.", "Max Pirate Extra Boom", OPENS, 0},
  {"Max pirate ecstasy", "Max Pirate Extra Boom", LISTS_FIRST, 0},
  {"Pirate extra boom", "Max Pirate Extra Boom", OPENS, 0},
  {"Kross konnect.", "CrossConnect", OPENS, 0},
  {"Post bot.", "PostBot", OPENS, 0},
  {"Sushi night.", "Sushi Nights", OPENS, 0},
  {"Karazu", "Carazu", OPENS, 0},
  {"Moki the mon stir kid", "Moki, the Monster Kid", OPENS, 0},
  {"Renegade rushing.", "Renegade Rush", LISTS_FIRST, 0},
  {"Arrack.", "Airaki", LISTS_FIRST, 0},
  {"Snack.", "Snake", NOT_OPENED, 0},
  {"Traders.", "The Traitors", LISTS_FIRST, 0},
  {"Sign field.", "Seinfeld", LISTS_FIRST, 0},
  {"Pepper pig.", "Peppa Pig", LISTS_FIRST, 0},
  {"Gobble box.", "Gogglebox Australia", LISTS_FIRST, 0},
  {"Pour patrol.", "PAW Patrol", LISTS_FIRST, 0},
  {"Blue E.", "Bluey", LISTS_FIRST, 0},
  {"Master chief.", "MasterChef Australia", LISTS_FIRST, 0},
  {"News.", "ABC NEWS", LISTS_FIRST, 0},
  {"Two and a half man.", "Two And A Half Men", LISTS_FIRST, 0},
  {"Nine perfect stranger.", "Nine Perfect Strangers", LISTS_FIRST, 0},
  {"Play thwate.", "Thwaite", OPENS, 0},
  {"Find thwate.", "Thwaite", NOT_OPENED, 0},
  {"Record thwate.", "Thwaite", NOT_OPENED, 0},
  {"Remind me about thwate.", "Thwaite", NOT_OPENED, 0},
  {"Seven flicks.", "7flix Sydney", LISTS_FIRST, 0},
  {"Antique roadshow.", "Antiques Roadshow", LISTS_FIRST, 0},
  {"Tennis.", "Tennis", NOT_OPENED, 0},
  {"Runner.", "Runner", NOT_OPENED, 0},
  {"Tobu.", "Tobu Tobu Girl", NOT_OPENED, 0},
  {"Thwack.", "Thwaite", NOT_OPENED, 0},
  {"Thwarts.", "Thwaite", NOT_OPENED, 0},
  {"Thwarted.", "Thwaite", NOT_OPENED, 0},
  {"Weather.", NULL, NOTHING_FOUND, 0},
  {"Hello.", NULL, NOTHING_FOUND, 0},
  {"Texas.", NULL, NOTHING_FOUND, 0},
  {"Menace.", NULL, NOTHING_FOUND, 0},
  {"Sport.", NULL, NOTHING_FOUND, 0},
  {"Private.", "Max Pirate", NOT_OPENED, 0},
};

static const struct channel_case channel_cases[] = {
  {"Nine HD.", 9}, {"ABC kids.", 22}, {"A B C kids", 22}, {"Nine gem.", 92},
  {"Seven mate.", 73}, {"SBS food", 33}, {"Nine go.", 93}, {"Ten drama", 12},
  {"Nickelodeon", 13}, {"Channel nine HD", 9}, {"Nickel Odeon.", 13},
};

static void test_sounds(void);
static void test_scores(void);
static void test_heard_cases(void);
static void test_channel_cases(void);
static void test_typed_search_unchanged(void);
static void test_clear_winner(void);
static void test_misheard_names(void);
static void fill_every_place(void);
static int game_place(enum ui_place place);
static void check_misheard_game(const char *game);
static void check_misheard_place(const char *phrase);
static int misheard(const char *name, int how, char *out, size_t size);
static void check_no_fuzzy_place_opens(const char *heard, const struct voice_intent *intent);
static int best_game_score(const struct search_hit *hits, int count, const char *game);
static int best_setting_score(const struct search_hit *hits, int count);
static int heard_case_passes(const struct heard_case *wanted);
static const char *hit_title(const struct search_hit *hit);
static const char *outcome_name(enum outcome outcome);
static int guess(const char *heard, const char *name);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_sounds();
  test_scores();
  test_heard_cases();
  test_channel_cases();
  test_typed_search_unchanged();
  test_clear_winner();
  test_misheard_names();
  if (failures) {
    printf("spoken_guess_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("spoken_guess_test: all passed\n");
  return 0;
}

static void test_sounds(void) {
  const char *test = "sounds";
  const struct {
    const char *letters;
    const char *sounds;
  } cases[] = {
    {"thwaite", "QWT"}, {"thwate", "QWT"}, {"thweight", "QWT"}, {"thwaighted", "QWTT"},
    {"crossconnect", "KRSKNKT"}, {"krosskonnect", "KRSKNKT"}, {"traitors", "TRTRS"},
    {"traders", "TRTRS"}, {"seinfeld", "SNFLT"}, {"signfield", "SNFLT"}, {"bluey", "PL"},
    {"knight", "NT"}, {"7mate", "7MT"},
  };
  for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
    char sounds[KEY_ROOM];
    spoken_guess_sounds(cases[i].letters, sounds, sizeof sounds);
    expect(!strcmp(sounds, cases[i].sounds), test, cases[i].letters);
  }
}

static void test_scores(void) {
  const char *test = "scores";
  expect(guess("thwate", "Thwaite") >= SPOKEN_GUESS_SURE, test, "one vowel slip is sure");
  expect(guess("thwaighted", "Thwaite") >= SPOKEN_GUESS_LEAST, test, "thwaighted is a guess");
  expect(guess("thwaighted", "Thwaite") < SPOKEN_GUESS_SURE, test, "thwaighted is not sure");
  expect(guess("pirate extra broom", "Max Pirate Extra Boom") >= SPOKEN_GUESS_SURE, test,
    "the end of a title");
  expect(guess("mocky the monster", "Moki, the Monster Kid") >= SPOKEN_GUESS_SURE, test,
    "the start of a long title");
  expect(guess("thw", "Thwaite") == 0, test, "three letters are too few");
  expect(guess("thwacks", "Thwaite") == 0, test, "letters alike but sounds apart");
  expect(guess("thwaite weight", "Thwaite") == 0, test, "too many letters apart");
  expect(guess("weather", "Heather") < SPOKEN_GUESS_SURE, test, "a real word is never sure");
  expect(guess("", "Thwaite") == 0, test, "empty heard");
  expect(guess("thwaite", "") == 0, test, "empty name");
}

static void test_heard_cases(void) {
  int box = 0;
  int box_count = 0;
  int synthetic = 0;
  int synthetic_count = 0;
  for (size_t i = 0; i < sizeof heard_cases / sizeof *heard_cases; i++) {
    const int passed = heard_case_passes(&heard_cases[i]);
    if (!passed) failures++;
    if (heard_cases[i].on_the_box) {
      box += passed;
      box_count++;
      continue;
    }
    synthetic += passed;
    synthetic_count++;
  }
  printf("spoken_guess_test: heard cases box %d/%d, synthetic %d/%d\n", box, box_count,
    synthetic, synthetic_count);
}

static int heard_case_passes(const struct heard_case *wanted) {
  char query[VOICE_INTENT_TEXT];
  struct voice_intent intent;
  voice_intent_match(wanted->heard, &catalogue, &intent);
  snprintf(query, sizeof query, "%s", intent.query);
  struct search_hit hits[HIT_ROOM];
  const int count = search_everywhere(query, &spoken, hits, HIT_ROOM);
  const int winner = intent.open_best ? search_clear_winner(hits, count) : -1;
  const char *top = count ? hit_title(&hits[0]) : "";
  int passed = 0;
  if (wanted->outcome == OPENS) passed = winner >= 0 && !strcmp(hit_title(&hits[winner]),
    wanted->wanted);
  if (wanted->outcome == LISTS_FIRST) passed = winner < 0 && !strcmp(top, wanted->wanted);
  if (wanted->outcome == NOT_OPENED) {
    passed = winner < 0 || strcmp(hit_title(&hits[winner]), wanted->wanted);
  }
  if (wanted->outcome == NOTHING_FOUND) passed = count == 0;
  if (intent.kind != VOICE_INTENT_SEARCH) passed = 0;
  if (!passed) {
    printf("FAIL heard \"%s\": wanted %s \"%s\", got kind %d, %d hit%s, top \"%s\" "
      "score %d, %s\n", wanted->heard, outcome_name(wanted->outcome),
      wanted->wanted ? wanted->wanted : "", intent.kind, count, count == 1 ? "" : "s", top,
      count ? hits[0].score : 0, winner >= 0 ? "opened" : "listed");
  }
  return passed;
}

static void test_channel_cases(void) {
  for (size_t i = 0; i < sizeof channel_cases / sizeof *channel_cases; i++) {
    struct voice_intent intent;
    voice_intent_match(channel_cases[i].heard, &catalogue, &intent);
    expect(intent.kind == VOICE_INTENT_TUNE && intent.channel_number == channel_cases[i].number,
      "channel", channel_cases[i].heard);
  }
}

static void test_typed_search_unchanged(void) {
  const char *test = "typed search";
  struct search_sources typed = spoken;
  typed.spoken = 0;
  struct search_hit hits[HIT_ROOM];
  expect(search_everywhere("thwaighted", &typed, hits, HIT_ROOM) == 0, test,
    "typed text gets no guesses");
  expect(search_everywhere("thwaighted", &spoken, hits, HIT_ROOM) == 1, test,
    "spoken text gets one guess");
}

static void test_clear_winner(void) {
  const char *test = "clear winner";
  const struct search_hit alone[] = {{SEARCH_GROUP_GAMES, SEARCH_GAME_FILE, 0, 85, 1}};
  expect(search_clear_winner(alone, 1) == 0, test, "one strong game");
  const struct search_hit weak[] = {{SEARCH_GROUP_GAMES, SEARCH_GAME_FILE, 0, 79, 1}};
  expect(search_clear_winner(weak, 1) < 0, test, "a weak game is listed");
  const struct search_hit close[] = {
    {SEARCH_GROUP_GAMES, SEARCH_BUILT_IN_GAME, 0, 100, 1},
    {SEARCH_GROUP_GAMES, SEARCH_GAME_FILE, 1, 85, 1},
  };
  expect(search_clear_winner(close, 2) < 0, test, "a close second is listed");
  const struct search_hit apart[] = {
    {SEARCH_GROUP_SETTINGS, SEARCH_SETTING, 3, 60, 1},
    {SEARCH_GROUP_GAMES, SEARCH_GAME_FILE, 1, 90, 1},
  };
  expect(search_clear_winner(apart, 2) == 1, test, "the best hit wherever it is");
  const struct search_hit programme[] = {{SEARCH_GROUP_GUIDE, SEARCH_PROGRAMME, 0, 100, 1}};
  expect(search_clear_winner(programme, 1) < 0, test, "programmes are listed");
  const struct search_hit recording[] = {{SEARCH_GROUP_RECORDINGS, SEARCH_RECORDING, 0, 100, 1}};
  expect(search_clear_winner(recording, 1) < 0, test, "recordings are listed");
  expect(search_clear_winner(NULL, 0) < 0, test, "no hits");
}

static void test_misheard_names(void) {
  fill_every_place();
  for (size_t i = 0; i < sizeof games / sizeof *games; i++) check_misheard_game(games[i]);
  check_misheard_game("Snake");
  check_misheard_game("Bricks");
  enum ui_place place;
  const char *phrase;
  for (int i = 0; (phrase = voice_intent_place_phrase(i, &place)); i++) {
    check_misheard_place(phrase);
  }
  printf("spoken_guess_test: %d misheard game names searched beside every place\n",
    misheard_games_compared);
}

static void fill_every_place(void) {
  enum ui_place place;
  const char *phrase;
  for (int i = 0; (phrase = voice_intent_place_phrase(i, &place)); i++) {
    if (every_place_title[place] || game_place(place)) continue;
    every_place_title[place] = phrase;
    every_place_path[place] = "Settings";
  }
}

static int game_place(enum ui_place place) {
  return place == UI_PLACE_GAMES || place == UI_PLACE_SNAKE || place == UI_PLACE_TENNIS ||
    place == UI_PLACE_BRICKS || place == UI_PLACE_RUNNER;
}

static void check_misheard_game(const char *game) {
  for (int how = 0; how < MISHEARINGS; how++) {
    char heard[KEY_ROOM];
    if (!misheard(game, how, heard, sizeof heard)) continue;
    struct voice_intent intent;
    voice_intent_match(heard, &catalogue, &intent);
    check_no_fuzzy_place_opens(heard, &intent);
    if (intent.kind != VOICE_INTENT_SEARCH) continue;
    struct search_sources everywhere = spoken;
    everywhere.place_titles = every_place_title;
    everywhere.place_paths = every_place_path;
    struct search_hit hits[HIT_ROOM];
    const int count = search_everywhere(intent.query, &everywhere, hits, HIT_ROOM);
    const int winner = intent.open_best ? search_clear_winner(hits, count) : -1;
    const int game_score = best_game_score(hits, count, game);
    const int setting_score = best_setting_score(hits, count);
    misheard_games_compared++;
    const int setting_opens = winner >= 0 && hits[winner].item == SEARCH_SETTING;
    if (!setting_opens && setting_score <= game_score) continue;
    failures++;
    printf("FAIL misheard game \"%s\" as \"%s\": a setting scores %d, the game %d%s\n", game,
      heard, setting_score, game_score, setting_opens ? ", the setting opens" : "");
  }
}

static void check_misheard_place(const char *phrase) {
  for (int how = 0; how < MISHEARINGS; how++) {
    char heard[KEY_ROOM];
    if (!misheard(phrase, how, heard, sizeof heard)) continue;
    struct voice_intent intent;
    voice_intent_match(heard, &catalogue, &intent);
    check_no_fuzzy_place_opens(heard, &intent);
  }
}

static int misheard(const char *name, int how, char *out, size_t size) {
  char key[KEY_ROOM];
  voice_intent_title_key(name, key, sizeof key);
  const size_t length = strlen(key);
  if (length < SHORTEST_MISHEARD || strpbrk(key, "0123456789")) return 0;
  snprintf(out, size, "%s", key);
  if (how == 0) {
    char *vowel = strpbrk(out + 1, "aeiou");
    if (!vowel) return 0;
    *vowel = *vowel == 'u' ? 'a' : (char)strchr("aeiou", *vowel)[1];
    return 1;
  }
  if (how == 1) {
    if (key[length - 1] == 's') out[length - 1] = 0;
    else snprintf(out, size, "%ss", key);
    return 1;
  }
  const size_t middle = length / 2;
  const char swapped = out[middle];
  out[middle] = out[middle + 1];
  out[middle + 1] = swapped;
  return out[middle] != ' ' && out[middle + 1] != ' ' && out[middle] != out[middle + 1];
}

static void check_no_fuzzy_place_opens(const char *heard, const struct voice_intent *intent) {
  if (intent->kind != VOICE_INTENT_OPEN || intent->score >= VOICE_SCORE_ACT) return;
  failures++;
  printf("FAIL misheard \"%s\": opened place %d on a fuzzy score of %d\n", heard, intent->place,
    intent->score);
}

static int best_game_score(const struct search_hit *hits, int count, const char *game) {
  int best = 0;
  for (int i = 0; i < count; i++) {
    if (hits[i].group != SEARCH_GROUP_GAMES || strcmp(hit_title(&hits[i]), game)) continue;
    if (hits[i].score > best) best = hits[i].score;
  }
  return best;
}

static int best_setting_score(const struct search_hit *hits, int count) {
  int best = 0;
  for (int i = 0; i < count; i++) {
    if (hits[i].item == SEARCH_SETTING && hits[i].score > best) best = hits[i].score;
  }
  return best;
}

static const char *hit_title(const struct search_hit *hit) {
  switch (hit->item) {
    case SEARCH_CHANNEL:
      return channels[hit->index].name;
    case SEARCH_PROGRAMME:
      return programmes[hit->index].title;
    case SEARCH_RECORDING:
    case SEARCH_RECORDING_FOLDER:
      return recordings[hit->index];
    case SEARCH_GAME_FILE:
      return games[hit->index];
    case SEARCH_BUILT_IN_GAME:
      return hit->index == UI_PLACE_SNAKE ? "Snake"
        : hit->index == UI_PLACE_TENNIS ? "Tennis"
        : hit->index == UI_PLACE_RUNNER ? "Runner"
        : "Bricks";
    case SEARCH_SETTING:
    case SEARCH_MENU:
      return place_titles[hit->index] ? place_titles[hit->index] : "";
    case SEARCH_SCHEDULED:
      return "";
  }
  return "";
}

static const char *outcome_name(enum outcome outcome) {
  if (outcome == OPENS) return "opens";
  if (outcome == LISTS_FIRST) return "lists first";
  if (outcome == NOT_OPENED) return "not opened";
  return "nothing found";
}

static int guess(const char *heard, const char *name) {
  char heard_key[KEY_ROOM];
  char name_key[KEY_ROOM];
  voice_intent_title_key(heard, heard_key, sizeof heard_key);
  voice_intent_title_key(name, name_key, sizeof name_key);
  return spoken_guess_score(heard_key, name_key);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

#include <stdio.h>
#include <string.h>
#include "search_everywhere.h"

#define NOW 1000000
#define HIT_ROOM 32

static int failures;

static const struct voice_channel channels[] = {
  {2, "ABC TV Sydney"}, {7, "7 Sydney"}, {10, "10 Peach"}, {22, "ABC Kids/ABC Family"},
};

static const struct voice_programme programmes[] = {
  {"MasterChef Australia", 10, NOW + 7200, NOW + 9000, 1},
  {"MasterChef Australia", 10, NOW - 600, NOW + 1200, 2},
  {"The Chase Australia", 7, NOW + 3600, NOW + 5400, 3},
  {"Bluey", 2, NOW - 7200, NOW - 3600, 4},
  {"Bluey", 22, NOW + 600, NOW + 1200, 5},
  {"Gardening Australia", 2, NOW + 600, NOW + 4200, 6},
  {"Four Corners", 2, NOW + 9000, NOW + 12600, 7},
  {"Clock Tower Mysteries", 7, NOW + 600, NOW + 2400, 8},
  {"Tennis: Australian Open", 7, NOW + 600, NOW + 9000, 9},
  {"Thwarted", 10, NOW + 9000, NOW + 10800, 10},
  {"Runner Beans", 2, NOW + 12600, NOW + 14400, 11},
};

static const char *const recordings[] = {
  "Bluey", "Gruen", "MasterChef Australia", "MasterChef Australia",
};

static const char *const games[] = {
  "2048gb", "CrossConnect", "Domination", "Max Pirate", "Max Pirate Extra Boom",
  "Renegade Rush", "Rex Runner GB", "Thwaite",
};

static const struct search_scheduled scheduled[] = {
  {"Hard Quiz", NOW + 86400}, {"Spicks and Specks", NOW + 172800},
};

static const char *place_titles[UI_PLACE_COUNT] = {
  [UI_PLACE_LIVE_TV] = "Live TV", [UI_PLACE_SETTINGS] = "Settings", [UI_PLACE_WIFI] = "Wi-Fi",
  [UI_PLACE_NETWORK] = "Network", [UI_PLACE_SCREENSAVER] = "Screensaver",
  [UI_PLACE_BOX] = "Box", [UI_PLACE_SUBTITLES] = "Subtitles and audio",
  [UI_PLACE_SUBTITLE_STYLE] = "Subtitle style", [UI_PLACE_CLOCK] = "Clock",
  [UI_PLACE_YOUR_GAMES] = "Your games", [UI_PLACE_TENNIS] = "Tennis",
  [UI_PLACE_RESTART] = "Restart", [UI_PLACE_UPDATE_GUIDE] = "Update guide",
  [UI_PLACE_CORNER_GOALS] = "Corner goals", [UI_PLACE_MENU_TITLE] = "Menu title",
  [UI_PLACE_KIDS] = "Kids", [UI_PLACE_KIDS_SETTINGS] = "Kids",
};

static const char *place_paths[UI_PLACE_COUNT] = {
  [UI_PLACE_LIVE_TV] = "", [UI_PLACE_SETTINGS] = "", [UI_PLACE_WIFI] = "Settings › Network",
  [UI_PLACE_NETWORK] = "Settings", [UI_PLACE_SCREENSAVER] = "Settings › Picture and sound",
  [UI_PLACE_BOX] = "Settings › System › Status",
  [UI_PLACE_SUBTITLES] = "Settings › Picture and sound",
  [UI_PLACE_SUBTITLE_STYLE] = "Settings › Picture and sound",
  [UI_PLACE_CLOCK] = "Settings › System", [UI_PLACE_YOUR_GAMES] = "Settings › Games",
  [UI_PLACE_TENNIS] = "Games", [UI_PLACE_RESTART] = "Settings › System",
  [UI_PLACE_UPDATE_GUIDE] = "Settings › Channels",
  [UI_PLACE_CORNER_GOALS] = "Settings › Picture and sound › Screensaver",
  [UI_PLACE_MENU_TITLE] = "Settings › System", [UI_PLACE_KIDS] = "",
  [UI_PLACE_KIDS_SETTINGS] = "Settings",
};

static const struct voice_catalogue catalogue = {
  channels, sizeof channels / sizeof *channels, programmes,
  sizeof programmes / sizeof *programmes, recordings, sizeof recordings / sizeof *recordings, NOW,
  NULL, 0,
};

static const struct search_sources sources = {
  &catalogue, scheduled, sizeof scheduled / sizeof *scheduled, games,
  sizeof games / sizeof *games, place_titles, place_paths, 0, 0,
};

static void test_scores(void);
static void test_game_file_name(void);
static void test_spoken_slips(void);
static void test_built_in_games(void);
static void test_settings(void);
static void test_kids(void);
static void test_games_only(void);
static void test_group_order(void);
static void test_programmes(void);
static void test_recordings(void);
static void test_scheduled_and_channels(void);
static void test_caps(void);
static void test_nothing(void);
static int search(const char *query, struct search_hit *hits);
static int find(const struct search_hit *hits, int count, enum search_item item, int index);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_scores();
  test_game_file_name();
  test_spoken_slips();
  test_built_in_games();
  test_settings();
  test_kids();
  test_games_only();
  test_group_order();
  test_programmes();
  test_recordings();
  test_scheduled_and_channels();
  test_caps();
  test_nothing();
  if (failures) {
    printf("search_everywhere_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("search_everywhere_test: all passed\n");
  return 0;
}

static void test_scores(void) {
  const char *test = "scores";
  expect(search_score("thwaite", "Thwaite") == SEARCH_EXACT, test, "same name");
  expect(search_score("THWAITE", "Thwaite") == SEARCH_EXACT, test, "any case");
  expect(search_score("chase", "The Chase") == SEARCH_EXACT, test, "a leading The is dropped");
  expect(search_score("thw", "Thwaite") == SEARCH_STARTS, test, "typed start");
  expect(search_score("chase aus", "The Chase Australia") >= SEARCH_PHRASE, test,
    "typed phrase inside");
  expect(search_score("aus chase", "The Chase Australia") == SEARCH_WORDS, test,
    "typed words in any order");
  expect(search_score("hase", "The Chase Australia") < SEARCH_WORDS, test,
    "inside a word only as a typo");
  expect(search_score("wi-fi", "Wi-Fi") == SEARCH_EXACT, test, "punctuation ignored");
  expect(search_score("", "Thwaite") == 0, test, "empty query");
  expect(search_score("thwaite", "") == 0, test, "empty name");
}

static void test_game_file_name(void) {
  const char *test = "game file name";
  struct search_hit hits[HIT_ROOM];
  const int count = search("thwaite", hits);
  expect(count >= 1, test, "a result");
  expect(hits[0].group == SEARCH_GROUP_GAMES && hits[0].item == SEARCH_GAME_FILE &&
    hits[0].index == 7, test, "the Your games file first");
  expect(hits[0].score == SEARCH_EXACT, test, "an exact match");
  expect(find(hits, count, SEARCH_PROGRAMME, 9) < 0, test,
    "no Thwarted by typo beside an exact match");
  const int slip = search("thwate", hits);
  expect(find(hits, slip, SEARCH_PROGRAMME, 9) >= 0, test, "Thwarted listed beside a slip");
}

static void test_spoken_slips(void) {
  const char *test = "spoken slips";
  struct search_hit hits[HIT_ROOM];
  const char *const slips[] = {"thwate", "thwite", "thwai te", "thwaite."};
  for (size_t i = 0; i < sizeof slips / sizeof *slips; i++) {
    const int count = search(slips[i], hits);
    expect(count >= 1 && hits[0].item == SEARCH_GAME_FILE && hits[0].index == 7, test, slips[i]);
  }
  expect(search_score("tha", "Thwaite") == 0, test, "three letters get no sound match");
  expect(search_score("thwate", "Thwaite") >= VOICE_SCORE_SEARCH, test, "thwate sounds alike");
  const int snack = search("snack", hits);
  expect(find(hits, snack, SEARCH_BUILT_IN_GAME, UI_PLACE_SNAKE) >= 0, test,
    "snack lists Snake as a result");
  expect(search_score("gem", "Gym") == 0, test, "short words need an exact match");
}

static void test_built_in_games(void) {
  const char *test = "built-in games";
  struct search_hit hits[HIT_ROOM];
  const int count = search("tennis", hits);
  expect(count >= 2 && hits[0].group == SEARCH_GROUP_GAMES, test, "Games first for an exact name");
  expect(hits[0].item == SEARCH_BUILT_IN_GAME && hits[0].index == UI_PLACE_TENNIS, test,
    "Tennis first");
  expect(find(hits, count, SEARCH_PROGRAMME, 8) >= 0, test, "the guide programme also listed");
  const int bricks = search("bricks", hits);
  expect(bricks >= 1 && hits[0].item == SEARCH_BUILT_IN_GAME && hits[0].index == UI_PLACE_BRICKS,
    test, "Bricks");
  const int runners = search("runner", hits);
  expect(runners >= 2 && hits[0].item == SEARCH_BUILT_IN_GAME && hits[0].index == UI_PLACE_RUNNER,
    test, "Runner");
  expect(find(hits, runners, SEARCH_GAME_FILE, 6) >= 0, test, "Rex Runner GB also listed");
  const int golf = search("mini golf", hits);
  expect(golf >= 1 && hits[0].item == SEARCH_BUILT_IN_GAME && hits[0].index == UI_PLACE_GOLF,
    test, "Mini golf");
  const int racers = search("racer", hits);
  expect(racers >= 1 && hits[0].item == SEARCH_BUILT_IN_GAME && hits[0].index == UI_PLACE_RACER,
    test, "Racer");
}

static void test_games_only(void) {
  const char *test = "games only";
  struct search_sources scoped = sources;
  scoped.games_only = 1;
  struct search_hit hits[HIT_ROOM];
  const int count = search_everywhere("runner", &scoped, hits, HIT_ROOM);
  expect(count >= 2, test, "the games still match");
  int outside = 0;
  for (int i = 0; i < count; i++) outside += hits[i].group != SEARCH_GROUP_GAMES;
  expect(!outside, test, "only the Games group is returned");
  expect(find(hits, count, SEARCH_PROGRAMME, 10) < 0, test, "the guide programme is left out");
  const int wide = search("runner", hits);
  expect(wide > count, test, "the unscoped search still returns other groups");
  expect(search_everywhere("wifi", &scoped, hits, HIT_ROOM) == 0, test, "settings left out");
}

static void test_settings(void) {
  const char *test = "settings";
  struct search_hit hits[HIT_ROOM];
  const struct {
    const char *query;
    enum ui_place place;
  } cases[] = {
    {"wifi", UI_PLACE_WIFI}, {"Wi-Fi", UI_PLACE_WIFI}, {"wireless", UI_PLACE_WIFI},
    {"screensaver", UI_PLACE_SCREENSAVER}, {"screen saver", UI_PLACE_SCREENSAVER},
    {"corner goals", UI_PLACE_CORNER_GOALS}, {"menu title", UI_PLACE_MENU_TITLE},
    {"greeting", UI_PLACE_MENU_TITLE},
    {"restart", UI_PLACE_RESTART}, {"reboot", UI_PLACE_RESTART},
    {"update guide", UI_PLACE_UPDATE_GUIDE}, {"refresh the guide", UI_PLACE_UPDATE_GUIDE}, {"subtitles", UI_PLACE_SUBTITLES},
    {"captions", UI_PLACE_SUBTITLES}, {"your games", UI_PLACE_YOUR_GAMES},
    {"settings", UI_PLACE_SETTINGS}, {"wifi settings", UI_PLACE_WIFI},
    {"kids settings", UI_PLACE_KIDS_SETTINGS},
  };
  for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
    const int count = search(cases[i].query, hits);
    expect(count >= 1 && hits[0].group == SEARCH_GROUP_SETTINGS && hits[0].item == SEARCH_SETTING &&
      hits[0].index == (int)cases[i].place, test, cases[i].query);
  }
  const int typed = search("wi", hits);
  expect(find(hits, typed, SEARCH_SETTING, UI_PLACE_WIFI) >= 0, test, "typed wi finds Wi-Fi");
  const int live = search("live tv", hits);
  expect(find(hits, live, SEARCH_SETTING, UI_PLACE_LIVE_TV) < 0, test,
    "places outside Settings are not settings results");
  const int subtitle = search("subtitle", hits);
  expect(find(hits, subtitle, SEARCH_SETTING, UI_PLACE_SUBTITLE_STYLE) >= 0, test,
    "a word start lists every page with it");
}

static void test_kids(void) {
  const char *test = "kids";
  static const char *const words[] = {"kids", "Kids", "kids menu", "open kids"};
  static const struct voice_channel kids_channels[] = {{22, "ABC Kids/ABC Family"}, {5, "Kids"}};
  const struct voice_catalogue with_channels = {kids_channels, 2, programmes,
    sizeof programmes / sizeof *programmes, recordings, 0, NOW, NULL, 0};
  struct search_hit hits[HIT_ROOM];
  for (int spoken = 0; spoken < 2; spoken++) {
    struct search_sources asked = sources;
    asked.catalogue = &with_channels;
    asked.spoken = spoken;
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
      const int count = search_everywhere(words[i], &asked, hits, HIT_ROOM);
      expect(count >= 2 && hits[0].item == SEARCH_MENU && hits[0].index == UI_PLACE_KIDS, test,
        "the Kids screen is first");
      expect(find(hits, count, SEARCH_SETTING, UI_PLACE_KIDS_SETTINGS) > 0, test,
        "the settings of Kids come after it");
    }
    static const char *const others[] = {"open", "op", "menu", "the", "open the"};
    for (size_t i = 0; i < sizeof others / sizeof *others; i++) {
      const int found = search_everywhere(others[i], &asked, hits, HIT_ROOM);
      expect(find(hits, found, SEARCH_MENU, UI_PLACE_KIDS) < 0, test,
        "a word that does not name Kids does not find its screen");
    }
    expect(search_everywhere("kid", &asked, hits, HIT_ROOM) && hits[0].item == SEARCH_MENU, test,
      "the start of the word finds it");
    int count = search_everywhere("kids settings", &asked, hits, HIT_ROOM);
    expect(count >= 1 && hits[0].item == SEARCH_SETTING &&
      hits[0].index == UI_PLACE_KIDS_SETTINGS, test, "kids settings finds the settings first");
    const char *titles[UI_PLACE_COUNT];
    memcpy(titles, place_titles, sizeof titles);
    titles[UI_PLACE_KIDS] = NULL;
    asked.place_titles = titles;
    count = search_everywhere("kids", &asked, hits, HIT_ROOM);
    expect(find(hits, count, SEARCH_MENU, UI_PLACE_KIDS) < 0 &&
      find(hits, count, SEARCH_SETTING, UI_PLACE_KIDS_SETTINGS) >= 0, test,
      "with Kids not in the menu only its settings are found");
  }
}

static void test_group_order(void) {
  const char *test = "group order";
  struct search_hit hits[HIT_ROOM];
  const int clock = search("clock", hits);
  expect(clock >= 2 && hits[0].group == SEARCH_GROUP_SETTINGS && hits[0].index == UI_PLACE_CLOCK,
    test, "an exact setting before a programme that starts with the word");
  expect(hits[1].group == SEARCH_GROUP_GUIDE && hits[1].index == 7, test,
    "the programme next");
  const int australia = search("australia", hits);
  expect(australia == 5, test, "three titles, a folder and the tennis");
  expect(hits[0].group == SEARCH_GROUP_LIVE && hits[0].index == 1, test,
    "Live TV first on a tie");
  expect(hits[1].group == SEARCH_GROUP_GUIDE && hits[australia - 1].group ==
    SEARCH_GROUP_RECORDINGS, test, "then Guide, then Recordings");
  for (int i = 1; i < australia; i++) {
    expect(hits[i].group >= hits[i - 1].group, test, "groups stay together");
  }
}

static void test_programmes(void) {
  const char *test = "programmes";
  struct search_hit hits[HIT_ROOM];
  const int count = search("bluey", hits);
  expect(count == 2, test, "one programme and one recording");
  expect(hits[0].group == SEARCH_GROUP_GUIDE && hits[0].index == 4, test,
    "the next airing, not the finished one");
  expect(hits[1].item == SEARCH_RECORDING && hits[1].index == 0, test, "then the recording");
  const int master = search("master", hits);
  expect(master == 2, test, "one title once, plus the folder");
  expect(hits[0].group == SEARCH_GROUP_LIVE && hits[0].index == 1, test,
    "the airing on now goes to Live TV");
}

static void test_recordings(void) {
  const char *test = "recordings";
  struct search_hit hits[HIT_ROOM];
  const int count = search("masterchef", hits);
  const int folder = find(hits, count, SEARCH_RECORDING_FOLDER, 2);
  expect(folder >= 0, test, "two recordings of a title make one folder");
  expect(folder >= 0 && hits[folder].count == 2, test, "the folder counts its recordings");
  expect(find(hits, count, SEARCH_RECORDING, 3) < 0, test, "no second row for the same title");
  const int gruen = search("gruen", hits);
  expect(gruen == 1 && hits[0].item == SEARCH_RECORDING, test, "one recording stays a recording");
}

static void test_scheduled_and_channels(void) {
  const char *test = "scheduled and channels";
  struct search_hit hits[HIT_ROOM];
  const int quiz = search("hard quiz", hits);
  expect(quiz == 1 && hits[0].group == SEARCH_GROUP_SCHEDULED && hits[0].index == 0, test,
    "a scheduled title");
  const int abc = search("abc", hits);
  expect(abc >= 2 && hits[0].item == SEARCH_CHANNEL && hits[1].item == SEARCH_CHANNEL, test,
    "channels by name in Live TV");
  expect(hits[0].group == SEARCH_GROUP_LIVE, test, "channels sit in Live TV");
}

static void test_caps(void) {
  const char *test = "caps";
  struct search_hit hits[HIT_ROOM];
  const int count = search("a", hits);
  int per_group[SEARCH_GROUPS] = {0};
  for (int i = 0; i < count; i++) per_group[hits[i].group]++;
  expect(per_group[SEARCH_GROUP_GUIDE] <= 6, test, "Guide holds six");
  expect(per_group[SEARCH_GROUP_LIVE] <= 4, test, "Live TV holds four");
  expect(per_group[SEARCH_GROUP_SETTINGS] <= 3, test, "Settings holds three");
  struct search_hit two[2];
  expect(search_everywhere("a", &sources, two, 2) == 2, test, "kept to the limit");
}

static void test_nothing(void) {
  const char *test = "nothing";
  struct search_hit hits[HIT_ROOM];
  expect(search("zzz", hits) == 0, test, "nothing matches");
  expect(search("", hits) == 0, test, "empty query finds nothing");
}

static int search(const char *query, struct search_hit *hits) {
  return search_everywhere(query, &sources, hits, HIT_ROOM);
}

static int find(const struct search_hit *hits, int count, enum search_item item, int index) {
  for (int i = 0; i < count; i++) {
    if (hits[i].item == item && hits[i].index == index) return i;
  }
  return -1;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

#include <stdio.h>
#include <string.h>
#include "watch_words.h"
#include "watch_words_guide.h"

#define NOW 1796805120
#define HOUR 3600

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void test_whole_words(void) {
  static const struct { const char *words, *text; int found; } checks[] = {
    {"Matildas", "Football: Matildas v Brazil", 1},
    {"matildas", "MATILDAS: The World at Our Feet", 1},
    {"Matildas", "Waltzing Matilda", 0},
    {"Matilda", "The Matildas", 0},
    {"Matildas", "The Matildas' final", 1},
    {"Matildas", "The Matildas\xe2\x80\x99 final", 1},
    {"art", "Smart Art", 1},
    {"art", "Smart Start", 0},
    {"art", "Art_house", 0},
    {"Hard Quiz", "The Hard Quiz Special", 1},
    {"Hard Quiz", "Hard Quizzes", 0},
    {"Hard Quiz", "Hard, Quiz", 0},
    {"10", "Top 10", 1},
    {"10", "100 Best", 0},
    {"M*A*S*H", "M*A*S*H", 1},
    {"M*A*S*H", "MASH", 0},
    {"Jeopardy!", "Jeopardy! Masters", 1},
    {"(R)", "News (R)", 1},
    {"teau", "A ch\xc3\xa2teau in France", 0},
    {"CH\xc3\x82TEAU", "A ch\xc3\xa2teau in France", 1},
    {"Sin\xc3\xa9" "ad", "with Sin\xc3\xa9" "ad Keenan", 1},
    {"Sin", "with Sin\xc3\xa9" "ad Keenan", 0},
    {"KLEVA", "KLEVA\xe2\x84\xa2 pans", 1},
    {"", "Anything", 0},
    {"news", "", 0},
  };
  for (size_t i = 0; i < sizeof checks / sizeof checks[0]; i++) {
    if (watch_words_match(checks[i].words, checks[i].text) == checks[i].found) continue;
    printf("FAIL match: %s in %s\n", checks[i].words, checks[i].text);
    failures++;
  }
}

static void test_broken_text(void) {
  expect(!watch_words_match("news", "\xc3"), "broken text: a cut letter at the end");
  expect(watch_words_match("news", "\x80\xff news"), "broken text: stray bytes before a match");
}

static void expect_pattern(const char *words, const char *wanted) {
  char pattern[WATCH_WORDS_PATTERN_SIZE];
  watch_words_pattern(words, pattern, sizeof pattern);
  if (!strcmp(pattern, wanted)) return;
  printf("FAIL pattern: %s gives %s\n", words, pattern);
  failures++;
}

static void test_patterns(void) {
  expect_pattern("Matildas", "\\bMatildas\\b");
  expect_pattern("Hard Quiz", "\\bHard Quiz\\b");
  expect_pattern("M*A*S*H", "\\bM\\*A\\*S\\*H\\b");
  expect_pattern("Jeopardy!", "\\bJeopardy!");
  expect_pattern("(R)", "\\(R\\)");
  char words[WATCH_WORDS_LIMIT + 1];
  memset(words, '*', WATCH_WORDS_LIMIT);
  words[0] = words[WATCH_WORDS_LIMIT - 1] = 'a';
  words[WATCH_WORDS_LIMIT] = 0;
  char pattern[WATCH_WORDS_PATTERN_SIZE];
  watch_words_pattern(words, pattern, sizeof pattern);
  expect(strlen(pattern) == 4 + 2 * WATCH_WORDS_LIMIT - 2 &&
    !strcmp(pattern + strlen(pattern) - 3, "a\\b"), "pattern: the longest words fit");
}

static void test_names(void) {
  char name[WATCH_WORDS_NAME_SIZE];
  watch_words_rule_name("Matildas", 1, name, sizeof name);
  expect(!strcmp(name, "Mentions \xe2\x80\x9cMatildas\xe2\x80\x9d"), "name: titles and descriptions");
  watch_words_rule_name("Matildas", 0, name, sizeof name);
  expect(!strcmp(name, "Title has \xe2\x80\x9cMatildas\xe2\x80\x9d"), "name: titles only");
  watch_words_tidy("  Hard   Quiz \t", name, sizeof name);
  expect(!strcmp(name, "Hard Quiz"), "tidy: one space between words, none at the ends");
  char cut[8];
  watch_words_tidy("Sin\xc3\xa9" "a\xc3\xa9", cut, sizeof cut);
  expect(!strcmp(cut, "Sin\xc3\xa9" "a"), "tidy: long text is cut between letters");
}

static void test_coming_up(void) {
  const struct watch_words_showing airing = {"News", NOW - HOUR, NOW + 1};
  const struct watch_words_showing aired = {"News", NOW - HOUR, NOW};
  const struct watch_words_showing last = {"News", NOW + 7 * 24 * HOUR - 1, NOW + 8 * 24 * HOUR};
  const struct watch_words_showing later = {"News", NOW + 7 * 24 * HOUR, NOW + 8 * 24 * HOUR};
  expect(watch_words_coming_up(&airing, NOW), "coming up: a programme on now");
  expect(!watch_words_coming_up(&aired, NOW), "coming up: not a finished programme");
  expect(watch_words_coming_up(&last, NOW), "coming up: the last minute of the 7 days");
  expect(!watch_words_coming_up(&later, NOW), "coming up: not after 7 days");
}

static void test_simulcasts(void) {
  const struct watch_words_showing sd = {"Hard Quiz", NOW, NOW + HOUR};
  const struct watch_words_showing hd = {"Hard Quiz", NOW + 60, NOW + HOUR};
  const struct watch_words_showing repeat = {"Hard Quiz", NOW + HOUR, NOW + 2 * HOUR};
  const struct watch_words_showing other = {"The Block", NOW, NOW + HOUR};
  expect(watch_words_same_showing(&sd, &hd), "simulcast: SD and HD count once");
  expect(!watch_words_same_showing(&sd, &repeat), "simulcast: a later showing counts");
  expect(!watch_words_same_showing(&sd, &other), "simulcast: another show counts");
}

static int records_all_but_radio(const void *context, const char *channel_uuid) {
  (void)context;
  return strcmp(channel_uuid, "radio") != 0;
}

static const struct watch_words_channels four_channels = {NULL, records_all_but_radio, 4};

static void add_event(cJSON *grid, const char *title, const char *channel, int64_t start) {
  cJSON *event = cJSON_CreateObject();
  cJSON_AddStringToObject(event, "title", title);
  cJSON_AddStringToObject(event, "channelUuid", channel);
  cJSON_AddNumberToObject(event, "start", (double)start);
  cJSON_AddNumberToObject(event, "stop", (double)(start + HOUR));
  cJSON_AddItemToArray(cJSON_GetObjectItem(grid, "entries"), event);
}

static cJSON *event_grid(const char *title, int count) {
  cJSON *grid = cJSON_CreateObject();
  cJSON_AddArrayToObject(grid, "entries");
  for (int i = 0; i < count; i++) add_event(grid, title, "one", NOW + (int64_t)i * HOUR);
  return grid;
}

static enum watch_words_verdict verdict_of(cJSON *grid, int descriptions) {
  struct watch_words_matches found;
  const int failed = watch_words_find("news", grid, &four_channels, &found);
  const enum watch_words_verdict verdict = failed ? WATCH_WORDS_UNKNOWN
    : watch_words_judge(&found, descriptions);
  watch_words_matches_free(&found);
  cJSON_Delete(grid);
  return verdict;
}

static void test_limit(void) {
  const int limit = WATCH_WORDS_MATCH_LIMIT;
  expect(limit == 100 && !watch_words_over_limit(limit) && watch_words_over_limit(limit + 1),
    "limit: 100 is allowed and 101 is not");
  expect(verdict_of(event_grid("News", 0), 0) == WATCH_WORDS_ALLOWED, "limit: no matches yet");
  expect(verdict_of(event_grid("News", limit), 0) == WATCH_WORDS_ALLOWED, "limit: 100 titles");
  expect(verdict_of(event_grid("News", limit + 1), 0) == WATCH_WORDS_OVER_LIMIT,
    "limit: 101 titles");
  expect(verdict_of(event_grid("Weather", limit + 1), 0) == WATCH_WORDS_ALLOWED,
    "limit: titles stay allowed when descriptions pass the limit");
  expect(verdict_of(event_grid("Weather", limit + 1), 1) == WATCH_WORDS_OVER_LIMIT,
    "limit: 101 descriptions");
}

static void test_limit_counts_recordings(void) {
  cJSON *grid = cJSON_CreateObject();
  cJSON_AddArrayToObject(grid, "entries");
  for (int i = 0; i < WATCH_WORDS_MATCH_LIMIT; i++) {
    add_event(grid, "News", "sd", NOW + (int64_t)i * HOUR);
    add_event(grid, "News", "hd", NOW + (int64_t)i * HOUR + 60);
    add_event(grid, "News", "radio", NOW + (int64_t)i * HOUR + 600);
  }
  expect(verdict_of(grid, 0) == WATCH_WORDS_ALLOWED, "limit: radio and simulcasts do not count");
}

static void test_unknown_counts(void) {
  expect(verdict_of(NULL, 0) == WATCH_WORDS_UNKNOWN, "unknown: the recorder does not answer");
  cJSON *cut = event_grid("News", 3);
  cJSON_AddNumberToObject(cut, "totalCount", 9000);
  expect(verdict_of(cut, 0) == WATCH_WORDS_OVER_LIMIT, "unknown: a cut list is over the limit");
  cJSON *guide = event_grid("News", 0);
  expect(!watch_words_guide_known(NULL, &four_channels), "guide: no answer");
  expect(!watch_words_guide_known(guide, &four_channels), "guide: empty");
  add_event(guide, "News", "one", NOW);
  add_event(guide, "Weather", "one", NOW + HOUR);
  add_event(guide, "Music", "radio", NOW);
  expect(!watch_words_guide_known(guide, &four_channels), "guide: one channel of four is loading");
  add_event(guide, "News", "two", NOW);
  expect(watch_words_guide_known(guide, &four_channels), "guide: half the channels are enough");
  const struct watch_words_channels none = {NULL, records_all_but_radio, 0};
  cJSON *empty = event_grid("News", 0);
  expect(!watch_words_guide_known(empty, &none), "guide: no channels yet");
  cJSON_Delete(empty);
  cJSON_Delete(guide);
}

static void test_paths(void) {
  char path[WATCH_WORDS_PATH_SIZE];
  watch_words_scope_path("Hard Quiz", 0, NOW, path, sizeof path);
  expect(strstr(path, "&fulltext=0&title=%5CbHard%20Quiz%5Cb&filter=") != NULL,
    "path: titles only");
  char words[WATCH_WORDS_LIMIT + 1];
  memset(words, '*', WATCH_WORDS_LIMIT);
  words[WATCH_WORDS_LIMIT] = 0;
  watch_words_scope_path(words, 1, NOW, path, sizeof path);
  expect(strstr(path, "&fulltext=1&") && !strcmp(path + strlen(path) - 6, "%7D%5D"),
    "path: the longest words fit");
}

int main(void) {
  test_whole_words();
  test_broken_text();
  test_patterns();
  test_names();
  test_coming_up();
  test_simulcasts();
  test_limit();
  test_limit_counts_recordings();
  test_unknown_counts();
  test_paths();
  if (failures) printf("watch_words_test: %d failed\n", failures);
  else printf("watch_words_test: all passed\n");
  return failures != 0;
}

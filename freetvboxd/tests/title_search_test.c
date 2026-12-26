#include <stdio.h>
#include <string.h>
#include "title_search.h"

static int failures;

static void test_scores(void);
static void test_prefixes_as_you_type(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_scores();
  test_prefixes_as_you_type();
  if (failures) {
    printf("title_search_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("title_search_test: all passed\n");
  return 0;
}

static void test_scores(void) {
  const char *test = "scores";
  expect(title_search_score("master", "MasterChef Australia") == TITLE_SEARCH_STARTS, test,
    "title start");
  expect(title_search_score("MASTERCHEF", "MasterChef Australia") == TITLE_SEARCH_STARTS, test,
    "any case");
  expect(title_search_score("chase", "The Chase Australia") == TITLE_SEARCH_PHRASE, test,
    "a later word");
  expect(title_search_score("chase aus", "The Chase Australia") == TITLE_SEARCH_PHRASE, test,
    "a phrase inside");
  expect(title_search_score("aus chase", "The Chase Australia") == TITLE_SEARCH_WORDS, test,
    "words in any order");
  expect(title_search_score("designs revisited", "Grand Designs: Revisited") ==
    TITLE_SEARCH_PHRASE, test, "punctuation ignored");
  expect(title_search_score("grand designs:", "Grand Designs: Revisited") ==
    TITLE_SEARCH_STARTS, test, "typed punctuation ignored");
  expect(title_search_score("hase", "The Chase Australia") == 0, test,
    "no match inside a word");
  expect(title_search_score("chase news", "The Chase Australia") == 0, test,
    "every word must match");
  expect(title_search_score("", "Bluey") == 0, test, "empty query");
  expect(title_search_score("  ", "Bluey") == 0, test, "spaces only");
  expect(title_search_score("bluey", "") == 0, test, "empty title");
  expect(title_search_score("dont", "Don't Tell the Bride") == TITLE_SEARCH_STARTS, test,
    "apostrophes dropped");
}

static void test_prefixes_as_you_type(void) {
  const char *test = "as you type";
  const char *typed[] = {"b", "bl", "blu", "blue", "bluey"};
  for (size_t i = 0; i < sizeof typed / sizeof *typed; i++) {
    expect(title_search_score(typed[i], "Bluey") == TITLE_SEARCH_STARTS, test, typed[i]);
  }
  expect(title_search_score("the", "The Chase Australia") == TITLE_SEARCH_STARTS, test,
    "the matches titles that start with The");
  expect(title_search_score("the", "MasterChef Australia") == 0, test,
    "the does not match every title");
  expect(title_search_score("4", "Four Corners") == 0, test, "digits stay digits");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

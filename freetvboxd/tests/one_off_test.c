#include <stdio.h>
#include "guide_one_off.h"

#define DAY (24 * 3600)
#define MOVIE 16
#define SHOW 48

static cJSON *listing;
static int failures;

static void add(const char *channel, const char *title, int day, int minutes, int genre,
  const char *code, const char *link) {
  cJSON *event = cJSON_CreateObject();
  cJSON_AddStringToObject(event, "channelUuid", channel);
  cJSON_AddStringToObject(event, "title", title);
  cJSON_AddNumberToObject(event, "start", 1000000 + day * DAY);
  cJSON_AddNumberToObject(event, "stop", 1000000 + day * DAY + minutes * 60);
  cJSON_AddItemToObject(event, "genre", cJSON_CreateIntArray(&genre, 1));
  if (code) cJSON_AddStringToObject(event, "episodeUri", code);
  if (link) cJSON_AddStringToObject(event, "serieslinkUri", link);
  cJSON_AddItemToArray(listing, event);
}

static int one_off(const char *title) {
  struct guide_airing *airings = NULL;
  const int count = guide_airings_read(listing, &airings);
  int found = -1;
  for (int i = 0; i < count && found < 0; i++) {
    const cJSON *event = cJSON_GetArrayItem(listing, i);
    if (strcmp(guide_airing_text(event, "title"), title)) continue;
    found = guide_is_one_off(airings, count, i);
  }
  free(airings);
  return found;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "failed: %s\n", what);
  failures++;
}

static void fill(void) {
  listing = cJSON_CreateArray();
  add("abc", "The Evening News", 0, 60, 32, "crid://news1", "crid://news");
  add("abc", "The Royal Gala 2026", 0, 135, SHOW, "crid://gala", NULL);
  add("abc", "The Royal Gala 2026", 1, 135, SHOW, "crid://gala", NULL);
  add("abc", "Short Stories", 0, 30, 0, "crid://short1", NULL);
  add("abc", "Short Stories", 1, 30, 0, "crid://short2", NULL);
  add("ten", "Harbour Patrol", 0, 60, SHOW, "crid://patrol1", "crid://patrol");
  add("ten", "Movie: The Long Film", 0, 150, MOVIE, "crid://film", NULL);
  add("ten", "Movie: The Long Film", 3, 150, MOVIE, "crid://film-again", NULL);
  add("nine", "Quiet Winter (2012)", 0, 120, MOVIE, "crid://winter", "crid://films");
  add("nine", "Nine Lives", 0, 45, MOVIE, "crid://lives", "crid://lives");
  add("bravo", "Kitchen Contest", 0, 60, 0, "crid://same", NULL);
  add("bravo", "Kitchen Contest", 1, 60, 0, "crid://same", NULL);
  add("bravo", "Reunion Special", 0, 60, 0, "crid://reunion", NULL);
}

int main(void) {
  fill();
  expect(one_off("The Royal Gala 2026") == 1, "a special with a repeat is a one-off");
  expect(one_off("Movie: The Long Film") == 1, "a film is a one-off, also with two codes");
  expect(one_off("Quiet Winter (2012)") == 1, "a film with a year and a link is a one-off");
  expect(!one_off("The Evening News"), "a show with a series link is a series");
  expect(!one_off("Nine Lives"), "a drama with a series link is a series");
  expect(!one_off("Short Stories"), "two episodes without a link are a series");
  expect(!one_off("Kitchen Contest"), "a channel that marks no series keeps the button");
  expect(!one_off("Reunion Special"), "also for one airing, because it may be a series");
  cJSON_Delete(listing);
  printf("one_off_test: %s\n", failures ? "failed" : "ok");
  return failures != 0;
}

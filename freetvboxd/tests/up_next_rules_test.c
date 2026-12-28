#include <stdio.h>
#include <string.h>
#include "ui_up_next_rules.h"

#define DAY 86400
#define SHOW_LENGTH 3600
#define SHOW_SIZE 2000000000

static int failures;
static struct ui_recording shelf[12];
static int shelf_count;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static struct ui_recording *add(const char *title, const char *subtitle, const char *numbers,
  int day) {
  struct ui_recording *made = &shelf[shelf_count];
  memset(made, 0, sizeof *made);
  snprintf(made->title, sizeof made->title, "%s", title);
  snprintf(made->subtitle, sizeof made->subtitle, "%s", subtitle);
  snprintf(made->uuid, sizeof made->uuid, "uuid%02d", shelf_count);
  ui_episode_numbers(numbers, &made->season, &made->episode);
  made->start_time = (int64_t)day * DAY;
  made->duration_seconds = SHOW_LENGTH;
  made->size_bytes = SHOW_SIZE;
  shelf_count++;
  return made;
}

static int pick(int current) {
  return ui_up_next_pick(shelf, shelf_count, current, 0);
}

static void check_episode_numbers(void) {
  int season;
  int episode;
  ui_episode_numbers("Season 3.Episode 4", &season, &episode);
  expect(season == 3 && episode == 4, "numbers: TVHeadend Season.Episode text");
  ui_episode_numbers("Season 2.Episode 5/10", &season, &episode);
  expect(season == 2 && episode == 5, "numbers: an episode total is ignored");
  ui_episode_numbers("Episode 8 of Season 23", &season, &episode);
  expect(season == 23 && episode == 8, "numbers: episode before season");
  ui_episode_numbers("S02E11", &season, &episode);
  expect(season == 2 && episode == 11, "numbers: S00E00 code");
  ui_episode_numbers("Episode 11", &season, &episode);
  expect(season == 0 && episode == 11, "numbers: an episode with no season");
  ui_episode_numbers("Rnd 12: Carlton v Essendon", &season, &episode);
  expect(season == 0 && episode == 0, "numbers: other numbers are not episodes");
  ui_episode_numbers("", &season, &episode);
  expect(season == 0 && episode == 0, "numbers: empty text");
  ui_episode_numbers("Grand Designs Revisited", &season, &episode);
  expect(season == 0 && episode == 0, "numbers: words containing s and e are not codes");
}

static void check_numbered_order(void) {
  shelf_count = 0;
  add("The Traitors", "", "Season 3.Episode 3", 10);
  add("The Traitors", "", "Season 3.Episode 1", 12);
  add("The Traitors", "", "Season 3.Episode 2", 11);
  add("The Traitors", "", "Season 2.Episode 9", 1);
  add("The Traitors", "", "Season 3.Episode 4", 9);
  expect(pick(1) == 2, "numbered: episode 2 follows episode 1 whatever the air date");
  expect(pick(2) == 0, "numbered: episode 3 follows episode 2");
  expect(pick(0) == 4, "numbered: episode 4 follows episode 3 though it aired first");
  expect(pick(4) == -1, "numbered: the last episode has no next");
  expect(pick(3) == 1, "numbered: a new season starts at its first episode");
}

static void check_air_date_order(void) {
  shelf_count = 0;
  add("Hard Quiz", "Episode 11", "Episode 11", 2);
  add("Hard Quiz", "Episode 10", "Episode 10", 1);
  add("Hard Quiz", "Big Brains special", "", 3);
  expect(pick(1) == 0, "air date: the next airing follows when numbers are missing");
  expect(pick(0) == 2, "air date: the special that aired after follows");
  expect(pick(2) == -1, "air date: the newest has no next");
  shelf_count = 0;
  add("Gogglebox Australia", "", "Season 23.Episode 5", 1);
  add("Gogglebox Australia", "", "", 3);
  add("Gogglebox Australia", "", "Season 23.Episode 6", 2);
  expect(pick(0) == 2, "mixed: one unnumbered episode puts the series in air date order");
  expect(pick(2) == 1, "mixed: the unnumbered episode follows by air date");
}

static void check_skips(void) {
  shelf_count = 0;
  add("Bluey", "", "Season 3.Episode 1", 1);
  add("Bluey", "", "Season 3.Episode 2", 2)->watched = 1;
  add("Bluey", "", "Season 3.Episode 3", 3)->recording_now = 1;
  add("Bluey", "", "Season 3.Episode 4", 4)->duration_seconds = 0;
  add("Bluey", "", "Season 3.Episode 5", 5)->size_bytes = 0;
  add("Bluey", "", "Season 3.Episode 6", 6);
  add("Bluey", "", "Season 3.Episode 1", 7);
  add("Muriel's Wedding", "", "", 8);
  add("bluey", "", "Season 3.Episode 7", 9);
  expect(pick(0) == 5, "skip: watched, still recording, empty and zero-size episodes");
  expect(pick(5) == 8, "skip: the series matches the title in any case");
  expect(pick(6) == 5, "skip: a repeat of the same episode is never next");
  expect(pick(7) == -1, "one-off: a film with no other recordings has no next");
  expect(pick(-1) == -1 && pick(shelf_count) == -1, "pick: a current row outside the list");
  shelf_count = 0;
  add("Rage", "Saturday night", "", 1);
  add("Rage", "Saturday night", "", 2);
  add("Rage", "Sunday morning", "", 3);
  expect(pick(0) == 2, "skip: a repeat with the same subtitle is never next");
}

static void check_earlier_episodes(void) {
  shelf_count = 0;
  add("Utopia", "", "Season 1.Episode 1", 1);
  add("Utopia", "", "Season 1.Episode 2", 2)->watched = 1;
  add("Utopia", "", "Season 1.Episode 3", 3)->watched = 1;
  expect(pick(1) == -1, "earlier: an earlier unwatched episode is not offered");
  shelf[2].watched = 0;
  shelf[2].position_seconds = 600;
  expect(pick(1) == 2, "resume: a part-watched episode is still next");
}

static void check_end_and_countdown(void) {
  expect(!ui_up_next_at_end(1000, 3480), "end: mid-programme is not the end");
  expect(ui_up_next_at_end(3477, 3480), "end: three seconds from the end");
  expect(ui_up_next_at_end(3490, 3480), "end: a position past the length");
  expect(!ui_up_next_at_end(58, 59), "end: a clip under a minute never offers");
  expect(ui_up_next_ended_near(3470, 3480), "ended: ten seconds before the length is the end");
  expect(!ui_up_next_ended_near(3000, 3480), "ended: a stop in the middle is not the end");
  expect(!ui_up_next_ended_near(58, 59), "ended: a clip under a minute never offers");
  expect(!ui_up_next_at_end(0, 0), "end: an unknown length never offers");
  expect(!ui_up_next_rearmed(3470, 3480), "rearm: a small rewind near the end keeps it quiet");
  expect(ui_up_next_rearmed(3400, 3480), "rearm: rewinding well back offers it again");
  expect(ui_up_next_counts_down(1, 0, 0), "countdown: on by default");
  expect(!ui_up_next_counts_down(0, 0, 0), "countdown: the setting off waits for OK");
  expect(!ui_up_next_counts_down(1, 1, 0), "countdown: a locked episode waits for OK");
  expect(ui_up_next_counts_down(1, 0, UP_NEXT_CHAIN_LIMIT - 1),
    "countdown: still counts below the run limit");
  expect(!ui_up_next_counts_down(1, 0, UP_NEXT_CHAIN_LIMIT),
    "countdown: waits for OK after the run limit with no key pressed");
}

static void check_play_all_order(void) {
  shelf_count = 0;
  add("Gogglebox", "", "Season 1.Episode 3", 30)->watched = 1;
  add("Gogglebox", "", "Season 1.Episode 2", 20);
  add("Gogglebox", "", "Season 1.Episode 1", 10)->watched = 1;
  add("Gogglebox", "", "Season 1.Episode 4", 40);
  add("Vera", "", "Season 1.Episode 1", 1);
  add("Gogglebox", "", "Season 1.Episode 0", 5)->recording_now = 1;
  expect(ui_up_next_first(shelf, shelf_count, 0, 0) == 1, "play all: the oldest unwatched is first");
  expect(ui_up_next_first(shelf, shelf_count, 0, 1) == 2, "play all: or the oldest of all");
  expect(ui_up_next_pick(shelf, shelf_count, 1, 0) == 3, "play all: then the next unwatched");
  expect(ui_up_next_pick(shelf, shelf_count, 1, 1) == 0, "play all: or simply the next");
  expect(ui_up_next_pick(shelf, shelf_count, 3, 1) == -1, "play all: ends at the newest");
  expect(ui_up_next_first(shelf, shelf_count, 9, 0) == -1, "play all: nothing from nowhere");
}

int main(void) {
  check_episode_numbers();
  check_numbered_order();
  check_air_date_order();
  check_skips();
  check_earlier_episodes();
  check_end_and_countdown();
  check_play_all_order();
  if (failures) return 1;
  printf("up_next_rules_test passed\n");
  return 0;
}

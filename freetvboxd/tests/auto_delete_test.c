#include <stdio.h>
#include <string.h>
#include "auto_delete.h"

#define GB 1000000000LL
#define RATE (2 * GB)
#define DAY 86400
#define NOW 1765000000
#define BELOW_START (AUTO_DELETE_START_HOURS * RATE - GB)

static int failures;
static struct ui_recording recordings[8];
static int recording_count;
static struct ui_recording deleted[8];
static int deleted_count;
static char chosen[8][UI_TEXT];

static void test_eligible(void);
static void test_plenty_of_space(void);
static void test_oldest_watched_first(void);
static void test_stops_at_shortfall(void);
static void test_waits_for_space(void);
static void test_next_round_after_space_frees(void);
static void test_stalls_when_nothing_frees(void);
static void test_small_one_during_recordings(void);
static void test_nothing_frees_during_recordings(void);
static void test_unknown_disk(void);
static void test_switched_off(void);
static void test_nothing_eligible(void);
static void test_room(void);
static void test_waits_for_clock(void);
static void test_expired(void);
static void test_deleted_goes_first(void);
static void test_deleted_until_stop(void);
static void test_deleted_that_stay(void);
static void test_deleted_with_make_room_off(void);
static void test_refused_deleted(void);
static void add_deleted(const char *uuid, int deleted_days_ago, int64_t bytes);
static struct auto_delete_inputs inputs_with_free(int64_t free_bytes);
static void add(const char *uuid, int age_days, int64_t bytes, int watched);
static void reset(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_eligible();
  test_plenty_of_space();
  test_oldest_watched_first();
  test_stops_at_shortfall();
  test_waits_for_space();
  test_next_round_after_space_frees();
  test_stalls_when_nothing_frees();
  test_small_one_during_recordings();
  test_nothing_frees_during_recordings();
  test_unknown_disk();
  test_switched_off();
  test_nothing_eligible();
  test_room();
  test_waits_for_clock();
  test_expired();
  test_deleted_goes_first();
  test_deleted_until_stop();
  test_deleted_that_stay();
  test_deleted_with_make_room_off();
  test_refused_deleted();
  if (failures) {
    fprintf(stderr, "auto_delete_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("auto_delete_test: ok\n");
  return 0;
}

static void test_eligible(void) {
  const char *test = "eligible";
  reset();
  add("watched", 9, 4 * GB, 1);
  expect(auto_delete_eligible(&recordings[0], "", NOW), test, "a watched recording");
  expect(!auto_delete_eligible(&recordings[0], "watched", NOW), test, "not while it plays");
  recordings[0].protected = 1;
  expect(!auto_delete_eligible(&recordings[0], "", NOW), test, "not when protected");
  recordings[0].protected = 0;
  recordings[0].recording_now = 1;
  expect(!auto_delete_eligible(&recordings[0], "", NOW), test, "not while it records");
  recordings[0].recording_now = 0;
  recordings[0].position_seconds = 600;
  expect(!auto_delete_eligible(&recordings[0], "", NOW), test, "not when partly watched again");
  recordings[0].position_seconds = 0;
  recordings[0].watched_at = NOW - AUTO_DELETE_REWATCH_SECONDS + 3600;
  expect(!auto_delete_eligible(&recordings[0], "", NOW), test, "not inside the rewatch days");
  recordings[0].watched_at = 0;
  expect(!auto_delete_eligible(&recordings[0], "", NOW), test, "not before it has a watched date");
  recordings[0].watched_at = NOW - AUTO_DELETE_REWATCH_SECONDS;
  recordings[0].watched = 0;
  expect(!auto_delete_eligible(&recordings[0], "", NOW), test, "not when unwatched");
}

static void test_plenty_of_space(void) {
  const char *test = "plenty";
  reset();
  add("old", 30, 4 * GB, 1);
  struct auto_delete_state state = {0};
  const struct auto_delete_inputs inputs = inputs_with_free(AUTO_DELETE_START_HOURS * RATE);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "nothing at the threshold");
}

static void test_oldest_watched_first(void) {
  const char *test = "oldest";
  reset();
  add("newer", 2, 10 * GB, 1);
  add("unwatched", 40, 10 * GB, 0);
  add("oldest", 30, 10 * GB, 1);
  add("protected", 50, 10 * GB, 1);
  recordings[3].protected = 1;
  struct auto_delete_state state = {0};
  const struct auto_delete_inputs inputs =
    inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "one recording covers it");
  expect(!strcmp(chosen[0], "oldest"), test, "the oldest watched one goes first");
}

static void test_stops_at_shortfall(void) {
  const char *test = "shortfall";
  reset();
  add("a", 10, 5 * GB, 1);
  add("b", 20, 5 * GB, 1);
  add("c", 30, 5 * GB, 1);
  struct auto_delete_state state = {0};
  const struct auto_delete_inputs inputs =
    inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 2, test, "two cover the 9 GB shortfall");
  expect(!strcmp(chosen[0], "c") && !strcmp(chosen[1], "b"), test, "oldest two");
  expect(auto_delete_plan(&state, &inputs, chosen, 1) == 0, test,
    "no second pick while the first frees");
}

static void test_waits_for_space(void) {
  const char *test = "waits";
  reset();
  add("a", 10, 10 * GB, 1);
  add("b", 20, 10 * GB, 1);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "first pick");
  recording_count = 1;
  inputs.recording_count = 1;
  inputs.now += 30;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test,
    "no second pick while the disk frees the first");
  inputs.free_bytes += 1 * GB;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test,
    "still waiting while free space stays below the expected amount");
}

static void test_next_round_after_space_frees(void) {
  const char *test = "next round";
  reset();
  add("a", 10, 30 * GB, 1);
  add("b", 20, 30 * GB, 1);
  struct auto_delete_state state = {0};
  const int64_t before = AUTO_DELETE_START_HOURS * RATE - 20 * GB;
  struct auto_delete_inputs inputs = inputs_with_free(before);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "first pick");
  expect(!strcmp(chosen[0], "b"), test, "the oldest first");
  recording_count = 1;
  inputs.recording_count = 1;
  inputs.now += AUTO_DELETE_WAIT_SECONDS;
  inputs.free_bytes = before + 16 * GB;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "picks again once space came");
  expect(!strcmp(chosen[0], "a"), test, "the next oldest");
  expect(!state.stalled, test, "not stalled");
}

static void test_stalls_when_nothing_frees(void) {
  const char *test = "stall";
  reset();
  add("a", 10, 10 * GB, 1);
  add("b", 20, 10 * GB, 1);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "first pick");
  recording_count = 1;
  inputs.recording_count = 1;
  inputs.now += AUTO_DELETE_WAIT_SECONDS;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test,
    "no second pick when the first freed nothing");
  expect(state.stalled, test, "stalled");
  inputs.now += AUTO_DELETE_WAIT_SECONDS;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "stays stalled");
  inputs.free_bytes += GB / 2;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test,
    "resumes once free space grows again");
}

static void test_small_one_during_recordings(void) {
  const char *test = "small one during recordings";
  reset();
  add("recording a", 0, 0, 0);
  add("recording b", 0, 0, 0);
  recordings[0].recording_now = 1;
  recordings[1].recording_now = 1;
  add_deleted("small", 9, GB / 20);
  add_deleted("large", 3, 10 * GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "small"), test,
    "the small one goes first");
  deleted[0] = deleted[1];
  inputs.deleted_count = 1;
  inputs.now += AUTO_DELETE_WAIT_SECONDS;
  inputs.free_bytes += GB / 20 - 2 * RATE * AUTO_DELETE_WAIT_SECONDS / 3600;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "large"), test,
    "the space that two recordings used in the wait does not stop the next one");
}

static void test_nothing_frees_during_recordings(void) {
  const char *test = "nothing frees during recordings";
  reset();
  add("recording", 0, 0, 0);
  recordings[0].recording_now = 1;
  add_deleted("a", 9, 10 * GB);
  add_deleted("b", 3, 10 * GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "first pick");
  inputs.now += AUTO_DELETE_WAIT_SECONDS;
  inputs.free_bytes -= RATE * AUTO_DELETE_WAIT_SECONDS / 3600;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0 && state.stalled, test,
    "a large one that freed nothing still stops the next one");
}

static void test_unknown_disk(void) {
  const char *test = "unknown disk";
  reset();
  add("a", 10, 3 * GB, 1);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(0);
  inputs.total_bytes = 0;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "no total size");
  inputs = inputs_with_free(-1);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "no free size");
  inputs = inputs_with_free(0);
  inputs.bytes_per_hour = 0;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "no recording rate");
  inputs = inputs_with_free(0);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "a full, known disk");
}

static void test_switched_off(void) {
  const char *test = "off";
  reset();
  add("a", 10, 3 * GB, 1);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(0);
  inputs.make_room = 0;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "nothing when off");
}

static void test_nothing_eligible(void) {
  const char *test = "none eligible";
  reset();
  add("a", 10, 3 * GB, 0);
  add("rewatch", 2, 3 * GB, 1);
  recordings[1].watched_at = NOW - DAY;
  struct auto_delete_state state = {0};
  const struct auto_delete_inputs inputs = inputs_with_free(0);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "unwatched stays");
  expect(state.waiting_until == 0, test, "no wait starts");
}

static void test_room(void) {
  const char *test = "room";
  reset();
  add("a", 10, 3 * GB, 1);
  add("b", 10, 5 * GB, 0);
  add("recent", 1, 7 * GB, 1);
  recordings[2].watched_at = NOW - DAY;
  struct auto_delete_inputs inputs = inputs_with_free(10 * GB);
  expect(auto_delete_room_bytes(&inputs) == 13 * GB, test, "free plus watched, not the ones inside the rewatch days");
  inputs.make_room = 0;
  expect(auto_delete_room_bytes(&inputs) == 10 * GB, test, "free only when off");
  inputs.total_bytes = 0;
  expect(auto_delete_room_bytes(&inputs) < 0, test, "unknown disk");
}

static void test_waits_for_clock(void) {
  const char *test = "clock";
  reset();
  add("a", 10, 3 * GB, 1);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(0);
  inputs.clock_set = 0;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "no space plan before sync");
  expect(auto_delete_expired(&inputs, chosen, 8) == 0, test, "no expiry before sync");
  expect(auto_delete_room_bytes(&inputs) == 0, test, "nothing counts as freeable before sync");
}

static void test_expired(void) {
  const char *test = "expired";
  reset();
  add("old", 30, 3 * GB, 1);
  add("recent", 2, 3 * GB, 1);
  recordings[1].watched_at = NOW - DAY;
  add("protected", 40, 3 * GB, 1);
  recordings[2].protected = 1;
  add("unwatched", 50, 3 * GB, 0);
  const struct auto_delete_inputs inputs = inputs_with_free(900 * GB);
  expect(auto_delete_expired(&inputs, chosen, 8) == 1, test, "only one is past 7 days");
  expect(!strcmp(chosen[0], "old"), test, "whatever the free space");
  expect(auto_delete_expired(&inputs, chosen, 0) == 0, test, "limit kept");
}

static void test_deleted_goes_first(void) {
  const char *test = "deleted first";
  reset();
  add("watched", 90, 10 * GB, 1);
  add_deleted("newer", 1, 10 * GB);
  add_deleted("oldest", 9, GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(BELOW_START);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test, "one entry at a time");
  expect(!strcmp(chosen[0], "oldest"), test, "the one deleted longest ago");
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "waits for its space");
  inputs.free_bytes += GB;
  inputs.now += 15;
  inputs.deleted_count = 1;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "newer"), test,
    "then the next deleted one");
  inputs.now += 15;
  inputs.free_bytes = BELOW_START;
  inputs.deleted_count = 0;
  state = (struct auto_delete_state){0};
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "watched"), test,
    "watched recordings only when Deleted has none");
}

static void test_deleted_until_stop(void) {
  const char *test = "deleted until stop";
  reset();
  add("watched", 90, 10 * GB, 1);
  add_deleted("a", 3, 2 * GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(BELOW_START);
  auto_delete_plan(&state, &inputs, chosen, 8);
  inputs.free_bytes += 2 * GB;
  inputs.now += 15;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1, test,
    "goes on between the start and stop levels");
  inputs.free_bytes = AUTO_DELETE_STOP_HOURS * RATE;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "and ends at the stop level");
  inputs.free_bytes = AUTO_DELETE_START_HOURS * RATE;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "until space runs low again");
}

static void test_deleted_that_stay(void) {
  const char *test = "deleted that stay";
  reset();
  add_deleted("protected", 9, GB);
  deleted[0].protected = 1;
  add_deleted("playing", 8, GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(0);
  inputs.playing_uuid = "playing";
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 0, test, "a protected or playing one");
  expect(auto_delete_room_bytes(&inputs) == 0, test, "and neither counts as room");
  inputs.playing_uuid = "";
  expect(auto_delete_room_bytes(&inputs) == GB, test, "the other counts once it stops playing");
}

static void test_deleted_with_make_room_off(void) {
  const char *test = "make room off";
  reset();
  add("watched", 90, 10 * GB, 1);
  add_deleted("a", 3, 2 * GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(0);
  inputs.make_room = 0;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "a"), test,
    "a deleted recording still gives its space back");
  expect(auto_delete_room_bytes(&inputs) == 2 * GB, test, "and counts as room");
}

static void test_refused_deleted(void) {
  const char *test = "refused";
  reset();
  add_deleted("open", 9, GB);
  add_deleted("closed", 3, GB);
  struct auto_delete_state state = {0};
  struct auto_delete_inputs inputs = inputs_with_free(0);
  auto_delete_plan(&state, &inputs, chosen, 8);
  auto_delete_refused(&state, NOW);
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "closed"), test,
    "the next one goes at once");
  expect(!state.stalled, test, "a refusal is not a stall");
  auto_delete_refused(&state, NOW);
  inputs.now += AUTO_DELETE_REFUSED_SECONDS;
  expect(auto_delete_plan(&state, &inputs, chosen, 8) == 1 && !strcmp(chosen[0], "open"), test,
    "and the refused one is tried again later");
}

static void add_deleted(const char *uuid, int deleted_days_ago, int64_t bytes) {
  struct ui_recording *recording = &deleted[deleted_count++];
  memset(recording, 0, sizeof *recording);
  snprintf(recording->uuid, sizeof recording->uuid, "%s", uuid);
  recording->deleted_at = NOW - (int64_t)deleted_days_ago * DAY;
  recording->size_bytes = bytes;
}

static struct auto_delete_inputs inputs_with_free(int64_t free_bytes) {
  const struct auto_delete_inputs inputs = {
    recordings, recording_count, deleted, deleted_count, "", 1, 1, free_bytes, 1000 * GB, RATE, NOW,
  };
  return inputs;
}

static void add(const char *uuid, int age_days, int64_t bytes, int watched) {
  struct ui_recording *recording = &recordings[recording_count++];
  memset(recording, 0, sizeof *recording);
  snprintf(recording->uuid, sizeof recording->uuid, "%s", uuid);
  recording->start_time = NOW - (int64_t)age_days * DAY;
  recording->size_bytes = bytes;
  recording->watched = watched;
  recording->watched_at = watched ? NOW - AUTO_DELETE_REWATCH_SECONDS : 0;
}

static void reset(void) {
  recording_count = 0;
  deleted_count = 0;
  memset(recordings, 0, sizeof recordings);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "auto_delete_test %s: %s\n", test, what);
  failures++;
}

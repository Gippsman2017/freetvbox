#include <stdio.h>
#include <string.h>
#include "pending_follow.h"

#define NOW 1800000000

static int failures;

static void test_new_recording_of_the_channel_is_followed(void);
static void test_named_recording_waits_for_its_start(void);
static void test_other_use_ends_the_wait(void);
static void test_standby_ends_the_wait(void);
static void test_the_wait_ends_by_itself(void);
static struct ui_recording recording(const char *uuid, const char *channel, int runs);
static void expect(int condition, const char *what);

int main(void) {
  test_new_recording_of_the_channel_is_followed();
  test_named_recording_waits_for_its_start();
  test_other_use_ends_the_wait();
  test_standby_ends_the_wait();
  test_the_wait_ends_by_itself();
  if (!failures) printf("pending_follow_test: ok\n");
  return failures != 0;
}

static void test_new_recording_of_the_channel_is_followed(void) {
  struct pending_follow follow;
  pending_follow_channel(&follow, "c1", NOW, NOW + 180);
  expect(pending_follow_step(&follow, 0, NOW) == PENDING_FOLLOW_LOOK, "the list is read at once");
  expect(pending_follow_step(&follow, 0, NOW + 1) == PENDING_FOLLOW_WAIT, "not again in 1 second");
  expect(pending_follow_step(&follow, 0, NOW + 3) == PENDING_FOLLOW_LOOK, "but again after 3");
  const struct ui_recording running = recording("r1", "c1", 1);
  const struct ui_recording ended = recording("r2", "c1", 0);
  const struct ui_recording other = recording("r3", "c2", 1);
  expect(pending_follow_matches(&follow, &running), "the running recording of the channel fits");
  expect(!pending_follow_matches(&follow, &ended), "an old recording of the channel does not");
  expect(!pending_follow_matches(&follow, &other), "nor one of another channel");
}

static void test_named_recording_waits_for_its_start(void) {
  struct pending_follow follow;
  pending_follow_recording(&follow, "r1", NOW + 60, NOW + 240);
  expect(pending_follow_step(&follow, 0, NOW) == PENDING_FOLLOW_WAIT, "no reads before the start");
  expect(pending_follow_step(&follow, 0, NOW + 60) == PENDING_FOLLOW_LOOK, "reads from the start");
  const struct ui_recording named = recording("r1", "c1", 1);
  const struct ui_recording other = recording("r2", "c1", 1);
  expect(pending_follow_matches(&follow, &named), "the named recording fits");
  expect(!pending_follow_matches(&follow, &other), "another one on the channel does not");
}

static void test_other_use_ends_the_wait(void) {
  struct pending_follow follow;
  pending_follow_channel(&follow, "c1", NOW, NOW + 180);
  expect(pending_follow_step(&follow, 1, NOW + 5) == PENDING_FOLLOW_NONE, "a person chose something");
  expect(pending_follow_step(&follow, 0, NOW + 9) == PENDING_FOLLOW_NONE, "and it does not come back");
  const struct ui_recording running = recording("r1", "c1", 1);
  expect(!pending_follow_matches(&follow, &running), "so the recording never starts by itself");
}

static void test_standby_ends_the_wait(void) {
  struct pending_follow follow;
  pending_follow_channel(&follow, "c1", NOW, NOW + 180);
  pending_follow_forget(&follow);
  const struct ui_recording running = recording("r1", "c1", 1);
  expect(!pending_follow_matches(&follow, &running), "nothing plays after a wake");
  expect(pending_follow_step(&follow, 0, NOW) == PENDING_FOLLOW_NONE, "and nothing is read");
}

static void test_the_wait_ends_by_itself(void) {
  struct pending_follow follow;
  pending_follow_channel(&follow, "c1", NOW, NOW + 180);
  expect(pending_follow_step(&follow, 0, NOW + 180) == PENDING_FOLLOW_GIVE_UP, "it says so once");
  expect(pending_follow_step(&follow, 0, NOW + 181) == PENDING_FOLLOW_NONE, "then no more");
}

static struct ui_recording recording(const char *uuid, const char *channel, int runs) {
  struct ui_recording made = {.recording_now = runs};
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  snprintf(made.channel_uuid, sizeof made.channel_uuid, "%s", channel);
  snprintf(made.path, sizeof made.path, "/recordings/%s.ts", uuid);
  return made;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "failed: %s\n", what);
  failures++;
}

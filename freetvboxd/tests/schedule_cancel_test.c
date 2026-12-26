#include <pthread.h>

#ifdef __APPLE__
#define pthread_condattr_setclock(attributes, clock) ((void)(attributes))
#endif
#define DATA_FOLDER "build/tests/no-such-folder"
#include "schedule.c"
#include "fake_tvheadend.h"

static void test_cancel(void);
static void test_start_during_the_cancel(void);
static void test_already_started(void);
static void test_episode(void);
static void test_episode_with_a_new_entry(void);
static void test_forgotten_clash(void);
static void test_recording_due(void);
static int due_at(int64_t start);
static struct fake_entry *show(const char *uuid, const char *rule);
static const char *cancel_shown(const char *uuid);

int main(void) {
  test_cancel();
  test_start_during_the_cancel();
  test_already_started();
  test_episode();
  test_episode_with_a_new_entry();
  test_forgotten_clash();
  test_recording_due();
  return fake_finish("schedule_cancel_test");
}

static void test_cancel(void) {
  fake_reset();
  struct fake_entry *entry = show("aa01", "");
  expect(!strcmp(cancel_shown("aa01"), "Recording cancelled"), "Scheduled cancels a recording");
  expect(entry->state == FAKE_FREED && !fake_crashes, "it is removed without a crash");
  entry = show("aa02", "");
  fake_refused_path = "/api/idnode/save";
  expect(!strcmp(cancel_shown("aa02"), "The recording could not be cancelled") &&
    entry->state == FAKE_SCHEDULED && !entry->off, "a refused save changes nothing");
}

static void test_start_during_the_cancel(void) {
  fake_reset();
  struct fake_entry *entry = show("aa01", "");
  fake_starts_before = "/api/idnode/save";
  expect(!strcmp(cancel_shown("aa01"), "Recording cancelled"), "it starts during the cancel");
  expect(entry->state == FAKE_ENDED && entry->has_file && !fake_lost_files, "its file is kept");
}

static void test_already_started(void) {
  fake_reset();
  struct fake_entry *entry = show("aa01", "");
  entry->state = FAKE_RECORDING;
  expect(!strcmp(cancel_shown("aa01"), "That recording has already started"),
    "a list that is out of date");
  expect(entry->state == FAKE_RECORDING && !fake_posts, "the recording goes on");
}

static void test_episode(void) {
  fake_reset();
  struct fake_entry *entry = show("aa01", "eeee");
  expect(!strcmp(cancel_shown("aa01"), "Episode skipped"), "an episode of a series is skipped");
  expect(entry->off && entry->state == FAKE_SCHEDULED && !fake_deletes, "it stays off");
}

static void test_episode_with_a_new_entry(void) {
  fake_reset();
  show("aa01", "eeee");
  current.recordings[0].start = 5000;
  snprintf(current.recordings[0].title, sizeof current.recordings[0].title, "Harbour Patrol");
  schedule_request(UI_SCHEDULE_CANCEL, "aa01");
  struct request taken[QUEUE_LIMIT];
  expect(take_requests(taken) == 1, "one press is taken");
  const struct ui_scheduled shown = current.recordings[0];
  fake_reset();
  struct fake_entry *later = show("aa03", "eeee");
  struct fake_entry *renewed = fake_add("aa02", 8, FAKE_SCHEDULED);
  current.recordings[0] = current.recordings[1] = shown;
  current.recording_count = 2;
  snprintf(current.recordings[0].uuid, sizeof current.recordings[0].uuid, "aa03");
  snprintf(current.recordings[1].uuid, sizeof current.recordings[1].uuid, "aa02");
  current.recordings[0].start = 6800;
  current.recordings[1].start = 5060;
  expect(!strcmp(perform(&taken[0]), "Episode skipped") && renewed->off && !later->off,
    "an episode that the recorder booked again with a new entry is skipped");
  current.recording_count = 1;
  expect(!strcmp(perform(&taken[0]), "That recording is no longer scheduled") && !later->off,
    "another episode is never skipped for it");
  hiding_count = 0;
}

static void test_forgotten_clash(void) {
  fake_reset();
  show("aa01", "");
  schedule_forget_clash("aa01");
  expect(current.recording_count == 1, "the web app cancels a recording that is on");
  current.recordings[0].clash = 1;
  current.recordings[0].clash_skipped = 1;
  char *text = schedule_describe_json();
  expect(strstr(text, "aa01") != NULL, "a skipped recording is in the clash list");
  free(text);
  const unsigned before = generation;
  schedule_forget_clash("aa01");
  text = schedule_describe_json();
  expect(!strstr(text, "aa01") && !current.recording_count && generation != before,
    "it goes from the list at once when the web app cancels it");
  free(text);
}

static void test_recording_due(void) {
  fake_reset();
  show("aa01", "");
  published_warm_up_seconds = 30;
  current.recordings[0].start_early = 2;
  expect(due_at(10450), "a recording is due 5 minutes before its early start");
  expect(!due_at(10451), "a later recording is not due");
  expect(due_at(10151), "it is due until the recorder starts");
  expect(due_at(10120), "it is due while the recorder is a little late");
  expect(!due_at(10000), "a recording that never started does not block a restart");
  current.recordings[0].clash_skipped = 1;
  expect(!due_at(10300), "a skipped recording is not due");
  current.recording_count = 0;
  expect(!due_at(10300), "an empty list has none due");
}

static int due_at(int64_t start) {
  current.recordings[0].start = start;
  return schedule_recording_due(10000, 300);
}

static struct fake_entry *show(const char *uuid, const char *rule) {
  struct fake_entry *entry = fake_add(uuid, 7, FAKE_SCHEDULED);
  snprintf(entry->autorec, sizeof entry->autorec, "%s", rule);
  current.recording_count = 1;
  memset(&current.recordings[0], 0, sizeof current.recordings[0]);
  snprintf(current.recordings[0].uuid, sizeof current.recordings[0].uuid, "%s", uuid);
  snprintf(current.recordings[0].series, sizeof current.recordings[0].series, "%s", rule);
  return entry;
}

static const char *cancel_shown(const char *uuid) {
  struct request request = {.action = UI_SCHEDULE_CANCEL};
  snprintf(request.uuid, sizeof request.uuid, "%s", uuid);
  return perform(&request);
}

int tvh_stop_recording(const char *uuid) {
  (void)uuid;
  return 1;
}

int tvh_read_guide_channels(struct tvh_guide_channel *channels, int limit) {
  (void)channels;
  (void)limit;
  return 0;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

int stopped_episodes_note(const char *uuid) {
  (void)uuid;
  return 1;
}

int stopped_episodes_enforce(const cJSON *upcoming) {
  (void)upcoming;
  return 0;
}

int stopped_episodes_turn_off(const cJSON *entry) {
  (void)entry;
  return 0;
}

void stopped_episodes_remove_aborted(void) {}

int stopped_episodes_next_check(int longest_wait) {
  return longest_wait;
}

int recording_state_gone(const char *uuid) {
  (void)uuid;
  return 0;
}

int settings_follow_late_programmes(void) { return 1; }

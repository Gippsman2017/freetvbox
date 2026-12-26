#include "fake_tvheadend.h"
#include "guide_event.h"

static void test_event_without_a_recording_is_loaded(void);
static void test_replaced_event_of_a_recording_gives_the_new_one(void);
static void test_replaced_event_of_a_stopped_recording_never_crashes(void);
static void test_event_still_listed_is_kept(void);
static void test_replaced_event_with_no_successor_is_empty(void);
static void test_no_answer(void);
static unsigned loaded_id(unsigned event_id);

int main(void) {
  test_event_without_a_recording_is_loaded();
  test_replaced_event_of_a_recording_gives_the_new_one();
  test_replaced_event_of_a_stopped_recording_never_crashes();
  test_event_still_listed_is_kept();
  test_replaced_event_with_no_successor_is_empty();
  test_no_answer();
  return fake_finish("guide_event_test");
}

static void add_event(unsigned id, const char *title, long long start, int replaced) {
  fake_events[fake_event_count++] = (struct fake_event){id, title, start, start + 100};
  if (replaced) fake_replaced_event = id;
}

static struct fake_entry *add_recording(unsigned broadcast, enum fake_state state) {
  struct fake_entry *entry = fake_add("aa01", broadcast, state);
  entry->start = 1000;
  entry->stop = 1100;
  return entry;
}

static void test_event_without_a_recording_is_loaded(void) {
  fake_reset();
  add_event(7, "Harbour Patrol", 1000, 0);
  expect(loaded_id(7) == 7, "an event that no recording names is loaded by its id");
  expect(!loaded_id(8), "an unknown event is empty");
}

static void test_replaced_event_of_a_recording_gives_the_new_one(void) {
  fake_reset();
  add_event(7, "Harbour Patrol", 1000, 1);
  add_event(8, "The News", 950, 0);
  add_event(9, "Harbour Patrol", 1030, 0);
  add_recording(7, FAKE_RECORDING);
  expect(loaded_id(7) == 9, "the new event of the same programme is given");
  expect(!fake_crashes, "the recorder does not crash");
}

static void test_replaced_event_of_a_stopped_recording_never_crashes(void) {
  fake_reset();
  add_event(7, "Harbour Patrol", 1000, 1);
  add_event(9, "Harbour Patrol", 1000, 0);
  add_recording(7, FAKE_ENDED);
  expect(loaded_id(7) == 9 && !fake_crashes, "a stopped recording also names its old event");
}

static void test_event_still_listed_is_kept(void) {
  fake_reset();
  add_event(6, "Harbour Patrol", 1050, 0);
  add_event(7, "Harbour Patrol", 1000, 0);
  add_recording(7, FAKE_RECORDING);
  expect(loaded_id(7) == 7, "an event that is still in the guide is given itself");
}

static void test_replaced_event_with_no_successor_is_empty(void) {
  fake_reset();
  add_event(7, "Harbour Patrol", 1000, 1);
  add_event(9, "Harbour Patrol", 5000, 0);
  add_recording(7, FAKE_RECORDING);
  expect(!loaded_id(7) && !fake_crashes, "a later airing is not taken for it");
}

static void test_no_answer(void) {
  for (int requests = 0; requests < 2; requests++) {
    fake_reset();
    add_event(7, "Harbour Patrol", 1000, 0);
    add_recording(7, FAKE_RECORDING);
    fake_down_after = requests;
    expect(!guide_event_load(tvh_get_json, 7), "no answer is reported");
  }
}

static unsigned loaded_id(unsigned event_id) {
  cJSON *loaded = guide_event_load(tvh_get_json, event_id);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(loaded, "entries"), 0);
  const cJSON *id = cJSON_GetObjectItem(event, "eventId");
  const unsigned found = id ? (unsigned)id->valuedouble : 0;
  cJSON_Delete(loaded);
  return found;
}

#include <stdio.h>
#include <string.h>
#include "late_recordings.h"

#define PLANNED_STOP 1800000000
#define FIVE_MINUTES 300
#define HALF_HOUR 1800

static int failures;
static char stopped[256];
static int stop_result;
static int programme_on;
static int tuner_free;
static int guide_questions;
static int saved_minutes;
static int save_result;

static void test_a_recording_is_on_time_until_the_grace_ends(void);
static void test_a_recording_past_its_end_is_running_late(void);
static void test_a_late_recording_stops_after_ninety_minutes(void);
static void test_off_stops_at_the_planned_end(void);
static void test_a_recording_that_is_not_running_is_never_late(void);
static void test_only_overdue_recordings_are_stopped(void);
static void test_extra_time_counts_before_the_end(void);
static void test_a_failed_stop_is_not_counted(void);
static void test_a_late_recording_keeps_its_tuner(void);
static void test_the_next_check_follows_the_first_end(void);
static void test_a_late_start_is_extended_while_the_programme_runs(void);
static void test_the_extension_ends_with_the_programme(void);
static void test_the_extension_has_a_limit(void);
static void test_only_a_start_in_the_middle_is_extended(void);
static void test_a_booked_recording_keeps_its_tuner(void);
static void test_a_restart_keeps_the_limit(void);
static void test_a_dropped_event_is_remembered(void);
static void test_what_the_guide_lists_first(void);
static void test_the_check_before_a_late_end(void);
static int remembered_id(const char *entries, int index);
static cJSON *middle(const char *uuid, int64_t created, int64_t extra_minutes);
static int note_guide_question(const char *channel_uuid, struct late_programme programme,
  int64_t now);
static int note_tuner_question(const char *uuid, int64_t stop);
static int note_extension(const char *uuid, int minutes, int64_t stop);
static cJSON *grid(const char *entries);
static const struct late_recordings_steps steps = {
  note_guide_question, note_tuner_question, note_extension,
};
static int note_stop(const char *uuid);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_a_recording_is_on_time_until_the_grace_ends();
  test_a_recording_past_its_end_is_running_late();
  test_a_late_recording_stops_after_ninety_minutes();
  test_off_stops_at_the_planned_end();
  test_a_recording_that_is_not_running_is_never_late();
  test_only_overdue_recordings_are_stopped();
  test_extra_time_counts_before_the_end();
  test_a_failed_stop_is_not_counted();
  test_a_late_recording_keeps_its_tuner();
  test_the_next_check_follows_the_first_end();
  test_a_late_start_is_extended_while_the_programme_runs();
  test_the_extension_ends_with_the_programme();
  test_the_extension_has_a_limit();
  test_only_a_start_in_the_middle_is_extended();
  test_a_booked_recording_keeps_its_tuner();
  test_a_restart_keeps_the_limit();
  test_a_dropped_event_is_remembered();
  test_what_the_guide_lists_first();
  test_the_check_before_a_late_end();
  if (failures) {
    fprintf(stderr, "late_recordings_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("late_recordings_test: ok\n");
  return 0;
}

static void test_a_recording_is_on_time_until_the_grace_ends(void) {
  const int64_t last = PLANNED_STOP + LATE_RECORDINGS_GRACE_SECONDS - 1;
  expect(late_recordings_state(PLANNED_STOP, 1, 1, PLANNED_STOP - 1) == LATE_RECORDING_ON_TIME,
    __func__, "before the end");
  expect(late_recordings_state(PLANNED_STOP, 1, 1, last) == LATE_RECORDING_ON_TIME,
    __func__, "in the grace, on");
  expect(late_recordings_state(PLANNED_STOP, 1, 0, last) == LATE_RECORDING_ON_TIME,
    __func__, "in the grace, off");
}

static void test_a_recording_past_its_end_is_running_late(void) {
  const int64_t first = PLANNED_STOP + LATE_RECORDINGS_GRACE_SECONDS;
  const int64_t last = PLANNED_STOP + LATE_RECORDINGS_LONGEST_SECONDS - 1;
  expect(late_recordings_state(PLANNED_STOP, 1, 1, first) == LATE_RECORDING_RUNNING_LATE,
    __func__, "after the grace");
  expect(late_recordings_state(PLANNED_STOP, 1, 1, last) == LATE_RECORDING_RUNNING_LATE,
    __func__, "just before the longest overrun");
}

static void test_a_late_recording_stops_after_ninety_minutes(void) {
  expect(late_recordings_state(PLANNED_STOP, 1, 1, PLANNED_STOP + 90 * 60) ==
    LATE_RECORDING_OVERDUE, __func__, "at ninety minutes");
}

static void test_off_stops_at_the_planned_end(void) {
  expect(late_recordings_state(PLANNED_STOP, 1, 0, PLANNED_STOP + LATE_RECORDINGS_GRACE_SECONDS) ==
    LATE_RECORDING_OVERDUE, __func__, "after the grace");
}

static void test_a_recording_that_is_not_running_is_never_late(void) {
  expect(late_recordings_state(PLANNED_STOP, 0, 0, PLANNED_STOP + 90 * 60) ==
    LATE_RECORDING_ON_TIME, __func__, "not recording");
  expect(late_recordings_state(0, 1, 0, PLANNED_STOP) == LATE_RECORDING_ON_TIME,
    __func__, "no planned end");
}

static void test_only_overdue_recordings_are_stopped(void) {
  cJSON *upcoming = grid(
    "{\"uuid\":\"over\",\"sched_status\":\"recording\",\"stop_real\":1799990000},"
    "{\"uuid\":\"late\",\"sched_status\":\"recording\",\"stop_real\":1799999000},"
    "{\"uuid\":\"running\",\"sched_status\":\"recording\",\"stop_real\":1800003600},"
    "{\"uuid\":\"waiting\",\"sched_status\":\"scheduled\",\"stop_real\":1799990000},"
    "{\"uuid\":\"unknown\",\"sched_status\":\"recording\",\"stop_real\":null}");
  expect(late_recordings_stop_overdue(upcoming, 1, PLANNED_STOP, note_stop) == 1, __func__,
    "one stopped when on");
  expect(!strcmp(stopped, "over "), __func__, "the one past ninety minutes");
  stopped[0] = 0;
  expect(late_recordings_stop_overdue(upcoming, 0, PLANNED_STOP, note_stop) == 2, __func__,
    "two stopped when off");
  expect(!strcmp(stopped, "over late "), __func__, "every one past its end");
  cJSON_Delete(upcoming);
}

static void test_extra_time_counts_before_the_end(void) {
  cJSON *upcoming = grid("{\"uuid\":\"padded\",\"sched_status\":\"recording\","
    "\"stop\":1799999700,\"stop_real\":1800000300}");
  expect(!late_recordings_stop_overdue(upcoming, 0, PLANNED_STOP, note_stop), __func__,
    "off keeps the extra time");
  cJSON_Delete(upcoming);
}

static void test_a_failed_stop_is_not_counted(void) {
  cJSON *upcoming = grid("{\"uuid\":\"over\",\"sched_status\":\"recording\","
    "\"stop\":1799990000}");
  stop_result = 1;
  expect(!late_recordings_stop_overdue(upcoming, 1, PLANNED_STOP, note_stop), __func__,
    "not counted");
  expect(!strcmp(stopped, "over "), __func__, "tried, from the end without extra time");
  cJSON_Delete(upcoming);
}

static void test_a_late_recording_keeps_its_tuner(void) {
  const int64_t late = PLANNED_STOP + 600;
  expect(late_recordings_busy_until(PLANNED_STOP, 1, PLANNED_STOP - 60) == PLANNED_STOP, __func__,
    "planned end while on time");
  expect(late_recordings_busy_until(PLANNED_STOP, 1, late) ==
    late + 2 * LATE_RECORDINGS_CHECK_SECONDS, __func__, "past the next check while late");
  expect(late_recordings_busy_until(PLANNED_STOP, 1, PLANNED_STOP + 90 * 60 - 10) ==
    PLANNED_STOP + 90 * 60, __func__, "never past the longest overrun");
  expect(late_recordings_busy_until(PLANNED_STOP, 0, late) == PLANNED_STOP, __func__,
    "planned end when not recording");
}

static void test_the_next_check_follows_the_first_end(void) {
  cJSON *upcoming = grid(
    "{\"uuid\":\"soon\",\"sched_status\":\"recording\",\"stop_real\":1800000100},"
    "{\"uuid\":\"waiting\",\"sched_status\":\"scheduled\",\"stop_real\":1800000010}");
  expect(late_recordings_next_check(upcoming, 1, PLANNED_STOP, FIVE_MINUTES) ==
    100 + LATE_RECORDINGS_GRACE_SECONDS, __func__, "just after the end");
  expect(late_recordings_next_check(upcoming, 1, PLANNED_STOP - 3600, FIVE_MINUTES) == FIVE_MINUTES,
    __func__, "the usual wait for a far end");
  expect(late_recordings_next_check(upcoming, 1, PLANNED_STOP + 600, FIVE_MINUTES) ==
    LATE_RECORDINGS_CHECK_SECONDS, __func__, "often while late");
  expect(late_recordings_next_check(NULL, 1, PLANNED_STOP, FIVE_MINUTES) == FIVE_MINUTES, __func__,
    "the usual wait with no list");
  cJSON_Delete(upcoming);
}

static void test_a_late_start_is_extended_while_the_programme_runs(void) {
  cJSON *upcoming = middle("ext", PLANNED_STOP - 1200, 10);
  const int64_t stop = PLANNED_STOP + 600;
  expect(!late_recordings_extend(upcoming, stop - 46, &steps) && !guide_questions, __func__,
    "not before the last 45 seconds");
  expect(late_recordings_extend(upcoming, stop - 45, &steps) == 1 && saved_minutes == 11, __func__,
    "one minute more in the last 45 seconds");
  cJSON_Delete(upcoming);
  upcoming = middle("ext", PLANNED_STOP - 1200, 11);
  expect(late_recordings_extend(upcoming, stop + 50, &steps) == 1 && saved_minutes == 13, __func__,
    "and again, less than two minutes ahead");
  save_result = 1;
  expect(!late_recordings_extend(upcoming, stop + 50, &steps), __func__, "a failed save");
  cJSON_Delete(upcoming);
}

static void test_the_extension_ends_with_the_programme(void) {
  cJSON *upcoming = middle("ended", PLANNED_STOP - 1200, 10);
  programme_on = 0;
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 570, &steps) && !saved_minutes, __func__,
    "another programme is on");
  cJSON_Delete(upcoming);
  upcoming = grid("{\"uuid\":\"ended\",\"sched_status\":\"recording\",\"broadcast\":0,"
    "\"start\":1799998200,\"create\":1799998800,\"stop\":1800000000,\"stop_extra\":10,"
    "\"stop_real\":1800000600}");
  programme_on = 1;
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 570, &steps), __func__,
    "TVHeadend has dropped the event");
  cJSON_Delete(upcoming);
}

static void test_the_extension_has_a_limit(void) {
  int64_t extra = 10;
  int64_t now = PLANNED_STOP;
  const int64_t last = PLANNED_STOP + LATE_RECORDINGS_LONGEST_SECONDS;
  for (int i = 0; i < 1000 && now < PLANNED_STOP + extra * 60; i++, now += 15) {
    cJSON *upcoming = middle("cap", PLANNED_STOP - 1200, extra);
    saved_minutes = 0;
    if (late_recordings_extend(upcoming, now, &steps)) {
      expect(saved_minutes > extra, __func__, "the end never moves earlier");
      extra = saved_minutes;
    }
    cJSON_Delete(upcoming);
  }
  const int64_t end = PLANNED_STOP + extra * 60;
  expect(end <= last && end > last - 120, __func__, "ninety minutes after the end of the programme");
  cJSON *upcoming = middle("cap", PLANNED_STOP - 1200, extra);
  expect(!late_recordings_stop_overdue(upcoming, 1, last, note_stop), __func__,
    "not at the limit itself");
  expect(late_recordings_stop_overdue(upcoming, 1, last + LATE_RECORDINGS_GRACE_SECONDS,
    note_stop) == 1, __func__, "TVHeadend adds no ninety minutes of its own");
  cJSON_Delete(upcoming);
  upcoming = middle("cap", PLANNED_STOP - 1200, 12);
  expect(late_recordings_stop_overdue(upcoming, 0, PLANNED_STOP + 735, note_stop) == 1, __func__,
    "off stops an extended recording at its end");
  cJSON_Delete(upcoming);
}

static void test_a_booked_recording_keeps_its_tuner(void) {
  cJSON *upcoming = middle("busy", PLANNED_STOP - 1200, 10);
  tuner_free = 0;
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 570, &steps) && !saved_minutes, __func__,
    "no extension that takes the tuner of the next recording");
  cJSON_Delete(upcoming);
}

static void test_a_restart_keeps_the_limit(void) {
  cJSON *upcoming = middle("restart", PLANNED_STOP - 1200, 90);
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 90 * 60 - 30, &steps), __func__,
    "a long extension that this process did not make");
  cJSON_Delete(upcoming);
}

static void test_only_a_start_in_the_middle_is_extended(void) {
  cJSON *upcoming = middle("before", PLANNED_STOP - HALF_HOUR - 1, 10);
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 570, &steps) && !guide_questions,
    __func__, "booked before the start: TVHeadend follows it");
  cJSON_Delete(upcoming);
  upcoming = middle("ended_already", PLANNED_STOP - 1200, 10);
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 600, &steps), __func__,
    "past its end: TVHeadend follows it");
  cJSON_Delete(upcoming);
  upcoming = grid("{\"uuid\":\"parts\",\"sched_status\":\"recording\",\"broadcast\":7,"
    "\"start\":1799998200,\"create\":1799998800,\"stop\":1800000000,\"stop_extra\":10,"
    "\"stop_real\":1800004200}");
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 4170, &steps), __func__,
    "a programme in parts");
  cJSON_Delete(upcoming);
  upcoming = grid("{\"uuid\":\"by_time\",\"sched_status\":\"recording\",\"broadcast\":7,"
    "\"start\":1799998200,\"create\":1799998800,\"stop\":1800000000,\"stop_extra\":10,"
    "\"stop_real\":1800000600,\"comment\":\"freetvbox: by time\"}");
  expect(!late_recordings_extend(upcoming, PLANNED_STOP + 570, &steps), __func__,
    "a recording by time ends at the time that was set");
  cJSON_Delete(upcoming);
}

static void test_a_dropped_event_is_remembered(void) {
  static const char with_event[] = "{\"uuid\":\"r1\",\"sched_status\":\"recording\","
    "\"dvb_eid\":36271}";
  static const char dropped[] = "{\"uuid\":\"r1\",\"sched_status\":\"recording\",\"dvb_eid\":0},"
    "{\"uuid\":\"r2\",\"sched_status\":\"recording\",\"dvb_eid\":0}";
  expect(remembered_id(with_event, 0) == 36271, __func__, "the event of the recorder");
  expect(remembered_id(dropped, 0) == 36271, __func__, "the same event after it is dropped");
  expect(remembered_id(dropped, 1) == 0, __func__, "no event for another recording");
  late_recordings_remember_events(NULL);
  expect(remembered_id(dropped, 0) == 36271, __func__, "no answer from the recorder");
  for (int i = 0; i < 100; i++) {
    char other[128];
    snprintf(other, sizeof other,
      "{\"uuid\":\"n%d\",\"sched_status\":\"recording\",\"dvb_eid\":%d}", i, i + 1);
    expect(remembered_id(other, 0) == i + 1, __func__, "many recordings, one after another");
  }
  expect(remembered_id(dropped, 0) == 0, __func__, "forgotten after the recording ends");
}

static int remembered_id(const char *entries, int index) {
  cJSON *upcoming = grid(entries);
  late_recordings_remember_events(upcoming);
  const cJSON *entry = cJSON_GetArrayItem(cJSON_GetObjectItem(upcoming, "entries"), index);
  const int id = (int)cJSON_GetNumberValue(cJSON_GetObjectItem(entry, "dvb_eid"));
  cJSON_Delete(upcoming);
  return id;
}

static void test_what_the_guide_lists_first(void) {
  const int64_t now = PLANNED_STOP;
  const struct late_programme programme = {.event_id = 7, .start = 1799998200};
  cJSON *ours = grid("{\"eventId\":7,\"start\":1799998200}");
  cJSON *renumbered = grid("{\"eventId\":9,\"start\":1799998200}");
  cJSON *shifted = grid("{\"eventId\":9,\"start\":1799998201}");
  cJSON *moved = grid("{\"eventId\":7,\"start\":1799998500}");
  cJSON *other = grid("{\"eventId\":8,\"start\":1799999990}");
  cJSON *soon = grid("{\"eventId\":8,\"start\":1800001800}");
  cJSON *far = grid("{\"eventId\":8,\"start\":1800001801}");
  cJSON *none = grid("");
  expect(late_recordings_still_on(ours, programme, now), __func__, "the programme itself");
  expect(!late_recordings_still_on(ours, programme, 1799998199), __func__,
    "the programme moved to later");
  expect(late_recordings_still_on(renumbered, programme, now), __func__,
    "the programme with a new event id");
  expect(late_recordings_still_on(shifted, programme, now), __func__,
    "a new event id and a start one second later");
  expect(late_recordings_still_on(moved, programme, now), __func__,
    "the programme with a corrected start");
  expect(!late_recordings_still_on(other, programme, now), __func__, "the next programme is on");
  expect(late_recordings_still_on(soon, programme, now), __func__,
    "the next programme starts soon");
  expect(!late_recordings_still_on(far, programme, now), __func__, "a gap of more than 30 minutes");
  expect(!late_recordings_still_on(none, programme, now), __func__, "a guide with nothing in it");
  expect(!late_recordings_still_on(NULL, programme, now), __func__, "no answer");
  cJSON_Delete(ours);
  cJSON_Delete(renumbered);
  cJSON_Delete(shifted);
  cJSON_Delete(moved);
  cJSON_Delete(other);
  cJSON_Delete(soon);
  cJSON_Delete(far);
  cJSON_Delete(none);
}

static void test_the_check_before_a_late_end(void) {
  cJSON *upcoming = middle("check", PLANNED_STOP - 1200, 0);
  expect(late_recordings_next_check(upcoming, 1, PLANNED_STOP - 100, FIVE_MINUTES) == 55, __func__,
    "45 seconds before the end");
  expect(late_recordings_next_check(upcoming, 1, PLANNED_STOP - 45, FIVE_MINUTES) ==
    LATE_RECORDINGS_LEAD_CHECK_SECONDS, __func__, "often in the last 45 seconds");
  expect(late_recordings_next_check(upcoming, 0, PLANNED_STOP - 100, FIVE_MINUTES) ==
    100 + LATE_RECORDINGS_GRACE_SECONDS, __func__, "only after the end when off");
  cJSON_Delete(upcoming);
}

static cJSON *middle(const char *uuid, int64_t created, int64_t extra_minutes) {
  char entry[512];
  snprintf(entry, sizeof entry, "{\"uuid\":\"%s\",\"sched_status\":\"recording\","
    "\"channel\":\"c1\",\"broadcast\":7,\"start\":%lld,\"create\":%lld,\"stop\":%lld,"
    "\"stop_extra\":%lld,\"stop_real\":%lld}", uuid, (long long)PLANNED_STOP - HALF_HOUR,
    (long long)created, (long long)PLANNED_STOP, (long long)extra_minutes,
    (long long)(PLANNED_STOP + extra_minutes * 60));
  return grid(entry);
}

static int note_tuner_question(const char *uuid, int64_t stop) {
  expect(uuid[0] && stop > PLANNED_STOP, __func__, "the recording and its new end");
  return tuner_free;
}

static int note_guide_question(const char *channel_uuid, struct late_programme programme,
  int64_t now) {
  (void)now;
  expect(!strcmp(channel_uuid, "c1") && programme.event_id == 7 &&
    programme.start > 0, __func__, "the channel, the event and its start");
  guide_questions++;
  return programme_on;
}

static int note_extension(const char *uuid, int minutes, int64_t stop) {
  (void)uuid;
  expect(stop == PLANNED_STOP + minutes * 60, __func__, "the new end of the recording");
  saved_minutes = minutes;
  return save_result;
}

static cJSON *grid(const char *entries) {
  char text[1024];
  snprintf(text, sizeof text, "{\"entries\":[%s]}", entries);
  stopped[0] = 0;
  stop_result = 0;
  programme_on = 1;
  tuner_free = 1;
  guide_questions = 0;
  saved_minutes = 0;
  save_result = 0;
  return cJSON_Parse(text);
}

static int note_stop(const char *uuid) {
  const size_t used = strlen(stopped);
  snprintf(stopped + used, sizeof stopped - used, "%s ", uuid);
  return stop_result;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}

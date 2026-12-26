#include <pthread.h>

#ifdef __APPLE__
#define pthread_condattr_setclock(attributes, clock) ((void)(attributes))
#endif
#define DATA_FOLDER "build/tests/no-such-folder"
#include "schedule.c"
#include "guide_packets.h"

#define PLANNED_END 1797939000
#define CRICKET_START (PLANNED_END - 12600)
#define REAL_END (PLANNED_END + 1126)
#define FINISH_LATE_MINUTES 10
#define TODAYS_END (PLANNED_END + FINISH_LATE_MINUTES * 60)
#define LONGEST_END (PLANNED_END + LATE_RECORDINGS_LONGEST_SECONDS)
#define NEVER (PLANNED_END + 100000)
#define SEVEN 1312
#define CRICKET 36271
#define SECOND_MATCH 36297
#define RECORDER_ID 15239

struct flag_case {
  int silent;
  int status;
  int section_number;
  int bad_crc;
  uint16_t event_id;
  uint16_t service_id;
  int64_t real_end;
  int64_t wrong_from;
  int64_t wrong_until;
  int64_t silent_from;
  int no_dvb_event_id;
  int created_before;
  int tuner_booked;
  int clock_step;
};

static int64_t now;
static int64_t on_air_ms;
static int64_t extra_minutes;
static int dropped;
static struct flag_case played;
static struct present_programmes_reader reader;
static uint8_t counter;
static int failures;

static void test_the_cricket_ends_when_it_ends(void);
static void test_a_wrong_flag_changes_nothing(void);
static void test_a_flag_that_flickers(void);
static void test_a_flag_that_stops(void);
static void test_a_flag_that_never_moves(void);
static void test_other_limits_stay(void);
static void test_two_late_recordings_and_three_bookings(void);
static int extended_together(int bookings);
static void check_entry(const char *uuid, int64_t start, int64_t stop, int recording);
static struct flag_case cricket(void);
static int64_t recorded_end(struct flag_case played_case);
static void send_guide(void);
static struct guide_section present_section(void);
static cJSON *recording(void);
static cJSON *guide_list(void);
static cJSON *service_list(void);
static int fake_tuner(const char *uuid, int64_t stop);
static int keep_extra_minutes(const char *uuid, int minutes, int64_t stop);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_the_cricket_ends_when_it_ends();
  test_a_wrong_flag_changes_nothing();
  test_a_flag_that_flickers();
  test_a_flag_that_stops();
  test_a_flag_that_never_moves();
  test_other_limits_stay();
  test_two_late_recordings_and_three_bookings();
  if (failures) return 1;
  printf("late_programme_test: ok\n");
  return 0;
}

static void test_the_cricket_ends_when_it_ends(void) {
  const int64_t end = recorded_end(cricket());
  expect(end >= REAL_END, __func__, "the last ball is in the recording");
  expect(end <= REAL_END + 150, __func__, "it ends soon after the match");
}

static void test_a_wrong_flag_changes_nothing(void) {
  struct flag_case flag = cricket();
  flag.silent = 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "no flag");
  flag = cricket();
  flag.status = 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "not running");
  flag = cricket();
  flag.status = 0;
  expect(recorded_end(flag) == TODAYS_END, __func__, "an undefined status");
  flag = cricket();
  flag.section_number = 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "the following programme");
  flag = cricket();
  flag.bad_crc = 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "damaged sections");
  flag = cricket();
  flag.event_id = SECOND_MATCH;
  expect(recorded_end(flag) == TODAYS_END, __func__, "the next programme too early");
  flag = cricket();
  flag.event_id = RECORDER_ID;
  expect(recorded_end(flag) == TODAYS_END, __func__, "the event id of the recorder");
  flag = cricket();
  flag.service_id = SEVEN + 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "another channel on the same network");
  flag = cricket();
  flag.no_dvb_event_id = 1;
  flag.event_id = 0;
  expect(recorded_end(flag) == TODAYS_END, __func__, "a recording with no event id");
}

static void test_a_flag_that_flickers(void) {
  for (int64_t from = PLANNED_END; from < REAL_END; from += 7) {
    struct flag_case flag = cricket();
    flag.wrong_from = from;
    flag.wrong_until = from + 20;
    expect(recorded_end(flag) >= REAL_END, __func__, "another programme for 20 seconds");
  }
}

static void test_a_flag_that_stops(void) {
  struct flag_case flag = cricket();
  flag.silent_from = PLANNED_END + 60;
  expect(recorded_end(flag) == TODAYS_END, __func__, "before the last minute of the recording");
  flag.silent_from = PLANNED_END + 700;
  const int64_t end = recorded_end(flag);
  expect(end >= TODAYS_END && end < REAL_END, __func__, "in the extension");
}

static void test_a_flag_that_never_moves(void) {
  struct flag_case flag = cricket();
  flag.real_end = NEVER;
  const int64_t end = recorded_end(flag);
  expect(end > LONGEST_END - 120 && end <= LONGEST_END, __func__, "90 minutes at most");
}

static void test_other_limits_stay(void) {
  struct flag_case flag = cricket();
  flag.created_before = 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "the recorder follows a booked recording");
  flag = cricket();
  flag.tuner_booked = 1;
  expect(recorded_end(flag) == TODAYS_END, __func__, "the next recording gets its tuner");
  flag = cricket();
  flag.clock_step = 40;
  expect(recorded_end(flag) >= REAL_END, __func__, "the clock moves forward");
}

static void test_two_late_recordings_and_three_bookings(void) {
  expect(extended_together(2) == 2, __func__, "two bookings leave a tuner for each");
  expect(extended_together(3) == 1, __func__, "three bookings leave a tuner for one");
}

static int extended_together(int bookings) {
  static const char *const booked[] = {"cc01", "cc02", "cc03"};
  static const struct late_recordings_steps steps = {
    programme_still_on, tuner_free_until, save_extra_minutes,
  };
  played = cricket();
  now = TODAYS_END - 30;
  dropped = 0;
  extra_minutes = FINISH_LATE_MINUTES;
  on_air_ms += 10 * PRESENT_PROGRAMMES_FRESH_MS;
  send_guide();
  checked_count = 0;
  check_entry("aa01", CRICKET_START, TODAYS_END, 1);
  check_entry("aa02", CRICKET_START, TODAYS_END, 1);
  for (int i = 0; i < bookings; i++) check_entry(booked[i], TODAYS_END, TODAYS_END + 3600, 0);
  cJSON *upcoming = recording();
  cJSON *second = recording();
  cJSON *entry = cJSON_DetachItemFromArray(cJSON_GetObjectItem(second, "entries"), 0);
  cJSON_ReplaceItemInObject(entry, "uuid", cJSON_CreateString("aa02"));
  cJSON_AddItemToArray(cJSON_GetObjectItem(upcoming, "entries"), entry);
  const int extended = late_recordings_extend(upcoming, now, &steps);
  cJSON_Delete(upcoming);
  cJSON_Delete(second);
  return extended;
}

static void check_entry(const char *uuid, int64_t start, int64_t stop, int recording_now) {
  struct clash_entry *entry = &checked[checked_count++];
  memset(entry, 0, sizeof *entry);
  snprintf(entry->uuid, sizeof entry->uuid, "%s", uuid);
  snprintf(entry->mux, sizeof entry->mux, "%s", uuid);
  snprintf(entry->network, sizeof entry->network, "%s", uuid);
  entry->start = start;
  entry->stop = stop;
  entry->recording_now = recording_now;
}

static struct flag_case cricket(void) {
  return (struct flag_case){
    .status = 4, .event_id = CRICKET, .service_id = SEVEN, .real_end = REAL_END,
  };
}

static int64_t recorded_end(struct flag_case played_case) {
  static const struct late_recordings_steps steps = {
    programme_still_on, fake_tuner, keep_extra_minutes,
  };
  played = played_case;
  extra_minutes = FINISH_LATE_MINUTES;
  dropped = 0;
  present_programmes_start(&reader);
  on_air_ms += 10 * PRESENT_PROGRAMMES_FRESH_MS;
  int64_t next_check = PLANNED_END - 300;
  for (now = next_check; now < PLANNED_END + extra_minutes * 60; now++) {
    on_air_ms += 1000;
    if (now == PLANNED_END + 300) now += played.clock_step;
    send_guide();
    if (now < next_check) continue;
    cJSON *upcoming = recording();
    late_recordings_remember_events(upcoming);
    late_recordings_extend(upcoming, now, &steps);
    cJSON_Delete(upcoming);
    upcoming = recording();
    late_recordings_remember_events(upcoming);
    next_check = now + late_recordings_next_check(upcoming, 1, now, REFRESH_SECONDS);
    cJSON_Delete(upcoming);
  }
  return now;
}

static void send_guide(void) {
  if (played.silent || (played.silent_from && now >= played.silent_from)) return;
  uint8_t section[GUIDE_SECTION_ROOM];
  uint8_t packets[GUIDE_PACKETS_ROOM];
  const struct guide_section present = present_section();
  dropped |= now >= PLANNED_END && present.event_id != CRICKET;
  const size_t size = build_guide_section(present, section);
  present_programmes_feed(&reader, packets, build_guide_packets(section, size, &counter, packets),
    on_air_ms);
}

static struct guide_section present_section(void) {
  const int wrong = now >= played.wrong_from && now < played.wrong_until;
  return (struct guide_section){
    .table = 0x4e, .service_id = played.service_id, .number = (uint8_t)played.section_number,
    .event_id = wrong || now >= played.real_end ? SECOND_MATCH : played.event_id,
    .status = played.status, .text_size = 300, .bad_crc = played.bad_crc,
  };
}

static cJSON *recording(void) {
  char text[512];
  snprintf(text, sizeof text, "{\"entries\":[{\"uuid\":\"aa01\",\"sched_status\":\"recording\","
    "\"channel\":\"c7\",\"broadcast\":%d,\"dvb_eid\":%d,\"start\":%lld,\"create\":%lld,"
    "\"stop\":%lld,\"stop_extra\":%lld,\"stop_real\":%lld}]}", dropped ? 0 : RECORDER_ID,
    dropped || played.no_dvb_event_id ? 0 : CRICKET, (long long)CRICKET_START,
    (long long)(played.created_before ? CRICKET_START - 60 : PLANNED_END - 1200),
    (long long)PLANNED_END, (long long)extra_minutes,
    (long long)(PLANNED_END + extra_minutes * 60));
  return cJSON_Parse(text);
}

static cJSON *guide_list(void) {
  char text[256];
  const int planned = now < PLANNED_END;
  const int64_t next_start = now < played.real_end ? PLANNED_END : played.real_end;
  snprintf(text, sizeof text, "{\"entries\":[{\"eventId\":%d,\"start\":%lld}]}",
    planned ? RECORDER_ID : RECORDER_ID + 1, (long long)(planned ? CRICKET_START : next_start));
  return cJSON_Parse(text);
}

static cJSON *service_list(void) {
  return cJSON_Parse("{\"entries\":[{\"sid\":1313,\"channel\":[\"c8\"]},{\"sid\":1314},"
    "{\"sid\":1316,\"channel\":[\"c7\"]},{\"sid\":1312,\"channel\":[\"c6\",\"c7\"]}]}");
}

static int fake_tuner(const char *uuid, int64_t stop) {
  (void)uuid;
  (void)stop;
  return !played.tuner_booked;
}

static int keep_extra_minutes(const char *uuid, int minutes, int64_t stop) {
  (void)uuid;
  (void)stop;
  expect(minutes > extra_minutes, __func__, "the end never moves earlier");
  extra_minutes = minutes;
  return 0;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}

cJSON *tvh_get_json(const char *path) {
  if (strstr(path, "/api/epg/events/grid")) return guide_list();
  return strstr(path, "/api/mpegts/service/grid") ? service_list() : NULL;
}

int tvh_post_form(const char *path, const char *form) {
  return strcmp(path, "/api/idnode/save") || !strstr(form, "stop_extra");
}

int64_t monotonic_ms(void) { return on_air_ms; }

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

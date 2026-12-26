#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "recorded_episodes.h"

#define EVENING 1800000000LL
#define HALF_HOUR 1800
#define PATH_SIZE 256
#define JSON_SIZE 4096
#define ABC_WEEK "freetvboxd/tests/fixtures/abc-episode-ids.tsv"
#define ABC_LIMIT 2100
#define ABC_ENTRY(title, subtitle) "{\"uuid\":\"u\",\"autorec\":\"r\"," \
  "\"uri\":\"crid://ZW1S00\",\"disp_title\":\"" title "\",\"disp_subtitle\":\"" subtitle "\"," \
  "\"start\":1800100000}"
#define ABC_AIRINGS_WANTED 1800

static int failures;
static struct recorded_span measured;
static int measurable;

static void test_ids_need_an_episode_part(void);
static void test_a_whole_recording_counts(void);
static void test_a_short_recording_does_not_count(void);
static void test_finished_recordings_are_noted_once(void);
static void test_unmeasured_recordings_wait(void);
static void test_recorded_episode_is_a_repeat_after_a_delete(void);
static void test_manual_recordings_always_record(void);
static void test_same_episode_on_hd_and_sd_records_once(void);
static void test_skipped_earlier_airing_leaves_the_later_one(void);
static void test_no_id_always_records(void);
static void test_file_survives_a_save(const char *folder);
static void test_broken_lines_are_left_out(const char *folder);
static void test_unreadable_file_is_not_replaced(const char *folder);
static void test_half_written_file_is_ignored(const char *folder);
static void test_abc_ids(void);
static void test_abc_episode_records_once(void);
static void test_ambiguous_ids_record(void);
static void test_saved_abc_week(void);
static void test_damaged_recording_lets_a_repeat_record(void);
static void test_damaged_attempts_stop_at_the_limit(void);
static void test_whole_recording_replaces_a_damaged_one(void);
static void test_damaged_recording_with_no_readable_length(void);
static void test_damaged_lines_survive_a_save(const char *folder);
static void test_oldest_episodes_go_at_the_limit(void);
static cJSON *finished_with(int64_t start, int errors);
static int repeat_at(const struct recorded_episodes *episodes, int64_t start);
static void note(struct recorded_episodes *episodes, int64_t start, int errors);
static cJSON *grid(const char *format, ...);
static const cJSON *entry_at(const cJSON *entries, int index);
static int measure(const char *filename, struct recorded_span *span);
static void write_text(const char *path, const char *text);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  char folder[] = "/tmp/recorded_episodes_test.XXXXXX";
  if (!mkdtemp(folder)) return 1;
  test_ids_need_an_episode_part();
  test_a_whole_recording_counts();
  test_a_short_recording_does_not_count();
  test_finished_recordings_are_noted_once();
  test_unmeasured_recordings_wait();
  test_recorded_episode_is_a_repeat_after_a_delete();
  test_manual_recordings_always_record();
  test_same_episode_on_hd_and_sd_records_once();
  test_skipped_earlier_airing_leaves_the_later_one();
  test_no_id_always_records();
  test_file_survives_a_save(folder);
  test_broken_lines_are_left_out(folder);
  test_unreadable_file_is_not_replaced(folder);
  test_half_written_file_is_ignored(folder);
  test_abc_ids();
  test_abc_episode_records_once();
  test_ambiguous_ids_record();
  test_saved_abc_week();
  test_damaged_recording_lets_a_repeat_record();
  test_damaged_attempts_stop_at_the_limit();
  test_whole_recording_replaces_a_damaged_one();
  test_damaged_recording_with_no_readable_length();
  test_damaged_lines_survive_a_save(folder);
  test_oldest_episodes_go_at_the_limit();
  if (failures) {
    fprintf(stderr, "recorded_episodes_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("recorded_episodes_test: ok\n");
  return 0;
}

static void test_ids_need_an_episode_part(void) {
  const char *test = "episode id";
  char id[RECORDED_EPISODE_ID_SIZE];
  expect(recorded_episodes_id("crid://abc.net.au/HQ_12", id, sizeof id) &&
    !strcmp(id, "abc.net.au/HQ_12"), test, "a CRID is an id");
  expect(recorded_episodes_id("crid://crid://nine.com.au/BIBA_5_23", id, sizeof id) &&
    !strcmp(id, "nine.com.au/BIBA_5_23"), test, "a doubled prefix goes");
  expect(!recorded_episodes_id("crid://seven.net.au/", id, sizeof id), test, "7Bravo's is empty");
  expect(!recorded_episodes_id("crid://seven.net.au", id, sizeof id), test, "a host alone is no id");
  expect(!recorded_episodes_id("tvh://channel/1", id, sizeof id), test, "not a broadcast id");
  expect(!recorded_episodes_id("", id, sizeof id), test, "nothing is no id");
  char longest[RECORDED_EPISODE_ID_SIZE + 16] = "crid://a/";
  memset(longest + 9, 'x', sizeof longest - 10);
  longest[sizeof longest - 1] = 0;
  expect(!recorded_episodes_id(longest, id, sizeof id), test, "an id too long to store is no id");
}

static void test_a_whole_recording_counts(void) {
  const char *test = "whole recording";
  const int64_t stop = EVENING + HALF_HOUR;
  const struct recorded_span padded = {EVENING - 120, stop + 600};
  const struct recorded_span exact = {EVENING + 5, stop};
  const struct recorded_span credits = {EVENING - 120, stop - 60};
  expect(recorded_episodes_covers(EVENING, stop, &padded), test, "with extra time");
  expect(recorded_episodes_covers(EVENING, stop, &exact), test, "without extra time");
  expect(recorded_episodes_covers(EVENING, stop, &credits), test, "stopped in the credits");
}

static void test_a_short_recording_does_not_count(void) {
  const char *test = "short recording";
  const int64_t stop = EVENING + HALF_HOUR;
  const struct recorded_span stopped = {EVENING - 120, EVENING + 900};
  const struct recorded_span late = {EVENING + 600, stop + 600};
  const struct recorded_span empty = {EVENING, EVENING};
  expect(!recorded_episodes_covers(EVENING, stop, &stopped), test, "stopped half way");
  expect(!recorded_episodes_covers(EVENING, stop, &late), test, "started late or after a power cut");
  expect(!recorded_episodes_covers(EVENING, stop, &empty), test, "nothing recorded");
  expect(!recorded_episodes_covers(stop, EVENING, &late), test, "no planned length");
}

static void test_finished_recordings_are_noted_once(void) {
  const char *test = "note finished";
  struct recorded_episodes episodes = {0};
  cJSON *finished = grid("{\"uuid\":\"f1\",\"uri\":\"crid://a/1\",\"filename\":\"/a.ts\","
    "\"start\":%lld,\"stop\":%lld}", EVENING, EVENING + HALF_HOUR);
  measured = (struct recorded_span){EVENING - 120, EVENING + 900};
  measurable = 1;
  expect(recorded_episodes_note_finished(&episodes, finished, measure) == 0, test,
    "a recording cut short is left out");
  measured.ended = EVENING + HALF_HOUR + 600;
  expect(recorded_episodes_note_finished(&episodes, finished, measure) == 1, test, "a whole one");
  expect(recorded_episodes_note_finished(&episodes, finished, measure) == 0, test, "only once");
  expect(episodes.count == 1 && episodes.unsaved, test, "waits to be saved");
  cJSON_Delete(finished);
  recorded_episodes_free(&episodes);
}

static void test_unmeasured_recordings_wait(void) {
  struct recorded_episodes episodes = {0};
  cJSON *finished = grid("{\"uri\":\"crid://a/1\",\"filename\":\"\",\"start\":%lld,\"stop\":%lld}",
    EVENING, EVENING + HALF_HOUR);
  measurable = 0;
  expect(recorded_episodes_note_finished(&episodes, finished, measure) == 0, "unmeasured",
    "a file with no readable length is left out");
  cJSON_Delete(finished);
  recorded_episodes_free(&episodes);
}

static void test_recorded_episode_is_a_repeat_after_a_delete(void) {
  const char *test = "repeat after delete";
  struct recorded_episodes episodes = {0};
  recorded_episodes_add(&episodes, "a/1", EVENING);
  cJSON *upcoming = grid("{\"uuid\":\"u1\",\"autorec\":\"r\",\"uri\":\"crid://a/1\",\"start\":10},"
    "{\"uuid\":\"u2\",\"autorec\":\"r\",\"uri\":\"crid://a/2\",\"start\":20}");
  expect(recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 0)), test,
    "a recorded episode is a repeat with no recording left");
  expect(!recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 1)), test,
    "a new episode is not");
  cJSON_Delete(upcoming);
  recorded_episodes_free(&episodes);
}

static void test_manual_recordings_always_record(void) {
  const char *test = "manual";
  struct recorded_episodes episodes = {0};
  recorded_episodes_add(&episodes, "a/1", EVENING);
  cJSON *upcoming = grid("{\"uuid\":\"u1\",\"autorec\":\"\",\"uri\":\"crid://a/1\",\"start\":10},"
    "{\"uuid\":\"u2\",\"autorec\":\"\",\"uri\":\"crid://a/2\",\"start\":20},"
    "{\"uuid\":\"u3\",\"autorec\":\"r\",\"uri\":\"crid://a/2\",\"start\":20}");
  expect(!recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 0)), test,
    "Record on a recorded episode records");
  expect(!recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 1)), test,
    "Record beside a series records");
  expect(recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 2)), test,
    "the series leaves that episode to the manual recording");
  cJSON_Delete(upcoming);
  recorded_episodes_free(&episodes);
}

static void test_same_episode_on_hd_and_sd_records_once(void) {
  const char *test = "HD and SD";
  const struct recorded_episodes episodes = {0};
  cJSON *upcoming = grid("{\"uuid\":\"u1\",\"autorec\":\"r\",\"uri\":\"crid://a/1\",\"start\":10},"
    "{\"uuid\":\"u2\",\"autorec\":\"r\",\"uri\":\"crid://a/1\",\"start\":10},"
    "{\"uuid\":\"u3\",\"autorec\":\"r\",\"uri\":\"crid://a/1\",\"start\":900}");
  int recorded = 0;
  for (int i = 0; i < 3; i++) {
    recorded += !recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, i));
  }
  expect(recorded == 1, test, "one of the three airings records");
  cJSON_Delete(upcoming);
}

static void test_skipped_earlier_airing_leaves_the_later_one(void) {
  const struct recorded_episodes episodes = {0};
  cJSON *upcoming = grid("{\"uuid\":\"u1\",\"autorec\":\"r\",\"uri\":\"crid://a/1\",\"start\":10,"
    "\"enabled\":false},"
    "{\"uuid\":\"u2\",\"autorec\":\"r\",\"uri\":\"crid://a/1\",\"start\":900,\"enabled\":true}");
  expect(!recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 1)), "skipped first",
    "the later airing records when a clash skips the first");
  cJSON_Delete(upcoming);
}

static void test_no_id_always_records(void) {
  const struct recorded_episodes episodes = {0};
  cJSON *upcoming = grid("{\"uuid\":\"u1\",\"autorec\":\"r\",\"uri\":\"crid://seven.net.au/\","
    "\"start\":10},{\"uuid\":\"u2\",\"autorec\":\"r\",\"uri\":\"crid://seven.net.au/\",\"start\":20},"
    "{\"uuid\":\"u3\",\"autorec\":\"r\",\"start\":30}");
  int recorded = 0;
  for (int i = 0; i < 3; i++) {
    recorded += !recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, i));
  }
  expect(recorded == 3, "no id", "programmes with no episode id all record");
  cJSON_Delete(upcoming);
}

static void test_file_survives_a_save(const char *folder) {
  const char *test = "save";
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "%s/episodes.txt", folder);
  struct recorded_episodes episodes;
  expect(!recorded_episodes_load(path, &episodes) && !episodes.count, test, "no file is empty");
  recorded_episodes_add(&episodes, "a/1", EVENING);
  recorded_episodes_add(&episodes, "a/2 part", EVENING + 60);
  expect(!recorded_episodes_save(path, &episodes) && !episodes.unsaved, test, "saves");
  recorded_episodes_free(&episodes);
  expect(!recorded_episodes_load(path, &episodes), test, "loads");
  expect(episodes.count == 2 && recorded_episodes_has(&episodes, "a/2 part") &&
    episodes.items[1].start == EVENING + 60, test, "both episodes come back");
  recorded_episodes_free(&episodes);
}

static void test_broken_lines_are_left_out(const char *folder) {
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "%s/broken.txt", folder);
  write_text(path, "1800000000 a/1\nnonsense\n1800000000\n\n1800000060 a/2\n18000001");
  struct recorded_episodes episodes;
  expect(!recorded_episodes_load(path, &episodes) && episodes.count == 2, "broken lines",
    "good lines load around broken ones");
  recorded_episodes_free(&episodes);
}

static void test_unreadable_file_is_not_replaced(const char *folder) {
  struct recorded_episodes episodes;
  expect(recorded_episodes_load(folder, &episodes) != 0, "unreadable",
    "a read error is not an empty list");
}

static void test_half_written_file_is_ignored(const char *folder) {
  char path[PATH_SIZE], half[PATH_SIZE + 8];
  snprintf(path, sizeof path, "%s/power.txt", folder);
  snprintf(half, sizeof half, "%s.new", path);
  write_text(path, "1800000000 a/1\n");
  write_text(half, "18000");
  struct recorded_episodes episodes;
  expect(!recorded_episodes_load(path, &episodes) && episodes.count == 1, "power cut",
    "the last whole file stays in use");
  recorded_episodes_free(&episodes);
}

static void test_abc_ids(void) {
  const char *test = "ABC id";
  char id[RECORDED_EPISODE_ID_SIZE];
  char other[RECORDED_EPISODE_ID_SIZE];
  expect(recorded_episodes_id("crid://DO2551V001S00", id, sizeof id) &&
    !strcmp(id, "DO2551V001S00"), test, "an id with no slash is an id");
  expect(!recorded_episodes_id("crid://", id, sizeof id), test, "nothing is no id");
  expect(recorded_episodes_match_id("crid://a/1", "", "", id, sizeof id) && !strcmp(id, "a/1"),
    test, "an id with a slash needs no text");
  recorded_episodes_match_id("crid://DO1", "ab", "c", id, sizeof id);
  recorded_episodes_match_id("crid://DO1", "a", "bc", other, sizeof other);
  expect(id[0] && other[0] && strcmp(id, other), test, "title and episode text stay apart");
  char longest[RECORDED_EPISODE_ID_SIZE + 8] = "crid://";
  memset(longest + 7, 'x', RECORDED_EPISODE_ID_SIZE - 2);
  longest[7 + RECORDED_EPISODE_ID_SIZE - 2] = 0;
  expect(!recorded_episodes_match_id(longest, "a", "b", id, sizeof id) && !id[0], test,
    "an id with no room for its text is no id");
}

static void test_abc_episode_records_once(void) {
  const char *test = "ABC repeat";
  struct recorded_episodes episodes = {0};
  cJSON *finished = grid("{\"uri\":\"crid://ZW1S00\",\"disp_title\":\"QI\",\"disp_subtitle\":\"One\","
    "\"filename\":\"/a.ts\",\"start\":%lld,\"stop\":%lld}", EVENING, EVENING + HALF_HOUR);
  measured = (struct recorded_span){EVENING - 120, EVENING + HALF_HOUR + 600};
  measurable = 1;
  expect(recorded_episodes_note_finished(&episodes, finished, measure) == 1, test, "is noted");
  cJSON *upcoming = grid(ABC_ENTRY("QI", "One"));
  expect(recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 0)), test, "is skipped");
  expect(recorded_episodes_is_rerun(&episodes, entry_at(upcoming, 0)), test, "stops if it started");
  cJSON_Delete(upcoming);
  cJSON_Delete(finished);
  recorded_episodes_free(&episodes);
}

static void test_ambiguous_ids_record(void) {
  const char *test = "ambiguous id";
  const char *entries[] = {ABC_ENTRY("QI", "Two"), ABC_ENTRY("Rage", "One"), ABC_ENTRY("QI", ""),
    ABC_ENTRY("", "One")};
  struct recorded_episodes episodes = {0};
  char id[RECORDED_EPISODE_ID_SIZE];
  recorded_episodes_match_id("crid://ZW1S00", "QI", "One", id, sizeof id);
  recorded_episodes_add(&episodes, id, EVENING);
  for (size_t i = 0; i < sizeof entries / sizeof entries[0]; i++) {
    cJSON *upcoming = grid("%s,%s", ABC_ENTRY("QI", "One"), entries[i]);
    expect(!recorded_episodes_is_repeat(&episodes, upcoming, entry_at(upcoming, 1)), test,
      "the same id with other or missing text records");
    cJSON_Delete(upcoming);
  }
  recorded_episodes_free(&episodes);
}

static void test_saved_abc_week(void) {
  const char *test = "saved ABC week";
  static char ids[ABC_LIMIT][RECORDED_EPISODE_ID_SIZE];
  static char texts[ABC_LIMIT][20];
  FILE *file = fopen(ABC_WEEK, "r");
  expect(file != NULL, test, "the fixture opens");
  if (!file) return;
  char line[256];
  int count = 0;
  while (count < ABC_LIMIT && fgets(line, sizeof line, file)) {
    char uri[96];
    if (sscanf(line, "%*[^\t]\t%*[^\t]\t%95[^\t]\t%16s", uri, texts[count]) != 2) continue;
    expect(recorded_episodes_id(uri, ids[count], sizeof ids[count]), test, "every airing has an id");
    count++;
  }
  fclose(file);
  expect(count > ABC_AIRINGS_WANTED, test, "the whole week is there");
  int repeats = 0;
  for (int i = 0; i < count; i++) {
    for (int j = i + 1; j < count; j++) {
      if (strcmp(ids[i], ids[j])) continue;
      repeats++;
      expect(!strcmp(texts[i], texts[j]), test, "one id names one programme and one episode");
    }
  }
  expect(repeats > 0, test, "the week has repeats");
}

static void test_damaged_recording_lets_a_repeat_record(void) {
  const char *test = "damaged";
  struct recorded_episodes episodes = {0};
  note(&episodes, EVENING, 5000);
  expect(!recorded_episodes_has(&episodes, "a/1"), test, "it is not in the recorded list");
  expect(!repeat_at(&episodes, EVENING + HALF_HOUR), test, "the next airing records");
  expect(repeat_at(&episodes, EVENING), test, "the same airing does not record again");
  expect(repeat_at(&episodes, EVENING + 900), test, "nor an SD airing that runs beside it");
  recorded_episodes_free(&episodes);
}

static void test_damaged_attempts_stop_at_the_limit(void) {
  const char *test = "attempts";
  struct recorded_episodes episodes = {0};
  int recordings = 0;
  for (int airing = 0; airing < 20; airing++) {
    const int64_t start = EVENING + airing * HALF_HOUR;
    if (repeat_at(&episodes, start)) continue;
    recordings++;
    for (int check = 0; check < 4; check++) note(&episodes, start, 5000);
  }
  expect(recordings == DAMAGED_ATTEMPTS_LIMIT, test, "twenty bad airings record three times");
  recorded_episodes_free(&episodes);
}

static void test_whole_recording_replaces_a_damaged_one(void) {
  const char *test = "replacement";
  struct recorded_episodes episodes = {0};
  note(&episodes, EVENING, 5000);
  note(&episodes, EVENING + HALF_HOUR, 6);
  expect(recorded_episodes_has(&episodes, "a/1") && episodes.count == 1, test, "it is recorded");
  note(&episodes, EVENING, 5000);
  expect(repeat_at(&episodes, EVENING + 2 * HALF_HOUR), test,
    "the damaged file still on the disk changes nothing");
  recorded_episodes_free(&episodes);
}

static void test_damaged_recording_with_no_readable_length(void) {
  const char *test = "damaged and unmeasured";
  struct recorded_episodes episodes = {0};
  cJSON *finished = finished_with(EVENING, 5000);
  measurable = 0;
  expect(recorded_episodes_note_finished(&episodes, finished, measure) == 1 &&
    episodes.items[0].damaged_attempts == 1, test, "it counts as an attempt");
  cJSON_Delete(finished);
  recorded_episodes_free(&episodes);
}

static void test_damaged_lines_survive_a_save(const char *folder) {
  const char *test = "save damaged";
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "%s/damaged.txt", folder);
  struct recorded_episodes episodes = {0};
  recorded_episodes_add(&episodes, "a/1", EVENING);
  recorded_episodes_add_damaged(&episodes, "a/2 part", EVENING, EVENING + HALF_HOUR);
  recorded_episodes_add_damaged(&episodes, "a/2 part", EVENING + HALF_HOUR, EVENING + 3600);
  expect(!recorded_episodes_save(path, &episodes), test, "saves");
  recorded_episodes_free(&episodes);
  expect(!recorded_episodes_load(path, &episodes) && episodes.count == 2, test, "loads");
  const struct recorded_episode *damaged = &episodes.items[1];
  expect(damaged->damaged_attempts == 2 && damaged->damaged_until == EVENING + 3600 &&
    damaged->start == EVENING + HALF_HOUR && !strcmp(damaged->id, "a/2 part"), test,
    "the attempts come back");
  expect(recorded_episodes_has(&episodes, "a/1") && !recorded_episodes_has(&episodes, "a/2 part"),
    test, "only the whole one is recorded");
  recorded_episodes_free(&episodes);
}

static void note(struct recorded_episodes *episodes, int64_t start, int errors) {
  cJSON *finished = finished_with(start, errors);
  measured = (struct recorded_span){start - 120, start + HALF_HOUR + 600};
  measurable = 1;
  recorded_episodes_note_finished(episodes, finished, measure);
  cJSON_Delete(finished);
}

static cJSON *finished_with(int64_t start, int errors) {
  return grid("{\"uri\":\"crid://a/1\",\"filename\":\"/a.ts\",\"start\":%lld,\"stop\":%lld,"
    "\"data_errors\":%d}", start, start + HALF_HOUR, errors);
}

static int repeat_at(const struct recorded_episodes *episodes, int64_t start) {
  cJSON *upcoming = grid("{\"uuid\":\"u1\",\"autorec\":\"r\",\"uri\":\"crid://a/1\","
    "\"start\":%lld}", start);
  const int repeat = recorded_episodes_is_repeat(episodes, upcoming, entry_at(upcoming, 0));
  cJSON_Delete(upcoming);
  return repeat;
}

static void test_oldest_episodes_go_at_the_limit(void) {
  const char *test = "limit";
  struct recorded_episodes episodes = {0};
  char id[32];
  for (int i = 0; i <= RECORDED_EPISODES_LIMIT; i++) {
    snprintf(id, sizeof id, "a/%d", i);
    recorded_episodes_add(&episodes, id, EVENING + i);
  }
  expect(episodes.count == RECORDED_EPISODES_LIMIT, test, "the list stops growing");
  expect(!recorded_episodes_has(&episodes, "a/0") && recorded_episodes_has(&episodes, "a/1") &&
    recorded_episodes_has(&episodes, id), test, "only the oldest goes");
  recorded_episodes_free(&episodes);
}

static cJSON *grid(const char *format, ...) {
  char entries[JSON_SIZE];
  char text[JSON_SIZE + 32];
  va_list values;
  va_start(values, format);
  vsnprintf(entries, sizeof entries, format, values);
  va_end(values);
  snprintf(text, sizeof text, "{\"entries\":[%s]}", entries);
  return cJSON_Parse(text);
}

static const cJSON *entry_at(const cJSON *entries, int index) {
  return cJSON_GetArrayItem(cJSON_GetObjectItem(entries, "entries"), index);
}

static int measure(const char *filename, struct recorded_span *span) {
  (void)filename;
  *span = measured;
  return measurable;
}

static void write_text(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "keep_newest.h"
#include "recording_rules.h"

#define DAY 86400
#define EVENING 1800000000

static int failures;

static void test_started_programme_gets_no_start_padding(void);
static void test_padding_outside_the_range_falls_back(void);
static void test_steps_wrap_through_the_choices(void);
static void test_odd_values_step_to_the_next_choice(void);
static void test_keep_reads_from_the_comment(void);
static void test_keep_writes_into_the_comment(void);
static void test_watch_rules_are_marked(void);
static void test_channels_read_from_the_comment(void);
static void test_channels_write_into_the_comment(void);
static void test_channels_allow_by_definition(void);
static void test_series_skip_recorded_episodes_unless_marked(void);
static void test_padding_summary_is_short(void);
static void test_keep_deletes_only_older_finished_episodes(void);
static void test_keep_spares_partly_watched_and_playing(void);
static void test_keep_spares_protected(void);
static void test_keep_all_deletes_nothing(void);
static void test_keep_ignores_other_series_and_one_offs(void);
static void test_keep_waits_for_a_new_finish(void);
static void test_plan_uses_the_series_or_default_count(void);
static void test_plan_spares_a_paused_series(void);
static struct ui_recording recording(const char *uuid, const char *series, int days_ago);
static struct keep_episode episode(const char *uuid, const char *series, int days_ago);
static void joined(const char (*uuids)[UI_TEXT], int count, char *out, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_started_programme_gets_no_start_padding();
  test_padding_outside_the_range_falls_back();
  test_steps_wrap_through_the_choices();
  test_odd_values_step_to_the_next_choice();
  test_keep_reads_from_the_comment();
  test_keep_writes_into_the_comment();
  test_watch_rules_are_marked();
  test_channels_read_from_the_comment();
  test_channels_write_into_the_comment();
  test_channels_allow_by_definition();
  test_series_skip_recorded_episodes_unless_marked();
  test_padding_summary_is_short();
  test_keep_deletes_only_older_finished_episodes();
  test_keep_spares_partly_watched_and_playing();
  test_keep_spares_protected();
  test_keep_all_deletes_nothing();
  test_keep_ignores_other_series_and_one_offs();
  test_keep_waits_for_a_new_finish();
  test_plan_uses_the_series_or_default_count();
  test_plan_spares_a_paused_series();
  if (failures) {
    fprintf(stderr, "recording_rules_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("recording_rules_test: ok\n");
  return 0;
}

static void test_started_programme_gets_no_start_padding(void) {
  expect(recording_rules_start_early(EVENING + 60, EVENING, 5) == 5, "start padding",
    "a later programme keeps it");
  expect(recording_rules_start_early(EVENING, EVENING, 5) == 0, "start padding",
    "a programme starting now gets none");
  expect(recording_rules_start_early(EVENING - 600, EVENING, 5) == 0, "start padding",
    "a programme on now gets none");
  expect(recording_rules_start_early(EVENING + 60, EVENING, -3) == 0, "start padding",
    "a negative wish is none");
}

static void test_padding_outside_the_range_falls_back(void) {
  expect(recording_rules_padding(0, 7) == 0, "padding range", "zero is allowed");
  expect(recording_rules_padding(240, 7) == 240, "padding range", "four hours is allowed");
  expect(recording_rules_padding(241, 7) == 7, "padding range", "more falls back");
  expect(recording_rules_padding(-1, 7) == 7, "padding range", "negative falls back");
  expect(recording_rules_keep(10, -1) == 10, "keep range", "ten is allowed");
  expect(recording_rules_keep(1000, -1) == -1, "keep range", "a thousand falls back");
}

static void test_steps_wrap_through_the_choices(void) {
  expect(recording_rules_step(RECORDING_RULE_START_EARLY, 2, 1) == 5, "steps", "2 then 5");
  expect(recording_rules_step(RECORDING_RULE_START_EARLY, 15, 1) == 0, "steps", "15 wraps to 0");
  expect(recording_rules_step(RECORDING_RULE_START_EARLY, 0, -1) == 15, "steps", "0 back to 15");
  expect(recording_rules_step(RECORDING_RULE_FINISH_LATE, 10, 1) == 15, "steps", "10 then 15");
  expect(recording_rules_step(RECORDING_RULE_FINISH_LATE, 60, 1) == 0, "steps", "60 wraps");
  expect(recording_rules_step(RECORDING_RULE_KEEP, 0, 1) == 3, "steps", "all then 3");
  expect(recording_rules_step(RECORDING_RULE_KEEP, 10, 1) == 0, "steps", "10 then all");
  expect(recording_rules_choice_count(RECORDING_RULE_KEEP) == 4, "steps", "four keep choices");
}

static void test_odd_values_step_to_the_next_choice(void) {
  expect(recording_rules_step(RECORDING_RULE_START_EARLY, 3, 1) == 5, "odd value", "3 up to 5");
  expect(recording_rules_step(RECORDING_RULE_START_EARLY, 3, -1) == 2, "odd value", "3 down to 2");
  expect(recording_rules_step(RECORDING_RULE_FINISH_LATE, 90, 1) == 0, "odd value", "90 wraps");
  expect(recording_rules_step(RECORDING_RULE_KEEP, 4, 1) == 5, "odd value", "4 up to 5");
}

static void test_keep_reads_from_the_comment(void) {
  expect(recording_rules_keep_of("freetvbox keep 5") == 5, "keep comment", "reads five");
  expect(recording_rules_keep_of("freetvbox keep 0") == 0, "keep comment", "reads all");
  expect(recording_rules_keep_of("freetvbox") == RECORDING_RULES_KEEP_DEFAULT, "keep comment",
    "no mark uses the default");
  expect(recording_rules_keep_of("Fetch rank 2 keep x") == RECORDING_RULES_KEEP_DEFAULT,
    "keep comment", "a mark without digits uses the default");
  expect(recording_rules_keep_of(NULL) == RECORDING_RULES_KEEP_DEFAULT, "keep comment",
    "no comment uses the default");
}

static void test_keep_writes_into_the_comment(void) {
  char out[128];
  recording_rules_comment_with_keep("freetvbox", 5, out, sizeof out);
  expect(!strcmp(out, "freetvbox keep 5"), "keep write", "appends the mark");
  recording_rules_comment_with_keep("freetvbox keep 5", 10, out, sizeof out);
  expect(!strcmp(out, "freetvbox keep 10"), "keep write", "replaces the mark");
  recording_rules_comment_with_keep("Fetch rank 2 keep 3 extra", 5, out, sizeof out);
  expect(!strcmp(out, "Fetch rank 2 extra keep 5"), "keep write", "keeps the other text");
  recording_rules_comment_with_keep("freetvbox keep 5", RECORDING_RULES_KEEP_DEFAULT, out,
    sizeof out);
  expect(!strcmp(out, "freetvbox"), "keep write", "the default removes the mark");
  recording_rules_comment_with_keep("", 3, out, sizeof out);
  expect(!strcmp(out, "freetvbox keep 3"), "keep write", "an empty comment gets a base");
  expect(recording_rules_keep_of(out) == 3, "keep write", "reads back");
}

static void test_watch_rules_are_marked(void) {
  expect(recording_rules_is_watch("freetvbox watch"), "watch", "the watch comment");
  expect(recording_rules_is_watch("freetvbox watch keep 3"), "watch", "with a keep mark");
  expect(!recording_rules_is_watch("freetvbox"), "watch", "a series rule");
  expect(!recording_rules_is_watch(NULL), "watch", "no comment");
  expect(recording_rules_is_words("freetvbox watch words channels hd keep 3"), "watch",
    "a word rule with other marks");
  expect(!recording_rules_is_words("freetvbox watch channels hd"), "watch", "a show rule");
  expect(recording_rules_is_watch(RECORDING_RULES_WATCH_WORDS_COMMENT), "watch",
    "a word rule is on the Watchlist");
}

static void test_channels_read_from_the_comment(void) {
  expect(recording_rules_channels_of("freetvbox watch channels hd") == RECORDING_CHANNELS_HD,
    "channels read", "HD only");
  expect(recording_rules_channels_of("freetvbox watch channels sd keep 3") ==
    RECORDING_CHANNELS_SD, "channels read", "SD only before a keep mark");
  expect(recording_rules_channels_of("freetvbox watch") == RECORDING_CHANNELS_BOTH,
    "channels read", "no mark is both");
  expect(recording_rules_channels_of("freetvbox watch channels hdx") == RECORDING_CHANNELS_BOTH,
    "channels read", "an unknown word is both");
  expect(recording_rules_channels_of(NULL) == RECORDING_CHANNELS_BOTH, "channels read",
    "no comment is both");
}

static void test_channels_write_into_the_comment(void) {
  char out[128];
  recording_rules_comment_with_channels("freetvbox watch", RECORDING_CHANNELS_HD, out, sizeof out);
  expect(!strcmp(out, "freetvbox watch channels hd"), "channels write", "appends the mark");
  recording_rules_comment_with_channels("freetvbox watch channels hd keep 5",
    RECORDING_CHANNELS_SD, out, sizeof out);
  expect(!strcmp(out, "freetvbox watch keep 5 channels sd"), "channels write",
    "replaces the mark and keeps the keep mark");
  expect(recording_rules_keep_of(out) == 5, "channels write", "the keep mark still reads");
  recording_rules_comment_with_channels("freetvbox watch channels sd", RECORDING_CHANNELS_BOTH,
    out, sizeof out);
  expect(!strcmp(out, "freetvbox watch"), "channels write", "both removes the mark");
  recording_rules_comment_with_channels("", RECORDING_CHANNELS_HD, out, sizeof out);
  expect(recording_rules_is_watch(out) && recording_rules_channels_of(out) == RECORDING_CHANNELS_HD,
    "channels write", "an empty comment gets the watch base");
  expect(!strcmp(recording_rules_channels_name(RECORDING_CHANNELS_SD), "sd"), "channels write",
    "the name of SD only");
  expect(recording_rules_channels_named("hd", -1) == RECORDING_CHANNELS_HD, "channels write",
    "reads the name of HD only");
  expect(recording_rules_channels_named("4k", -1) == -1, "channels write",
    "an unknown name falls back");
  char *empty = calloc(1, 1);
  expect(recording_rules_channels_named(empty, -1) == -1, "channels write",
    "an empty name falls back");
  free(empty);
}

static void test_channels_allow_by_definition(void) {
  expect(recording_rules_channels_allow(RECORDING_CHANNELS_HD, 1, 0), "channels allow", "HD on HD");
  expect(!recording_rules_channels_allow(RECORDING_CHANNELS_HD, 0, 1), "channels allow",
    "HD refuses SD");
  expect(recording_rules_channels_allow(RECORDING_CHANNELS_HD, 0, 0), "channels allow",
    "an unknown channel passes");
  expect(!recording_rules_channels_allow(RECORDING_CHANNELS_SD, 1, 0), "channels allow",
    "SD refuses HD");
  expect(recording_rules_channels_allow(RECORDING_CHANNELS_BOTH, 0, 1), "channels allow",
    "both allows SD");
}

static void test_series_skip_recorded_episodes_unless_marked(void) {
  const char *test = "skip recorded";
  char out[128];
  expect(recording_rules_skips_recorded("freetvbox keep 5"), test, "an existing series skips");
  expect(recording_rules_skips_recorded(NULL), test, "no comment skips");
  expect(recording_rules_skips_recorded("freetvbox repeatsfoo"), test, "part of a word is no mark");
  recording_rules_comment_with_skip("freetvbox watch channels hd keep 5", 0, out, sizeof out);
  expect(!strcmp(out, "freetvbox watch channels hd keep 5 repeats"), test, "Off adds the mark");
  expect(!recording_rules_skips_recorded(out), test, "the mark reads as Off");
  expect(recording_rules_keep_of(out) == 5, test, "Episodes to keep stays");
  expect(recording_rules_channels_of(out) == RECORDING_CHANNELS_HD, test, "Channels stays");
  char kept[128];
  recording_rules_comment_with_keep(out, 10, kept, sizeof kept);
  expect(!recording_rules_skips_recorded(kept), test, "a new keep count leaves Off alone");
  recording_rules_comment_with_channels(kept, RECORDING_CHANNELS_SD, out, sizeof out);
  expect(!recording_rules_skips_recorded(out) && recording_rules_keep_of(out) == 10, test,
    "new channels leave Off alone");
  recording_rules_comment_with_skip(out, 1, kept, sizeof kept);
  expect(!strcmp(kept, "freetvbox watch keep 10 channels sd"), test, "On removes the mark");
}

static void test_padding_summary_is_short(void) {
  char out[64];
  recording_rules_padding_summary(2, 10, out, sizeof out);
  expect(!strcmp(out, "\xe2\x88\x92" "2 min, +10 min"), "padding summary", "both values");
  recording_rules_padding_summary(0, 10, out, sizeof out);
  expect(!strcmp(out, "+10 min"), "padding summary", "finish late only");
  recording_rules_padding_summary(5, 0, out, sizeof out);
  expect(!strcmp(out, "\xe2\x88\x92" "5 min"), "padding summary", "start early only");
  recording_rules_padding_summary(0, 0, out, sizeof out);
  expect(!out[0], "padding summary", "nothing when both are 0");
}

static void test_keep_deletes_only_older_finished_episodes(void) {
  const struct keep_episode episodes[] = {
    episode("e3", "s", 3), episode("e1", "s", 1), episode("e5", "s", 5), episode("e2", "s", 2),
    episode("e4", "s", 4),
  };
  char out[8][UI_TEXT];
  char text[128];
  const int count = keep_newest_choose(episodes, 5, "s", 3, out, 8);
  joined((const char (*)[UI_TEXT])out, count, text, sizeof text);
  expect(!strcmp(text, "e4,e5"), "keep newest", "keeps the three newest and deletes the rest");
  expect(keep_newest_choose(episodes, 5, "s", 5, out, 8) == 0, "keep newest",
    "nothing goes when the count fits");
  expect(keep_newest_choose(episodes, 5, "s", 3, out, 1) == 1, "keep newest",
    "stops at the limit");
}

static void test_keep_spares_partly_watched_and_playing(void) {
  struct keep_episode episodes[] = {
    episode("now", "s", 0), episode("e1", "s", 1), episode("e2", "s", 2), episode("e3", "s", 3),
    episode("e4", "s", 4),
  };
  episodes[0].recording_now = 1;
  episodes[2].partly_watched = 1;
  episodes[3].playing = 1;
  char out[8][UI_TEXT];
  char text[128];
  const int count = keep_newest_choose(episodes, 5, "s", 1, out, 8);
  joined((const char (*)[UI_TEXT])out, count, text, sizeof text);
  expect(!strcmp(text, "e4"), "keep spares",
    "the recording in progress does not count, partly watched and playing stay");
}

static void test_keep_spares_protected(void) {
  struct keep_episode episodes[] = {
    episode("e1", "s", 1), episode("e2", "s", 2), episode("e3", "s", 3),
  };
  char out[8][UI_TEXT];
  expect(keep_newest_choose(episodes, 3, "s", 1, out, 8) == 2, "keep protected",
    "two go when none is protected");
  episodes[0].protected = 1;
  episodes[1].protected = 1;
  episodes[2].protected = 1;
  expect(keep_newest_choose(episodes, 3, "s", 1, out, 8) == 0, "keep protected",
    "protected episodes stay past the count");
}

static void test_keep_all_deletes_nothing(void) {
  const struct keep_episode episodes[] = {episode("e1", "s", 1), episode("e2", "s", 2)};
  char out[4][UI_TEXT];
  expect(keep_newest_choose(episodes, 2, "s", 0, out, 4) == 0, "keep all", "zero keeps all");
  expect(keep_newest_choose(episodes, 2, "s", -1, out, 4) == 0, "keep all", "default is not -1");
}

static void test_keep_ignores_other_series_and_one_offs(void) {
  const struct keep_episode episodes[] = {
    episode("a1", "s", 1), episode("b1", "t", 2), episode("one", "", 3), episode("a2", "s", 4),
  };
  char out[4][UI_TEXT];
  char text[128];
  const int count = keep_newest_choose(episodes, 4, "s", 1, out, 4);
  joined((const char (*)[UI_TEXT])out, count, text, sizeof text);
  expect(!strcmp(text, "a2"), "keep scope", "only the series' own older episode goes");
  expect(keep_newest_choose(episodes, 4, "", 1, out, 4) == 0, "keep scope",
    "one-offs never go");
}

static void test_keep_waits_for_a_new_finish(void) {
  struct keep_newest_seen seen = {0};
  struct keep_episode episodes[] = {episode("e2", "s", 2), episode("e3", "s", 3)};
  expect(!keep_newest_due(&seen, episodes, 2, "s"), "keep trigger",
    "the first look only remembers");
  expect(!keep_newest_due(&seen, episodes, 2, "s"), "keep trigger",
    "nothing new is not due");
  episodes[0] = episode("e1", "s", 1);
  episodes[0].recording_now = 1;
  episodes[0].start = EVENING;
  expect(!keep_newest_due(&seen, episodes, 2, "s"), "keep trigger",
    "an episode still recording is not due");
  episodes[0].recording_now = 0;
  expect(keep_newest_due(&seen, episodes, 2, "s"), "keep trigger",
    "a newly finished episode is due");
  expect(!keep_newest_due(&seen, episodes, 2, "s"), "keep trigger", "and only once");
}

static void test_plan_uses_the_series_or_default_count(void) {
  struct ui_recording recordings[] = {
    recording("a1", "own", 1), recording("a2", "own", 2), recording("a3", "own", 3),
    recording("b1", "plain", 1), recording("b2", "plain", 2), recording("b3", "plain", 3),
    recording("b4", "plain", 4),
  };
  struct ui_series_rule series[2] = {0};
  snprintf(series[0].uuid, sizeof series[0].uuid, "own");
  series[0].keep = 2;
  snprintf(series[1].uuid, sizeof series[1].uuid, "plain");
  series[1].keep = UI_KEEP_DEFAULT;
  struct keep_newest_inputs inputs = {recordings, 7, series, 2, 3, "b4"};
  struct keep_newest_seen seen = {0};
  char out[8][UI_TEXT];
  char text[128];
  expect(keep_newest_plan(&seen, &inputs, out, 8) == 0, "plan", "the first look deletes nothing");
  recordings[0].start_time += 3600;
  recordings[3].start_time += 3600;
  recordings[4].position_seconds = 300;
  const int count = keep_newest_plan(&seen, &inputs, out, 8);
  joined((const char (*)[UI_TEXT])out, count, text, sizeof text);
  expect(!strcmp(text, "a3"), "plan",
    "keeps two of its own, three by default, spares partly watched and playing");
  inputs.playing_uuid = "";
  recordings[3].start_time += 3600;
  const int again = keep_newest_plan(&seen, &inputs, out, 8);
  joined((const char (*)[UI_TEXT])out, again, text, sizeof text);
  expect(!strcmp(text, "b4"), "plan", "the next finish deletes what stopped playing");
}

static void test_plan_spares_a_paused_series(void) {
  struct ui_recording recordings[] = {
    recording("a1", "own", 1), recording("a2", "own", 2), recording("a3", "own", 3),
  };
  struct ui_series_rule series[1] = {0};
  snprintf(series[0].uuid, sizeof series[0].uuid, "own");
  series[0].keep = 1;
  struct keep_newest_inputs inputs = {recordings, 3, series, 1, 3, ""};
  struct keep_newest_seen seen = {0};
  char out[8][UI_TEXT];
  keep_newest_plan(&seen, &inputs, out, 8);
  recordings[0].start_time += 3600;
  series[0].paused = 1;
  expect(keep_newest_plan(&seen, &inputs, out, 8) == 0, "paused plan",
    "a paused series loses no episodes");
  series[0].paused = 0;
  recordings[0].start_time += 3600;
  expect(keep_newest_plan(&seen, &inputs, out, 8) == 2, "paused plan",
    "a resumed series keeps its limit again");
}

static struct ui_recording recording(const char *uuid, const char *series, int days_ago) {
  struct ui_recording made = {0};
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  snprintf(made.series, sizeof made.series, "%s", series);
  made.start_time = (int64_t)EVENING - (int64_t)days_ago * DAY;
  return made;
}

static struct keep_episode episode(const char *uuid, const char *series, int days_ago) {
  struct keep_episode made = {0};
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  snprintf(made.series, sizeof made.series, "%s", series);
  made.start = (int64_t)EVENING - (int64_t)days_ago * DAY;
  return made;
}

static void joined(const char (*uuids)[UI_TEXT], int count, char *out, size_t size) {
  size_t used = 0;
  out[0] = 0;
  for (int i = 0; i < count; i++) {
    used += (size_t)snprintf(out + used, size - used, "%s%s", i ? "," : "", uuids[i]);
  }
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}

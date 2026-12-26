#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "favourites.h"
#include "hidden_channels.h"
#include "own_streams.h"
#include "parental.h"

static int failures;
static char path[200];
static char favourites_path[200];
static char hidden_path[200];
static char parental_path[200];
static char damaged_path[220];

static void test_add_and_reload(void);
static void test_numbers_skip_the_aerial(void);
static void test_refusals(void);
static void test_limit(void);
static void test_order(void);
static void test_change(void);
static void test_health(void);
static void test_trial(void);
static void test_hostile_file(void);
static void test_failed_save(void);
static void test_favourites_follow_the_id(void);
static void test_hidden_follow_the_id(void);
static void test_same_address(void);
static void test_block_goes_with_the_stream(void);
static void test_damaged_file(void);
static void test_damaged_entry(void);
static void test_file_without_a_list(void);
static void test_file_that_cannot_be_read(void);
static void mark_all(const char *id);
static int marks_left(const char *id);
static void clear(void);
static enum own_streams_answer add(const char *name, const char *address, int radio, char *id);
static int number_of(const char *id);
static struct ui_channel aerial(int number, const char *name, const char *uuid);
static const struct ui_channel *channel_of(const struct ui_channel *channels, int count,
  const char *uuid);
static void write_text(const char *file, const char *text);
static void read_text(const char *file, char *out, size_t size);
static void expect(int condition, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/own-streams-%d.json", (int)getpid());
  snprintf(favourites_path, sizeof favourites_path, "build/tests/own-favourites-%d.txt",
    (int)getpid());
  snprintf(hidden_path, sizeof hidden_path, "build/tests/own-hidden-%d.txt", (int)getpid());
  snprintf(parental_path, sizeof parental_path, "build/tests/own-parental-%d", (int)getpid());
  snprintf(damaged_path, sizeof damaged_path, "%s" OWN_STREAMS_DAMAGED_ENDING, path);
  test_add_and_reload();
  test_numbers_skip_the_aerial();
  test_refusals();
  test_limit();
  test_order();
  test_change();
  test_health();
  test_trial();
  test_hostile_file();
  test_failed_save();
  test_favourites_follow_the_id();
  test_hidden_follow_the_id();
  test_same_address();
  test_block_goes_with_the_stream();
  test_damaged_file();
  test_damaged_entry();
  test_file_without_a_list();
  test_file_that_cannot_be_read();
  unlink(path);
  unlink(damaged_path);
  unlink(parental_path);
  unlink(favourites_path);
  unlink(hidden_path);
  if (failures) return 1;
  printf("own_streams_test: ok\n");
  return 0;
}

static void test_add_and_reload(void) {
  clear();
  char radio[UI_CHANNEL_UUID_SIZE];
  char tv[UI_CHANNEL_UUID_SIZE];
  expect(add(" Harbour\n FM ", "http://a.example/live.mp3", 1, radio) == OWN_STREAMS_OK, "radio");
  expect(add("Harbour TV", "https://a.example/tv.m3u8", 0, tv) == OWN_STREAMS_OK, "TV");
  expect(own_stream_id_good(radio) && strcmp(radio, tv), "each stream has its own id");
  own_streams_load(path);
  struct own_stream stream;
  expect(own_streams_find(radio, &stream) && !strcmp(stream.name, "Harbour FM") &&
    stream.radio && !strcmp(stream.address, "http://a.example/live.mp3"), "the file keeps it");
  struct ui_channel channels[4] = {aerial(2, "ABC TV", "abc")};
  const int count = own_streams_append(channels, 1, 4);
  expect(count == 3 && channels[1].number == 800 && !channels[1].radio &&
    channels[2].number == 900 && channels[2].radio && !channels[2].service[0],
    "TV from 800, then radio from 900, after the aerial");
}

static void test_numbers_skip_the_aerial(void) {
  clear();
  char first[UI_CHANNEL_UUID_SIZE];
  char second[UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 0, first);
  add("Two", "http://a.example/2", 0, second);
  struct ui_channel channels[5] = {aerial(801, "Local", "x"), aerial(800, "Other", "y")};
  own_streams_append(channels, 2, 5);
  expect(number_of(first) == 802 && number_of(second) == 803, "numbers of the aerial are skipped");
  struct ui_channel full[2] = {aerial(1, "A", "a"), aerial(2, "B", "b")};
  expect(own_streams_append(full, 2, 2) == 2, "a full list stays inside its room");
  char third[UI_CHANNEL_UUID_SIZE];
  expect(add("Three", "http://a.example/3", 0, third) == OWN_STREAMS_FULL,
    "a stream that the TV has no row for is refused");
  own_streams_append(channels, 2, 5);
  expect(add("Three", "http://a.example/3", 0, third) == OWN_STREAMS_OK, "with room it fits");
}

static void test_refusals(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE] = "";
  char other[UI_CHANNEL_UUID_SIZE] = "";
  expect(add("Router", "http://192.168.1.1/", 1, id) == OWN_STREAMS_BAD_ADDRESS, "home address");
  expect(add("\x01\x02", "http://a.example/1", 1, id) == OWN_STREAMS_BAD_NAME, "empty name");
  add("One", "http://a.example/1", 1, id);
  expect(add("Again", "http://a.example/1", 1, other) == OWN_STREAMS_KNOWN && !strcmp(id, other),
    "the same address twice");
  expect(own_streams_remove("stream-0000000000000000") == OWN_STREAMS_NOT_FOUND, "unknown id");
}

static void test_limit(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE];
  int fitted = 0;
  for (int i = 0; i < OWN_STREAMS_LIMIT; i++) {
    char address[64];
    snprintf(address, sizeof address, "http://a.example/%d", i);
    fitted += add("Station", address, 1, id) == OWN_STREAMS_OK;
  }
  expect(fitted == 100, "100 streams fit");
  expect(add("One more", "http://a.example/more", 1, id) == OWN_STREAMS_FULL, "101 do not");
}

static void test_order(void) {
  clear();
  char ids[3][UI_CHANNEL_UUID_SIZE];
  char tv[UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, ids[0]);
  add("TV", "http://a.example/tv", 0, tv);
  add("Two", "http://a.example/2", 1, ids[1]);
  add("Three", "http://a.example/3", 1, ids[2]);
  char wanted[3][UI_CHANNEL_UUID_SIZE];
  for (int i = 0; i < 3; i++) snprintf(wanted[i], sizeof wanted[i], "%s", ids[2 - i]);
  const char (*order)[UI_CHANNEL_UUID_SIZE] = (const char (*)[UI_CHANNEL_UUID_SIZE])wanted;
  expect(own_streams_order(1, order, 3) == OWN_STREAMS_OK, "a new order");
  struct ui_channel channels[8];
  own_streams_append(channels, 0, 8);
  expect(number_of(ids[2]) == 900 && number_of(ids[0]) == 902 && number_of(tv) == 800,
    "radio numbers change, TV numbers stay");
  expect(own_streams_order(1, order, 2) == OWN_STREAMS_BAD_ORDER, "a short order");
  snprintf(wanted[1], sizeof wanted[1], "%s", wanted[0]);
  expect(own_streams_order(1, order, 3) == OWN_STREAMS_BAD_ORDER, "a stream twice");
  snprintf(wanted[1], sizeof wanted[1], "%s", tv);
  expect(own_streams_order(1, order, 3) == OWN_STREAMS_BAD_ORDER, "a TV stream among radio");
}

static void test_change(void) {
  clear();
  char one[UI_CHANNEL_UUID_SIZE];
  char two[UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, one);
  add("Two", "http://a.example/2", 1, two);
  own_streams_note_plays(one, OWN_STREAM_RADIO, 1000);
  struct own_stream stream;
  expect(own_streams_change(one, "Uno", NULL) == OWN_STREAMS_OK && own_streams_find(one, &stream) &&
    !strcmp(stream.name, "Uno") && stream.health == OWN_STREAM_PLAYS, "a name keeps the check");
  expect(own_streams_change(one, NULL, "http://a.example/new") == OWN_STREAMS_OK &&
    own_streams_find(one, &stream) && stream.health == OWN_STREAM_UNCHECKED,
    "a new address needs a new check");
  expect(own_streams_change(one, NULL, "http://a.example/2") == OWN_STREAMS_KNOWN,
    "the address of another stream");
  expect(own_streams_change(one, NULL, "file:///etc/passwd") == OWN_STREAMS_BAD_ADDRESS, "a file");
  expect(own_streams_change(one, " ", NULL) == OWN_STREAMS_BAD_NAME, "an empty name");
}

static void test_health(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, id);
  own_streams_note_silent(id, "no_response", "", 2000);
  own_streams_note_silent(id, "video_codec", "vp9", 3000);
  own_streams_load(path);
  struct own_stream stream;
  own_streams_find(id, &stream);
  expect(stream.health == OWN_STREAM_SILENT && stream.silent_since == 2000,
    "the first silent moment stays");
  own_streams_note_plays(id, OWN_STREAM_TV, 4000);
  own_streams_find(id, &stream);
  expect(stream.health == OWN_STREAM_PLAYS && !stream.silent_since && !stream.radio &&
    !stream.refusal[0], "a check that finds a picture makes it a TV channel");
}

static void test_trial(void) {
  clear();
  char trial[UI_CHANNEL_UUID_SIZE];
  char id[UI_CHANNEL_UUID_SIZE];
  const struct own_stream_wish wish = {"Try me", "http://a.example/try", 1};
  expect(own_streams_try(&wish, trial, sizeof trial) == OWN_STREAMS_OK, "a trial");
  struct ui_channel channels[4];
  expect(own_streams_append(channels, 0, 4) == 1, "the TV can play it");
  char text[256];
  read_text(path, text, sizeof text);
  expect(!strstr(text, "Try me"), "the file never holds it");
  expect(!own_streams_end_trial(trial), "it stays while it plays");
  expect(add("Kept", "http://a.example/try", 1, id) == OWN_STREAMS_OK && !strcmp(id, trial),
    "adding it keeps the id, so the TV plays on");
  expect(!own_streams_end_trial("") && own_streams_append(channels, 0, 4) == 1,
    "an added stream is no trial");
  const struct own_stream_wish other = {"Other", "http://a.example/other", 1};
  own_streams_try(&other, trial, sizeof trial);
  expect(own_streams_end_trial("") && own_streams_append(channels, 0, 4) == 1,
    "a trial that ended leaves the list");
}

static void test_hostile_file(void) {
  write_text(path, "{\"streams\":["
    "{\"id\":\"stream-0000000000000001\",\"name\":\"Good\",\"address\":\"http://a.example/1\","
    "\"radio\":true},"
    "{\"id\":\"stream-0000000000000002\",\"name\":\"Home\",\"address\":\"http://10.0.0.1/\","
    "\"radio\":true},"
    "{\"id\":\"../../x\",\"name\":\"Path\",\"address\":\"http://a.example/2\",\"radio\":true},"
    "{\"id\":\"stream-0000000000000001\",\"name\":\"Twin\",\"address\":\"http://a.example/3\","
    "\"radio\":true},"
    "{\"id\":\"stream-0000000000000004\",\"name\":5,\"address\":\"http://a.example/4\","
    "\"radio\":true},7,null,"
    "{\"id\":\"stream-0000000000000005\",\"name\":\"No kind\",\"address\":\"http://a.example/5\"}"
    "]}");
  own_streams_load(path);
  static struct own_stream list[OWN_STREAMS_LIMIT];
  expect(own_streams_copy(list, OWN_STREAMS_LIMIT) == 1 && !strcmp(list[0].name, "Good"),
    "only the good stream of a damaged file");
  write_text(path, "not json");
  own_streams_load(path);
  expect(own_streams_copy(list, OWN_STREAMS_LIMIT) == 0, "a file that is not JSON");
  expect(!own_streams_gone("stream-0000000000000001"),
    "a damaged file never removes favourites");
}

static void test_failed_save(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE];
  own_streams_load("build/tests/no-such-folder/streams.json");
  expect(add("Two", "http://a.example/2", 1, id) == OWN_STREAMS_NOT_SAVED, "a save that fails");
  struct own_stream list[2];
  expect(own_streams_copy(list, 2) == 0, "nothing stays in the list");
}

static void test_favourites_follow_the_id(void) {
  clear();
  char ids[2][UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, ids[0]);
  add("ABC Jazz", "http://a.example/2", 1, ids[1]);
  struct ui_channel channels[4] = {aerial(200, "ABC Jazz", "jazz")};
  int count = own_streams_append(channels, 1, 4);
  write_text(favourites_path, "old-jazz\t201\tABC Jazz\n");
  favourites_load(favourites_path);
  favourites_apply(channels, count);
  expect(channels[0].favourite && !channel_of(channels, count, ids[1])->favourite,
    "an aerial favourite never moves to a stream with the same name");
  favourites_set(channel_of(channels, count, ids[0]), 1);
  char order[2][UI_CHANNEL_UUID_SIZE];
  snprintf(order[0], sizeof order[0], "%s", ids[1]);
  snprintf(order[1], sizeof order[1], "%s", ids[0]);
  own_streams_order(1, (const char (*)[UI_CHANNEL_UUID_SIZE])order, 2);
  count = own_streams_append(channels, 1, 4);
  favourites_apply(channels, count);
  expect(channel_of(channels, count, ids[0])->favourite &&
    !channel_of(channels, count, ids[1])->favourite, "a new order keeps the favourite station");
  own_streams_remove(ids[0]);
  channels[1] = aerial(900, "One", "aerial-one");
  favourites_forget_streams(own_streams_gone);
  favourites_apply(channels, 2);
  char text[256];
  read_text(favourites_path, text, sizeof text);
  expect(!channels[1].favourite && !strstr(text, "stream-"),
    "a deleted stream leaves the favourites and marks no other channel");
}

static void test_hidden_follow_the_id(void) {
  clear();
  char ids[2][UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, ids[0]);
  add("One", "http://a.example/2", 1, ids[1]);
  struct ui_channel channels[4] = {aerial(2, "ABC TV", "abc")};
  int count = own_streams_append(channels, 1, 4);
  write_text(hidden_path, "");
  hidden_channels_load(hidden_path);
  hidden_channels_set(channels, count, ids[0], 1);
  own_streams_remove(ids[0]);
  count = own_streams_append(channels, 1, 4);
  hidden_channels_apply(channels, count);
  expect(!channel_of(channels, count, ids[1])->hidden,
    "a hidden stream never hides another one with its name and number");
  hidden_channels_forget_streams(own_streams_gone);
  char text[256];
  read_text(hidden_path, text, sizeof text);
  expect(!text[0], "a deleted stream leaves the hidden list");
}

static void test_same_address(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE];
  char other[UI_CHANNEL_UUID_SIZE] = "";
  add("One", "http://a.example/tv.m3u8", 0, id);
  expect(add("Copy", "http://a.example/tv.m3u8#2", 0, other) == OWN_STREAMS_KNOWN &&
    !strcmp(other, id), "the part from # does not make another address");
  const struct own_stream_wish trial = {"Try", "http://a.example/tv.m3u8#3", 1};
  expect(own_streams_try(&trial, other, sizeof other) == OWN_STREAMS_OK && !strcmp(other, id),
    "Play on the TV plays the saved stream, with its lock");
  expect(add("Copy", "HTTP://A.Example/tv.m3u8", 0, other) == OWN_STREAMS_KNOWN,
    "large letters in the host do not make another address");
  expect(add("Path", "http://a.example/TV.m3u8", 0, other) == OWN_STREAMS_OK,
    "large letters in the path do");
  expect(add("Two", "http://a.example/tv.m3u8?x=1", 0, other) == OWN_STREAMS_OK,
    "another query is another address");
  expect(own_streams_change(other, NULL, "http://a.example/tv.m3u8#4") == OWN_STREAMS_KNOWN,
    "nor on a change of address");
}

static void test_block_goes_with_the_stream(void) {
  clear();
  char ids[2][UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, ids[0]);
  add("Two", "http://a.example/2", 1, ids[1]);
  unlink(parental_path);
  parental_load(parental_path);
  parental_set_channel_blocked("0123456789abcdef", 1);
  parental_set_channel_blocked(ids[0], 1);
  parental_set_channel_blocked(ids[1], 1);
  expect(!parental_forget_streams(own_streams_gone) && parental_blocked_count() == 3,
    "blocks stay while the streams are in the list");
  own_streams_remove(ids[0]);
  expect(parental_forget_streams(own_streams_gone), "a deleted stream changes the blocks");
  parental_load(parental_path);
  expect(parental_blocked_count() == 2 && !parental_channel_blocked(ids[0]) &&
    parental_channel_blocked(ids[1]) && parental_channel_blocked("0123456789abcdef"),
    "its block goes, and the others stay");
}

static void test_damaged_file(void) {
  clear();
  char ids[5][UI_CHANNEL_UUID_SIZE];
  for (int i = 0; i < 5; i++) {
    char address[60];
    snprintf(address, sizeof address, "http://a.example/%d", i);
    add("One", address, 1, ids[i]);
  }
  mark_all(ids[4]);
  char whole[4096];
  read_text(path, whole, sizeof whole);
  whole[strlen(whole) - 40] = 0;
  write_text(path, whole);
  own_streams_load(path);
  expect(marks_left(ids[4]) == 3, "a damaged file forgets no mark");
  char kept[4096];
  read_text(damaged_path, kept, sizeof kept);
  expect(!strcmp(kept, whole), "the damaged file is kept under another name");
  char added[UI_CHANNEL_UUID_SIZE];
  add("New", "http://b.example/", 1, added);
  expect(marks_left(ids[4]) == 3, "nor does the next change");
  own_streams_load(path);
  read_text(damaged_path, kept, sizeof kept);
  expect(marks_left(ids[4]) == 3 && !strcmp(kept, whole), "nor a restart after it");
  mark_all(added);
  own_streams_remove(added);
  expect(!marks_left(added), "a stream that a person deletes still loses its marks");
}

static void test_damaged_entry(void) {
  clear();
  char good[UI_CHANNEL_UUID_SIZE];
  char lost[UI_CHANNEL_UUID_SIZE];
  add("Good", "http://a.example/1", 1, good);
  add("Lost", "http://a.example/2", 1, lost);
  mark_all(lost);
  char text[4096];
  read_text(path, text, sizeof text);
  char *address = strstr(text, "http://a.example/2");
  if (address) memcpy(address, "gttp", 4);
  write_text(path, text);
  own_streams_load(path);
  own_streams_load(path);
  struct own_stream stream;
  expect(own_streams_find(good, &stream) && !own_streams_find(lost, &stream),
    "the readable streams stay after two restarts");
  expect(marks_left(lost) == 3 && !access(damaged_path, F_OK), "and the damaged one is kept");
}

static void test_file_without_a_list(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, id);
  mark_all(id);
  write_text(path, "[]");
  own_streams_load(path);
  expect(marks_left(id) == 3, "a file without a list forgets nothing");
  clear();
  mark_all(id);
  write_text(path, "{\"streams\":{}}");
  own_streams_load(path);
  expect(marks_left(id) == 3 && !access(damaged_path, F_OK), "nor a list of the wrong kind");
}

static void test_file_that_cannot_be_read(void) {
  clear();
  char id[UI_CHANNEL_UUID_SIZE];
  char added[UI_CHANNEL_UUID_SIZE];
  add("One", "http://a.example/1", 1, id);
  mark_all(id);
  char aside[220];
  snprintf(aside, sizeof aside, "%s.aside", path);
  rename(path, aside);
  mkdir(path, 0700);
  own_streams_load(path);
  expect(marks_left(id) == 3 && access(damaged_path, F_OK),
    "a read that fails moves no file away and forgets nothing");
  rmdir(path);
  rename(aside, path);
  own_streams_load(path);
  struct own_stream stream;
  expect(own_streams_find(id, &stream), "the next start reads the list again");
  rename(path, aside);
  mkdir(path, 0700);
  own_streams_load(path);
  expect(add("New", "http://b.example/", 1, added) == OWN_STREAMS_OK && !access(damaged_path, F_OK)
    && marks_left(id) == 3, "a change after a failed read keeps the unread file first");
  rmdir(damaged_path);
  unlink(aside);
}

static void mark_all(const char *id) {
  char line[80];
  snprintf(line, sizeof line, "%s\t900\tOne\n", id);
  write_text(favourites_path, line);
  favourites_load(favourites_path);
  struct ui_channel channels[] = {aerial(900, "One", id), aerial(2, "ABC TV", "abc")};
  write_text(hidden_path, "");
  hidden_channels_load(hidden_path);
  hidden_channels_set(channels, 2, id, 1);
  unlink(parental_path);
  parental_load(parental_path);
  parental_set_channel_blocked(id, 1);
}

static int marks_left(const char *id) {
  char text[1024];
  favourites_forget_streams(own_streams_gone);
  hidden_channels_forget_streams(own_streams_gone);
  parental_forget_streams(own_streams_gone);
  read_text(favourites_path, text, sizeof text);
  int left = strstr(text, id) != NULL;
  read_text(hidden_path, text, sizeof text);
  left += strstr(text, id) != NULL;
  return left + parental_channel_blocked(id);
}

static void clear(void) {
  unlink(path);
  unlink(damaged_path);
  own_streams_load(path);
  struct ui_channel none[OWN_STREAMS_LIMIT];
  own_streams_append(none, 0, OWN_STREAMS_LIMIT);
}

static enum own_streams_answer add(const char *name, const char *address, int radio, char *id) {
  const struct own_stream_wish wish = {name, address, radio};
  return own_streams_add(&wish, id, UI_CHANNEL_UUID_SIZE);
}

static int number_of(const char *id) {
  struct own_stream stream;
  return own_streams_find(id, &stream) ? stream.number : -1;
}

static struct ui_channel aerial(int number, const char *name, const char *uuid) {
  struct ui_channel made;
  memset(&made, 0, sizeof made);
  made.number = number;
  snprintf(made.name, sizeof made.name, "%s", name);
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  return made;
}

static const struct ui_channel *channel_of(const struct ui_channel *channels, int count,
  const char *uuid) {
  for (int i = 0; i < count; i++) if (!strcmp(channels[i].uuid, uuid)) return &channels[i];
  fprintf(stderr, "own_streams_test: no channel %s\n", uuid);
  exit(1);
}

static void write_text(const char *file, const char *text) {
  FILE *out = fopen(file, "w");
  if (!out) exit(2);
  fputs(text, out);
  fclose(out);
}

static void read_text(const char *file, char *out, size_t size) {
  out[0] = 0;
  FILE *in = fopen(file, "r");
  if (!in) return;
  out[fread(out, 1, size - 1, in)] = 0;
  fclose(in);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "own_streams_test: %s\n", what);
  failures++;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "favourites.h"

static int failures;
static char path[256];

static void test_matches_by_uuid(void);
static void test_matches_by_name_and_number(void);
static void test_matches_by_unique_name(void);
static void test_keeps_unmatched_lines(void);
static void test_adds_and_removes(void);
static void test_skips_malformed_lines(void);
static void test_filter_fallback(void);
static void test_uuid_tier_first(void);
static void test_ranks_follow_file_order(void);
static void test_order_keeps_hidden_slots(void);
static void test_order_rejects_wrong_list(void);
static void test_restarred_goes_last(void);
static void test_sorts_by_number(void);
static void test_replace_sets_list_and_keeps_hidden(void);
static void test_replace_with_none(void);
static void write_file(const char *text);
static void read_file(char *out, size_t size);
static struct ui_channel channel(int number, const char *name, const char *uuid);
static int favourite_numbers(const struct ui_channel *channels, int count, char *out, size_t size);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(path, sizeof path, "build/tests/favourites-%d.txt", (int)getpid());
  test_matches_by_uuid();
  test_matches_by_name_and_number();
  test_matches_by_unique_name();
  test_keeps_unmatched_lines();
  test_adds_and_removes();
  test_skips_malformed_lines();
  test_filter_fallback();
  test_uuid_tier_first();
  test_ranks_follow_file_order();
  test_order_keeps_hidden_slots();
  test_order_rejects_wrong_list();
  test_restarred_goes_last();
  test_sorts_by_number();
  test_replace_sets_list_and_keeps_hidden();
  test_replace_with_none();
  unlink(path);
  if (failures) {
    fprintf(stderr, "favourites_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("favourites_test: ok\n");
  return 0;
}

static void test_matches_by_uuid(void) {
  const char *test = "uuid";
  write_file("aaa\t7\t7 Sydney\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", "bbb"), channel(70, "7 Sydney", "aaa")};
  char numbers[64];
  expect(favourites_apply(channels, 2) == 1, test, "one favourite shown");
  favourite_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "70"), test, "the renumbered channel with the same UUID");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "aaa\t70\t7 Sydney\n"), test, "the file holds the new number");
}

static void test_matches_by_name_and_number(void) {
  const char *test = "name and number";
  write_file("\t10\t10 HD\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(1, "10", "x1"), channel(10, "10 HD", "x10")};
  char numbers[64];
  favourites_apply(channels, 2);
  favourite_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "10"), test, "the empty-UUID line matches 10 HD");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "x10\t10\t10 HD\n"), test, "the file gains the channel UUID");
}

static void test_matches_by_unique_name(void) {
  const char *test = "unique name";
  write_file("old\t31\tSBS2\nold2\t6\t7 Regional\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(32, "SBS2", "s2"), channel(6, "7 Regional HD", "r"),
    channel(60, "7 Regional HD", "r2")};
  char numbers[64];
  expect(favourites_apply(channels, 3) == 1, test, "only SBS2 matches");
  favourite_numbers(channels, 3, numbers, sizeof numbers);
  expect(!strcmp(numbers, "32"), test, "SBS2 at its new number");
}

static void test_keeps_unmatched_lines(void) {
  const char *test = "unmatched";
  write_file("gone\t44\tGone TV\nabc\t2\tABC TV\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc")};
  expect(favourites_apply(channels, 1) == 1, test, "ABC TV shown");
  favourites_set(&channels[0], 0);
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "gone\t44\tGone TV\n"), test, "the missing channel stays in the file");
}

static void test_adds_and_removes(void) {
  const char *test = "add and remove";
  write_file("");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc"), channel(9, "9HD\tSydney", "nine")};
  expect(!favourites_set(&channels[1], 1), test, "add 9 saves");
  expect(!favourites_set(&channels[0], 1), test, "add 2 saves");
  expect(!favourites_set(&channels[0], 1), test, "adding twice saves");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "nine\t9\t9HD Sydney\nabc\t2\tABC TV\n"), test,
    "order of adding, tabs in names replaced, no duplicate");
  favourites_load(path);
  expect(favourites_apply(channels, 2) == 2, test, "both load back");
  favourites_set(&channels[1], 0);
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "abc\t2\tABC TV\n"), test, "remove 9");
}

static void test_ranks_follow_file_order(void) {
  const char *test = "ranks";
  write_file("nine\t9\t9HD Sydney\nabc\t2\tABC TV\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc"), channel(3, "SBS", "sbs"),
    channel(9, "9HD Sydney", "nine")};
  favourites_apply(channels, 3);
  expect(channels[2].favourite == 1, test, "9 ranks first");
  expect(channels[0].favourite == 2, test, "2 ranks second");
  expect(channels[1].favourite == 0, test, "3 is not a favourite");
}

static void test_order_keeps_hidden_slots(void) {
  const char *test = "order";
  write_file("abc\t2\tABC TV\ngone\t44\tGone\nnine\t9\t9HD Sydney\nten\t10\t10 HD\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc"), channel(9, "9HD Sydney", "nine"),
    channel(10, "10 HD", "ten")};
  expect(favourites_apply(channels, 3) == 3, test, "three shown");
  const int numbers[] = {10, 2, 9};
  expect(!favourites_order(numbers, 3), test, "order saves");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "ten\t10\t10 HD\ngone\t44\tGone\nabc\t2\tABC TV\nnine\t9\t9HD Sydney\n"),
    test, "the missing channel keeps its line");
  favourites_apply(channels, 3);
  expect(channels[2].favourite == 1 && channels[0].favourite == 2 && channels[1].favourite == 3,
    test, "ranks follow the new order");
}

static void test_order_rejects_wrong_list(void) {
  const char *test = "order mismatch";
  write_file("abc\t2\tABC TV\nnine\t9\t9HD Sydney\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc"), channel(9, "9HD Sydney", "nine")};
  favourites_apply(channels, 2);
  const int short_list[] = {9};
  const int unknown[] = {9, 3};
  expect(favourites_order(short_list, 1) == 1, test, "a short list is refused");
  expect(favourites_order(unknown, 2) == 1, test, "an unknown channel is refused");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "abc\t2\tABC TV\nnine\t9\t9HD Sydney\n"), test, "the file is unchanged");
}

static void test_restarred_goes_last(void) {
  const char *test = "re-star";
  write_file("abc\t2\tABC TV\nnine\t9\t9HD Sydney\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc"), channel(9, "9HD Sydney", "nine")};
  favourites_apply(channels, 2);
  favourites_set(&channels[0], 0);
  favourites_set(&channels[0], 1);
  favourites_apply(channels, 2);
  expect(channels[1].favourite == 1 && channels[0].favourite == 2, test, "2 moves to the end");
}

static void test_sorts_by_number(void) {
  const char *test = "sort";
  write_file("ten\t10\t10 HD\ngone\t44\tGone\nabc\t2\tABC TV\nnine\t9\t9HD Sydney\n");
  favourites_load(path);
  expect(!favourites_sort_by_number(), test, "sort saves");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "abc\t2\tABC TV\nnine\t9\t9HD Sydney\nten\t10\t10 HD\ngone\t44\tGone\n"),
    test, "lines in channel number order");
}

static void test_replace_sets_list_and_keeps_hidden(void) {
  const char *test = "replace";
  write_file("abc\t2\tABC TV\ngone\t44\tGone\nnine\t9\t9HD Sydney\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc"), channel(3, "SBS", "sbs"),
    channel(9, "9HD Sydney", "nine")};
  favourites_apply(channels, 3);
  const struct ui_channel chosen[] = {channels[1], channels[2]};
  expect(!favourites_replace(chosen, 2), test, "the new list saves");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "sbs\t3\tSBS\nnine\t9\t9HD Sydney\ngone\t44\tGone\n"), test,
    "the sent order first, ABC TV dropped, the off-air channel kept last");
  favourites_apply(channels, 3);
  expect(channels[1].favourite == 1 && channels[2].favourite == 2 && !channels[0].favourite,
    test, "ranks follow the sent order");
}

static void test_replace_with_none(void) {
  const char *test = "replace with none";
  write_file("abc\t2\tABC TV\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc")};
  favourites_apply(channels, 1);
  expect(!favourites_replace(NULL, 0), test, "an empty list saves");
  expect(favourites_apply(channels, 1) == 0, test, "no favourites left");
}

static void test_skips_malformed_lines(void) {
  const char *test = "malformed";
  write_file("no tabs here\nabc\tseven\tABC\nabc\t2\t\n\t7\t7 Sydney\r\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(7, "7 Sydney", ""), channel(2, "ABC", "abc")};
  char numbers[64];
  expect(favourites_apply(channels, 2) == 1, test, "only the good line counts");
  favourite_numbers(channels, 2, numbers, sizeof numbers);
  expect(!strcmp(numbers, "7"), test, "CRLF line matches 7 Sydney");
}

static void test_filter_fallback(void) {
  const char *test = "fallback";
  expect(favourites_keep_filter(1, 3), test, "filter stays on with favourites");
  expect(!favourites_keep_filter(1, 0), test, "filter goes off with none");
  expect(!favourites_keep_filter(0, 3), test, "filter stays off");
  write_file("abc\t2\tABC TV\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(2, "ABC TV", "abc")};
  favourites_apply(channels, 1);
  favourites_set(&channels[0], 0);
  expect(favourites_apply(channels, 1) == 0, test, "removing the last favourite shows none");
  expect(!channels[0].favourite, test, "the flag clears");
}

static void test_uuid_tier_first(void) {
  const char *test = "uuid tier first";
  write_file("stale\t5\tTen\nten\t10\tTen\n");
  favourites_load(path);
  struct ui_channel channels[] = {channel(10, "Ten", "ten")};
  char numbers[64];
  expect(favourites_apply(channels, 1) == 1, test, "one channel shown");
  favourite_numbers(channels, 1, numbers, sizeof numbers);
  expect(!strcmp(numbers, "10"), test, "the UUID line owns channel 10");
  char saved[256];
  read_file(saved, sizeof saved);
  expect(!strcmp(saved, "stale\t5\tTen\nten\t10\tTen\n"), test,
    "the stale line keeps its values");
}

static void write_file(const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) exit(2);
  fputs(text, file);
  fclose(file);
}

static void read_file(char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  const size_t got = fread(out, 1, size - 1, file);
  out[got] = 0;
  fclose(file);
}

static struct ui_channel channel(int number, const char *name, const char *uuid) {
  struct ui_channel made;
  memset(&made, 0, sizeof made);
  made.number = number;
  snprintf(made.name, sizeof made.name, "%s", name);
  snprintf(made.uuid, sizeof made.uuid, "%s", uuid);
  return made;
}

static int favourite_numbers(const struct ui_channel *channels, int count, char *out, size_t size) {
  size_t used = 0;
  int found = 0;
  out[0] = 0;
  for (int i = 0; i < count; i++) {
    if (!channels[i].favourite) continue;
    used += (size_t)snprintf(out + used, size - used, "%s%d", found ? "," : "", channels[i].number);
    found++;
  }
  return found;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "favourites_test %s: %s\n", test, what);
  failures++;
}

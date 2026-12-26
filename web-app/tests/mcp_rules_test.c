#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "../../freetvboxd/cjson/cJSON.h"
#include "../http.h"
#include "../mcp_limits.h"
#include "../mcp_text.h"
#include "../mcp_time.h"

#define FUZZ_ROUNDS 150000
#define REQUEST_ROUNDS 20000
#define FUZZ_SIZE 512
#define HOUR 3600

static int failures;
static uint32_t random_state = 2463534242u;

static void check(int passed, const char *what) {
  if (passed) return;
  failures++;
  printf("FAILED %s\n", what);
}

static uint32_t next_random(void) {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

static void check_time(const char *text, time_t now, const char *wanted) {
  struct mcp_time read;
  char local[MCP_TIME_LOCAL_SIZE] = "";
  const enum mcp_time_answer answer = mcp_time_read(text, now, &read);
  if (answer == MCP_TIME_READ) mcp_time_local(read.start, local, sizeof local);
  else snprintf(local, sizeof local, "%s", answer == MCP_TIME_SKIPPED ? "skipped"
    : answer == MCP_TIME_TWICE ? "twice" : "wrong");
  if (!strcmp(local, wanted)) return;
  failures++;
  printf("FAILED time %s gives %s, not %s\n", text, local, wanted);
}

static void test_times_across_daylight_saving(void) {
  struct mcp_time read;
  check(mcp_time_read("2026-10-03T12:00", 0, &read) == MCP_TIME_READ, "noon before the change");
  const time_t noon = read.start;
  check_time("2026-10-03T23:59", noon, "2026-10-03T23:59:00+10:00");
  check_time("2026-10-04T01:59", noon, "2026-10-04T01:59:00+10:00");
  check_time("2026-10-04T02:30", noon, "skipped");
  check_time("2026-10-04T03:00", noon, "2026-10-04T03:00:00+11:00");
  check_time("2026-10-03T16:30Z", noon, "2026-10-04T03:30:00+11:00");
  check_time("2026-10-03T12:30-04:00", noon, "2026-10-04T03:30:00+11:00");
  check_time("2027-04-04T01:59", noon, "2027-04-04T01:59:00+11:00");
  check_time("2027-04-03T15:30Z", noon, "2027-04-04T02:30:00+11:00");
  check_time("2027-04-03T16:30Z", noon, "2027-04-04T02:30:00+10:00");
  check_time("2027-04-04T03:00", noon, "2027-04-04T03:00:00+10:00");
  check_time("2027-04-04T02:00", noon, "twice");
  check_time("2027-04-04T02:59", noon, "twice");
  check(mcp_time_read("2027-04-04", noon, &read) == MCP_TIME_READ && read.word == MCP_TIME_DAY &&
    read.stop - read.start == 25 * HOUR, "a date is a whole day, also with 25 hours");
  check(mcp_time_read("2027-04-04Z", noon, &read) == MCP_TIME_READ && read.word == MCP_TIME_DAY &&
    read.stop - read.start == 24 * HOUR, "a date with a zone is a day too");
  check_time("tonight", noon, "2026-10-03T18:00:00+10:00");
  check_time("tomorrow", noon, "2026-10-04T00:00:00+10:00");
  check(mcp_time_read("tomorrow", noon, &read) == MCP_TIME_READ &&
    read.stop - read.start == 23 * HOUR, "the day of the change has 23 hours");
  char words[MCP_TIME_WORDS_SIZE];
  mcp_time_words(noon + 15 * HOUR, words, sizeof words);
  check(!strcmp(words, "Sun 4 Oct, 4:00am"), words);
  mcp_time_words(noon, words, sizeof words);
  check(!strcmp(words, "Sat 3 Oct, 12:00pm"), words);
}

static void test_time_forms(void) {
  static const char *const wrong[] = {"", "x", "2026", "2026-1-1", "2026-13-01", "2026-02-30",
    "2026-12-24T", "2026-12-24T24:00", "2026-12-24T20", "2026-12-24T20:60", "2026-12-24T20:30x",
    "2026-12-24T20:30+", "2026-12-24T20:30+15:00", "2026-12-24T20:30.5", "1999-01-01T00:00",
    "2026-12-24T20:30:00.", " 2026-12-24T20:30", "2026-12-24T20:30Z ", "20:30"};
  for (size_t i = 0; i < sizeof wrong / sizeof wrong[0]; i++) check_time(wrong[i], 0, "wrong");
  check_time("2026-12-24", 0, "2026-12-24T00:00:00+11:00");
  check_time("2026-12-24 20:30", 0, "2026-12-24T20:30:00+11:00");
  check_time("2026-12-24T20:30:15.250", 0, "2026-12-24T20:30:15+11:00");
  check_time("2026-12-24t09:30z", 0, "2026-12-24T20:30:00+11:00");
  check_time("2026-12-24T20:30+1100", 0, "2026-12-24T20:30:00+11:00");
  check_time("2028-02-29T10:00", 0, "2028-02-29T10:00:00+11:00");
}

static void test_times_out_of_range(void) {
  static const time_t times[] = {(time_t)1e15, (time_t)-1e15, (time_t)1e18, 253402300800};
  for (size_t i = 0; i < sizeof times / sizeof times[0]; i++) {
    char local[MCP_TIME_LOCAL_SIZE];
    char words[MCP_TIME_WORDS_SIZE];
    memset(local, 'x', sizeof local);
    memset(words, 'x', sizeof words);
    mcp_time_local(times[i], local, sizeof local);
    mcp_time_words(times[i], words, sizeof words);
    check(memchr(local, 0, sizeof local) != NULL, "a far time ends its text");
    check(!local[0] || strchr(local, 'T'), "a far time is empty or whole");
    check(memchr(words, 0, sizeof words) != NULL, "the words of a far time end");
  }
}

static void test_limits(void) {
  for (int i = 0; i < 60; i++) check(!mcp_limits_take("a", MCP_LIMIT_CALLS, 1000), "60 calls");
  check(mcp_limits_take("a", MCP_LIMIT_CALLS, 1000) == 60, "the 61st call waits a minute");
  check(mcp_limits_take("a", MCP_LIMIT_CALLS, 1059) == 1, "the wait gets shorter");
  check(!mcp_limits_take("b", MCP_LIMIT_CALLS, 1000), "another key has its own count");
  check(!mcp_limits_take("a", MCP_LIMIT_CALLS, 1060), "a call after a minute passes");
  for (int i = 0; i < 20; i++) mcp_limits_take("a", MCP_LIMIT_BOOKINGS, 1000 + i);
  check(mcp_limits_take("a", MCP_LIMIT_BOOKINGS, 1100) == 3500, "bookings count for an hour");
  for (int i = 0; i < 9; i++) mcp_limits_note_wrong_key(7, 2000 + i);
  check(!mcp_limits_address_wait(7, 2009), "nine wrong keys");
  mcp_limits_note_wrong_key(7, 2010);
  check(mcp_limits_address_wait(7, 2010) == 60, "ten wrong keys wait a minute");
  check(!mcp_limits_address_wait(8, 2010), "another address goes on");
  check(!mcp_limits_address_wait(7, 2070), "the wait ends");
  for (int i = 0; i < 500; i++) mcp_limits_note_wrong_key((uint32_t)(100 + i), 3000 + i);
}

static void check_clean(const char *text, int characters, enum mcp_text_lines lines,
  const char *wanted) {
  char out[256];
  mcp_text_clean(text, characters, lines, out, sizeof out);
  if (!strcmp(out, wanted)) return;
  failures++;
  printf("FAILED clean gives [%s], not [%s]\n", out, wanted);
}

static void test_clean_text(void) {
  check_clean("a\nb\tc", 100, MCP_TEXT_ONE_LINE, "a b c");
  check_clean("a\nb\tc", 100, MCP_TEXT_LINES, "a\nb c");
  check_clean("abcdef", 3, MCP_TEXT_ONE_LINE, "abc…");
  check_clean("ab cdef", 3, MCP_TEXT_ONE_LINE, "ab…");
  check_clean("ab\xe2\x82", 100, MCP_TEXT_ONE_LINE, "ab\xef\xbf\xbd\xef\xbf\xbd");
  check_clean("a\xe2\x80\xae" "b\xc2\x85" "c", 100, MCP_TEXT_ONE_LINE, "abc");
  check_clean(" \n ", 100, MCP_TEXT_ONE_LINE, "");
  char small[16];
  mcp_text_clean("ééééééééééééé", 100, MCP_TEXT_ONE_LINE, small, sizeof small);
  check(strlen(small) < sizeof small, "a small buffer is enough");
}

static void test_base64(void) {
  char out[64];
  char *text = mcp_base64((const uint8_t *)"Hello", 5);
  check(text && !strcmp(text, "SGVsbG8="), "encodes");
  free(text);
  check(mcp_header_decode("=?base64?SGVsbG8=?=", out, sizeof out) && !strcmp(out, "Hello"),
    "decodes");
  check(!mcp_header_decode("=?base64?SG=s?=", out, sizeof out), "padding inside");
  check(!mcp_header_decode("=?base64?AAAA?=", out, sizeof out), "a zero byte");
  check(mcp_header_decode("=?base64?", out, sizeof out) && !strcmp(out, "=?base64?"), "plain");
}

static char *exact_copy(const char *bytes, size_t size) {
  char *copy = malloc(size ? size : 1);
  memcpy(copy, bytes, size);
  return copy;
}

static size_t mutated(const char *seed, char *out) {
  size_t size = strlen(seed);
  memcpy(out, seed, size);
  for (uint32_t edits = next_random() % 6; edits; edits--) {
    const size_t at = size ? next_random() % size : 0;
    const uint32_t kind = next_random() % 4;
    if (kind == 0 && size) out[at] = (char)next_random();
    if (kind == 1 && size) out[at] = "{}[]\",:\\u0-.eE\x80\xff\r\n "[next_random() % 20];
    if (kind == 2 && size > 1) size = at;
    if (kind == 3 && size * 2 < FUZZ_SIZE) {
      memmove(out + size, out + at, size - at);
      size += size - at;
    }
  }
  return size;
}

static void fuzz_json(void) {
  static const char *const seeds[] = {
    ("{\"jsonrpc\":\"2.0\",\"id\":\"a\\u00e9\\ud83d\\udcfa\",\"method\":\"tools/call\","
    "\"params\":{\"name\":\"whats_on\",\"arguments\":{\"limit\":5,\"x\":[1,-2.5e+3,true,null]}}}"),
    "[[[[{\"a\":{\"b\":[]}}]]],0.5,\"\\\\\\\"\\n\"]", "\"caf\xc3\xa9 \xf0\x9f\x93\xba\"", "-0.0e1",
  };
  int strict = 0;
  for (int i = 0; i < FUZZ_ROUNDS; i++) {
    char bytes[FUZZ_SIZE * 2];
    const size_t size = mutated(seeds[next_random() % 4], bytes);
    char *copy = exact_copy(bytes, size);
    if (mcp_json_is_strict(copy, size)) {
      strict++;
      cJSON *json = cJSON_ParseWithLength(copy, size);
      check(json != NULL, "strict JSON is JSON for the parser");
      char *printed = cJSON_PrintUnformatted(json);
      check(printed && mcp_json_is_strict(printed, strlen(printed)), "and it prints strict JSON");
      free(printed);
      cJSON_Delete(json);
    }
    free(copy);
  }
  check(strict > FUZZ_ROUNDS / 20 && strict < FUZZ_ROUNDS, "the fuzz run has both kinds");
}

static void fuzz_texts(void) {
  static const char *const seeds[] = {"2026-12-24T20:30:00.5+11:00", "=?base64?SGVsbG8=?=",
    "freetvbox-1a2b.tail12.ts.net:80", "http://[fe80::1]:80", "tomorrow", "\xf0\x9f\x93\xba x\n"};
  for (int i = 0; i < FUZZ_ROUNDS; i++) {
    char bytes[FUZZ_SIZE * 2];
    const size_t size = mutated(seeds[next_random() % 6], bytes);
    char *text = malloc(size + 1);
    memcpy(text, bytes, size);
    text[size] = 0;
    char out[64];
    struct mcp_time read;
    mcp_time_read(text, 1790000000, &read);
    mcp_header_decode(text, out, sizeof out);
    mcp_host_is_address(text);
    mcp_host_is_named(text, "freetvbox");
    mcp_host_is_in_tailnet(text, "freetvbox-1a2b");
    mcp_origin_is_host(text, "[fe80::1]");
    mcp_origin_is_host("http://[fe80::1]:80", text);
    mcp_text_clean(text, (int)(next_random() % 40), next_random() % 2 ? MCP_TEXT_LINES
      : MCP_TEXT_ONE_LINE, out, sizeof out);
    cJSON *string = cJSON_CreateString(out);
    char *printed = cJSON_PrintUnformatted(string);
    check(mcp_json_is_strict(printed, strlen(printed)), "clean text is good UTF-8");
    free(printed);
    cJSON_Delete(string);
    free(text);
  }
}

static void fuzz_requests(void) {
  static const char seed[] = "POST /mcp HTTP/1.1\r\nHost: 192.168.1.5\r\nOrigin: http://x\r\n"
    "Authorization: Bearer ftb_agent_0\r\nContent-Type: application/json\r\nMcp-Method: a\r\n"
    "Mcp-Name: =?base64?YQ==?= \r\nMCP-Protocol-Version: 2026-07-28\r\nContent-Length: 2\r\n\r\n{}";
  struct http_request *request = malloc(sizeof *request);
  for (int i = 0; i < REQUEST_ROUNDS; i++) {
    char bytes[FUZZ_SIZE * 2];
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) break;
    const size_t size = mutated(seed, bytes);
    check(write(pair[1], bytes, size) == (ssize_t)size, "the request is sent");
    close(pair[1]);
    const int status = http_read_request(pair[0], request);
    check(status <= 0 || status == 400 || status == 413, "a request gives a known answer");
    if (!status) check(request->body_size <= sizeof request->body, "the body fits");
    close(pair[0]);
  }
  free(request);
}

int main(void) {
  setenv("TZ", "Australia/Sydney", 1);
  tzset();
  test_times_across_daylight_saving();
  test_time_forms();
  test_times_out_of_range();
  test_limits();
  test_clean_text();
  test_base64();
  fuzz_json();
  fuzz_texts();
  fuzz_requests();
  if (failures) return 1;
  printf("MCP RULES PASSED\n");
  return 0;
}

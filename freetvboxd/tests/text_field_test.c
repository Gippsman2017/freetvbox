#include <stdio.h>
#include <string.h>
#include "text_field.h"

static int failures;

static void test_closed(void);
static void test_describe(void);
static void test_secret_text_stays_on_the_box(void);
static void test_offer_and_take(void);
static void test_stale_session(void);
static void test_bad_bodies(void);
static void test_clean(void);
static void test_submit_survives_later_text(void);
static void test_submit_keeps_box_text(void);
static void open_field(unsigned session, enum ui_text_kind kind, const char *text, int max_length);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_closed();
  test_describe();
  test_secret_text_stays_on_the_box();
  test_offer_and_take();
  test_stale_session();
  test_bad_bodies();
  test_clean();
  test_submit_survives_later_text();
  test_submit_keeps_box_text();
  if (failures) {
    printf("text_field_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("text_field_test: all passed\n");
  return 0;
}

static void test_closed(void) {
  const char *test = "closed";
  const struct ui_text_field none = {0};
  text_field_publish(&none);
  char body[512];
  expect(!text_field_describe(body, sizeof body), test, "describes");
  expect(!strcmp(body, "{\"active\":false}\n"), test, "only active false");
  expect(text_field_offer("{\"id\":1,\"text\":\"abc\"}") == TEXT_FIELD_CLOSED, test,
    "text with no field open is refused");
  struct ui_text_fill fill;
  expect(!text_field_take(&fill), test, "nothing to take");
}

static void test_describe(void) {
  const char *test = "describe";
  open_field(4, UI_TEXT_SEARCH, "blu", 40);
  char body[512];
  text_field_describe(body, sizeof body);
  expect(strstr(body, "\"active\":true") != NULL, test, "active");
  expect(strstr(body, "\"id\":4") != NULL, test, "session id");
  expect(strstr(body, "\"kind\":\"search\"") != NULL, test, "kind");
  expect(strstr(body, "\"label\":\"Search \\\"guide\\\"\"") != NULL, test, "label escaped");
  expect(strstr(body, "\"done\":\"Done\"") != NULL, test, "done label");
  expect(strstr(body, "\"max\":40") != NULL, test, "max length");
  expect(strstr(body, "\"text\":\"blu\"") != NULL, test, "search text shown");
  expect(strstr(body, "\"length\":3") != NULL, test, "length");
  expect(text_field_describe(body, 8) == -1, test, "a short buffer is refused");
}

static void test_secret_text_stays_on_the_box(void) {
  const char *test = "secret";
  open_field(5, UI_TEXT_PASSWORD, "hunter22", 63);
  char body[512];
  text_field_describe(body, sizeof body);
  expect(strstr(body, "hunter22") == NULL, test, "password text never leaves the box");
  expect(strstr(body, "\"text\":\"\"") != NULL, test, "empty text");
  expect(strstr(body, "\"length\":8") != NULL, test, "length only");
  expect(strstr(body, "\"kind\":\"password\"") != NULL, test, "password kind");
}

static void test_offer_and_take(void) {
  const char *test = "offer and take";
  open_field(6, UI_TEXT_PLAIN, "", 63);
  expect(text_field_offer("{\"id\":6,\"text\":\"Home 5G\"}") == TEXT_FIELD_TAKEN, test, "taken");
  expect(text_field_offer("{\"id\":6,\"text\":\"Home 5GHz\"}") == TEXT_FIELD_TAKEN, test,
    "a newer text replaces the older one");
  struct ui_text_fill fill;
  expect(text_field_take(&fill), test, "one fill waits");
  expect(!strcmp(fill.text, "Home 5GHz"), test, "latest text wins");
  expect(fill.session == 6, test, "session kept");
  expect(!fill.submit, test, "no submit");
  expect(!text_field_take(&fill), test, "taken once");
  expect(text_field_offer("{\"id\":6,\"text\":\"x\",\"submit\":true}") == TEXT_FIELD_TAKEN, test,
    "submit taken");
  expect(text_field_take(&fill) && fill.submit, test, "submit passed on");
}

static void test_stale_session(void) {
  const char *test = "stale";
  open_field(7, UI_TEXT_SEARCH, "", 40);
  expect(text_field_offer("{\"id\":7,\"text\":\"news\"}") == TEXT_FIELD_TAKEN, test, "taken");
  open_field(8, UI_TEXT_PASSWORD, "", 63);
  struct ui_text_fill fill;
  expect(!text_field_take(&fill), test, "a new field drops text meant for the old one");
  expect(text_field_offer("{\"id\":7,\"text\":\"news\"}") == TEXT_FIELD_STALE, test,
    "late search text never reaches the password field");
  expect(!text_field_take(&fill), test, "nothing waits");
  const struct ui_text_field none = {0};
  expect(text_field_offer("{\"id\":8,\"text\":\"a\"}") == TEXT_FIELD_TAKEN, test, "taken");
  text_field_publish(&none);
  expect(!text_field_take(&fill), test, "closing the field drops waiting text");
}

static void test_bad_bodies(void) {
  const char *test = "bad bodies";
  open_field(9, UI_TEXT_PLAIN, "", 63);
  expect(text_field_offer(NULL) == TEXT_FIELD_BAD, test, "no body");
  expect(text_field_offer("not json") == TEXT_FIELD_BAD, test, "not JSON");
  expect(text_field_offer("{\"text\":\"a\"}") == TEXT_FIELD_BAD, test, "no id");
  expect(text_field_offer("{\"id\":9}") == TEXT_FIELD_BAD, test, "no text");
  expect(text_field_offer("{\"id\":9,\"submit\":false}") == TEXT_FIELD_BAD, test,
    "no text and no submit");
  expect(text_field_offer("{\"id\":\"9\",\"text\":\"a\"}") == TEXT_FIELD_BAD, test, "id as text");
  expect(text_field_offer("{\"id\":-1,\"text\":\"a\"}") == TEXT_FIELD_BAD, test, "negative id");
  expect(text_field_offer("{\"id\":9,\"text\":\"a\",\"submit\":1}") == TEXT_FIELD_BAD, test,
    "submit must be true or false");
}

static void test_clean(void) {
  const char *test = "clean";
  char out[UI_TEXT];
  text_field_clean("caf\xc3\xa9\tbar\n", 63, out, sizeof out);
  expect(!strcmp(out, "cafbar"), test, "only printable ASCII");
  text_field_clean("abcdefgh", 5, out, sizeof out);
  expect(!strcmp(out, "abcde"), test, "cut at the field limit");
  text_field_clean("~!@ #", 63, out, sizeof out);
  expect(!strcmp(out, "~!@ #"), test, "symbols and spaces kept");
  char long_text[200];
  memset(long_text, 'a', sizeof long_text - 1);
  long_text[sizeof long_text - 1] = 0;
  text_field_clean(long_text, 500, out, sizeof out);
  expect(strlen(out) == UI_TEXT - 1, test, "never past the buffer");
  open_field(10, UI_TEXT_PASSWORD, "", 8);
  text_field_offer("{\"id\":10,\"text\":\"0123456789\"}");
  struct ui_text_fill fill;
  expect(text_field_take(&fill) && !strcmp(fill.text, "01234567"), test,
    "offers are cut at the field limit");
}

static void test_submit_keeps_box_text(void) {
  const char *test = "submit only";
  open_field(12, UI_TEXT_PASSWORD, "typed on tv", 63);
  expect(text_field_offer("{\"id\":12,\"submit\":true}") == TEXT_FIELD_TAKEN, test, "taken");
  struct ui_text_fill fill;
  expect(text_field_take(&fill) && fill.submit, test, "submit passed on");
  expect(!strcmp(fill.text, "typed on tv"), test, "the text on the TV stays");
  text_field_offer("{\"id\":12,\"text\":\"newer\"}");
  text_field_offer("{\"id\":12,\"submit\":true}");
  expect(text_field_take(&fill) && !strcmp(fill.text, "newer") && fill.submit, test,
    "a submit keeps text that waits");
}

static void test_submit_survives_later_text(void) {
  const char *test = "submit kept";
  open_field(11, UI_TEXT_SEARCH, "", 40);
  text_field_offer("{\"id\":11,\"text\":\"abc\",\"submit\":true}");
  text_field_offer("{\"id\":11,\"text\":\"abc\"}");
  struct ui_text_fill fill;
  expect(text_field_take(&fill) && fill.submit, test, "a later text keeps the waiting submit");
}

static void open_field(unsigned session, enum ui_text_kind kind, const char *text, int max_length) {
  struct ui_text_field field = {1, session, kind, max_length, "", "Done", ""};
  snprintf(field.label, sizeof field.label, "Search \"guide\"");
  snprintf(field.text, sizeof field.text, "%s", text);
  text_field_publish(&field);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

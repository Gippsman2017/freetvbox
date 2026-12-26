#include <stdio.h>
#include <string.h>
#include "ui_catch_up_rules.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void expect_service(const char *channel, const char *wanted) {
  const char *name = ui_catch_up_name(channel);
  if (wanted ? name && !strcmp(name, wanted) : !name) return;
  printf("FAIL %s: %s, not %s\n", channel, name ? name : "none", wanted ? wanted : "none");
  failures++;
}

static void expect_address(const char *channel, const char *title, const char *wanted) {
  char address[UI_CATCH_UP_ADDRESS_LIMIT];
  const int found = ui_catch_up_address(channel, title, address, sizeof address);
  if (found && !strcmp(address, wanted)) return;
  printf("FAIL %s, %s: %s\n", channel, title, address);
  failures++;
}

static void test_networks(void) {
  static const struct { const char *channel, *service; } channels[] = {
    {"ABC TV", "ABC iview"}, {"ABCTV HD", "ABC iview"}, {"ABC Kids/ABC Family", "ABC iview"},
    {"ABC NEWS", "ABC iview"}, {"SBS ONE", "SBS On Demand"}, {"SBS2", "SBS On Demand"},
    {"SBS World Movies", "SBS On Demand"}, {"NITV HD", "SBS On Demand"},
    {"7 Sydney", "7plus"}, {"7two Sydney", "7plus"}, {"7Bravo Sydney", "7plus"}, {"7", "7plus"},
    {"9HD Sydney", "9Now"}, {"Channel 9 Sydney", "9Now"}, {"9Go!HD Sydney", "9Now"},
    {"WIN HD", "9Now"}, {"10", "10"}, {"10 HD +1", "10"}, {"10 comedy", "10"},
    {"Nickelodeon", "10"}, {"RACING.COM", NULL}, {"gecko", NULL}, {"you.tv", NULL},
    {"Extra", NULL}, {"Channel 44", NULL}, {"C31 Melbourne", NULL}, {"Window", NULL}, {"", NULL},
  };
  for (size_t i = 0; i < sizeof channels / sizeof channels[0]; i++) {
    expect_service(channels[i].channel, channels[i].service);
  }
}

static void test_addresses(void) {
  expect_address("ABC TV", "Hard Quiz", "https://iview.abc.net.au/search?q=Hard%20Quiz");
  expect_address("SBS ONE", "Alone", "https://www.sbs.com.au/ondemand/search?query=Alone");
  expect_address("10 HD", "Have You Been Paying Attention?",
    "https://10.com.au/search?query=Have%20You%20Been%20Paying%20Attention%3F");
  expect_address("SBS ONE", "Caf\xc3\xa9 & Co",
    "https://www.sbs.com.au/ondemand/search?query=Caf%C3%A9%20%26%20Co");
  expect_address("7 Sydney", "Home and Away", "https://7plus.com.au/");
  expect_address("9HD Sydney", "The Block", "https://www.9now.com.au/");
  expect_address("ABC TV", "", "https://iview.abc.net.au/");
  char address[UI_CATCH_UP_ADDRESS_LIMIT];
  expect(!ui_catch_up_address("gecko", "Infomercial", address, sizeof address) && !address[0],
    "no address for a channel with no catch-up site");
}

static void test_long_titles(void) {
  expect_address("ABC TV", "George Clarke's Amazing Spaces: The Very Best Of The Tiny Homes Of Wales",
    "https://iview.abc.net.au/search?q=George%20Clarke%27s%20Amazing%20Spaces%3A%20The%20Very%20Best%20Of");
  char title[121] = "";
  for (int i = 0; i < 60; i++) memcpy(title + 2 * i, "\xc3\xa9", 3);
  char address[UI_CATCH_UP_ADDRESS_LIMIT];
  ui_catch_up_address("SBS ONE", title, address, sizeof address);
  const size_t length = strlen(address);
  expect(length < sizeof address - 1 && !strcmp(address + length - 6, "%C3%A9"),
    "a long title is cut between letters");
}

int main(void) {
  test_networks();
  test_addresses();
  test_long_titles();
  if (failures) printf("catch_up_rules_test: %d failed\n", failures);
  else printf("catch_up_rules_test: all passed\n");
  return failures != 0;
}

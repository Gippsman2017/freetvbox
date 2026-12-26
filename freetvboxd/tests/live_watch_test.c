#include <stdio.h>
#include <string.h>
#include "live_watch_rules.h"

#define NINE "IPTV #1/Freetvbox/191.500 MHz/9HD Sydney"
#define RAW_NINE "IPTV #1/Freetvbox/191.500 MHz"

static const struct live_watch_channel channels[] = {
  {"nine", "9HD Sydney", 191500000, 513, 577},
  {"go", "9Go!HD Sydney", 191500000, 514, 578},
  {"seven", "7 Sydney", 177500000, 513, 579},
  {"radio", "ABC Jazz", 226500000, 0, 700},
};
static const char *locked_uuid;
static int failures;

static int locked(const char *uuid) {
  return locked_uuid && !strcmp(uuid, locked_uuid);
}

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static int stops(const char *json, const char *uuid) {
  locked_uuid = uuid;
  cJSON *subscription = cJSON_Parse(json);
  expect(subscription != NULL, "the sample is JSON");
  const int result = live_watch_stops(subscription, channels, 4, locked);
  cJSON_Delete(subscription);
  return result;
}

static int satip(const char *service, const char *pids, const char *uuid) {
  char json[300];
  snprintf(json, sizeof json, "{\"title\":\"SAT>IP\",\"hostname\":\"192.168.1.9\","
    "\"service\":\"%s\",\"pids\":[%s]}", service, pids);
  return stops(json, uuid);
}

static int http(const char *peer, const char *extra, const char *channel, const char *uuid) {
  char json[300];
  snprintf(json, sizeof json, "{\"title\":\"HTTP\",\"hostname\":\"%s\",%s\"channel\":\"%s\"}",
    peer, extra, channel);
  return stops(json, uuid);
}

static void test_satip(void) {
  expect(satip(NINE, "0,257,513,577", "nine"), "SAT>IP: a locked channel stops");
  expect(satip(RAW_NINE, "0,257,513,577", "nine"), "SAT>IP: a name that ends at the frequency");
  expect(!satip(NINE, "0,257,513,577", "go"), "SAT>IP: another channel of the group plays on");
  expect(!satip(NINE, "0,257,513,577", "seven"), "SAT>IP: the same PID on another frequency");
  expect(satip(NINE, "65535", "go"), "SAT>IP: a whole group stops with one locked channel");
  expect(!satip(NINE, "65535", NULL), "SAT>IP: a whole group with nothing locked plays");
  expect(!satip(NINE, "0,16,17,18,257", "nine"), "SAT>IP: tables alone are left");
  expect(satip(NINE, "0,900,901", NULL), "SAT>IP: an unknown programme stops");
  expect(satip("IPTV #1/Freetvbox/226.500 MHz", "0,700", "radio"), "SAT>IP: a blocked station stops");
}

static void test_http(void) {
  expect(http("192.168.1.9", "", "9HD Sydney", "nine"), "HTTP: a locked channel stops");
  expect(!http("192.168.1.9", "", "9HD Sydney", "seven"), "HTTP: an open channel plays on");
  expect(!http("127.0.0.1", "", "9HD Sydney", "nine"), "HTTP: the web app checks its own");
  expect(!http("192.168.1.9", "\"username\":\"apps\",", "9HD Sydney", "nine"),
    "HTTP: a signed-in app is left");
  expect(http("192.168.1.9", "", "Gone", NULL), "HTTP: an unknown channel stops");
  expect(!stops("{\"title\":\"DVR: Bull\",\"channel\":\"9HD Sydney\"}", "nine"),
    "a recording is left");
}

static int connection(const char *json, enum live_watch_kind kind) {
  cJSON *item = cJSON_Parse(json);
  const int id = live_watch_connection_of(item, kind, "192.168.1.9");
  cJSON_Delete(item);
  return id;
}

static void test_connections(void) {
  const char *satip_player = "{\"id\":7,\"type\":\"SAT>IP\",\"peer\":\"192.168.1.9\"}";
  expect(connection(satip_player, LIVE_WATCH_SATIP) == 7, "the player's connection");
  expect(!connection(satip_player, LIVE_WATCH_HTTP), "another kind of connection");
  expect(!connection("{\"id\":8,\"type\":\"SAT>IP\",\"peer\":\"192.168.1.8\"}", LIVE_WATCH_SATIP),
    "another player");
}

int main(void) {
  test_satip();
  test_http();
  test_connections();
  if (failures) return 1;
  printf("live watch tests passed\n");
  return 0;
}

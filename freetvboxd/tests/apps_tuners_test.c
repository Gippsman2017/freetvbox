#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "apps_tuners.h"

#define FIXTURES "freetvboxd/tests/fixtures/apps-tuners"
#define SAMPLES "docs/api/samples"
#define VERSION "0.64.0"
#define HOME_PEER 0xC0A856F6u
#define TAILNET_PEER 0x64400001u
#define GOOD_AUTH "Authorization: Basic YXBwczprcTdtMnhwejl2aHRyNGFi\r\n"
#define WRONG_PASSWORD_AUTH "Authorization: Basic YXBwczp3cm9uZy1wYXNzd29yZA==\r\n"
#define WRONG_USER_AUTH "Authorization: Basic YWRtaW46a3E3bTJ4cHo5dmh0cjRhYg==\r\n"
#define LOWER_CASE_AUTH "authorization: basic YXBwczprcTdtMnhwejl2aHRyNGFi\r\n"
#define PASSWORD "kq7m2xpz9vhtr4ab"
#define OVERRIDE_LIMIT 8
#define SEVEN_HZ 177500000u
#define SBS_HZ 184500000u
#define NINE_HZ 191500000u
#define ABC_HZ 226500000u
#define THREADS 8
#define OFF_BODY "{\"error\":\"Other apps are turned off on the box\"}\n"

struct override {
  const char *prefix;
  const char *text;
};

struct reply {
  int status;
  char *text;
  cJSON *json;
};

static int failures;
static int64_t fake_now;
static int fetch_cost_ms;
static int64_t tuner_read_at;
static int64_t subscriptions_read_at;
static int switch_on;
static const char *scenario;
static struct apps_tuner fake_tuners[4];
static struct override overrides[OVERRIDE_LIMIT];
static int override_count;
static int fetch_delay_ms;
static int subscription_fetches;
static int stream_fetches;
static int all_fetches;
static pthread_mutex_t count_lock = PTHREAD_MUTEX_INITIALIZER;

static void test_peer_refused(void);
static void test_method_refused(void);
static void test_switch_off(void);
static void test_sign_in(void);
static void test_login_changing(void);
static void test_slow_refresh_tail(void);
static void test_slots_read_with_subscriptions(void);
static void test_cache_timing(void);
static void test_concurrent_requests(void);
static void test_kind_mapping(void);
static void test_tv_state(void);
static void test_malformed_tvheadend(void);
static void test_tvheadend_down(void);
static void test_slow_tvheadend(void);
static void test_streams_after_outage(void);
static void test_languages_after_outage(void);
static void test_poll_time_on_refresh(void);
static int services_with_streams(const cJSON *body);
static void test_service_networks(void);
static void test_samples(void);
static void check_sample(const char *name);
static void set_up(const char *name);
static void set_tuner(int index, enum apps_tuner_holder holder, uint32_t frequency_hz);
static void override_path(const char *prefix, const char *text);
static struct reply ask(const char *method, const char *auth, unsigned peer, int from_box);
static void *ask_in_thread(void *result);
static void reply_free(struct reply *reply);
static const cJSON *tuner_of(const cJSON *body, int index);
static const cJSON *service_named(const cJSON *body, const char *uuid);
static int allowed_peer(unsigned address, int from_this_box);
static enum apps_login_state app_password(char *out, size_t size);
static int read_tuners(struct apps_tuner *tuners, int limit);
static unsigned measured_height(const char *service);
static cJSON *tvheadend_get(const char *path, int budget_ms);
static int spend(int budget_ms);
static char *fixture_text(const char *path);
static char *read_file(const char *path);
static int64_t clock_ms(void);
static void count(int *counter);
static const char *text_of(const cJSON *object, const char *name);
static void expect(int condition, const char *test, const char *what);
static void expect_text(const char *got, const char *wanted, const char *test, const char *what);

int main(void) {
  test_peer_refused();
  test_method_refused();
  test_switch_off();
  test_sign_in();
  test_login_changing();
  test_slow_refresh_tail();
  test_slots_read_with_subscriptions();
  test_cache_timing();
  test_concurrent_requests();
  test_kind_mapping();
  test_tv_state();
  test_malformed_tvheadend();
  test_tvheadend_down();
  test_slow_tvheadend();
  test_streams_after_outage();
  test_languages_after_outage();
  test_poll_time_on_refresh();
  test_service_networks();
  test_samples();
  if (failures) return 1;
  printf("apps_tuners_test: all passed\n");
  return 0;
}

static void test_peer_refused(void) {
  const char *test = "peer refused";
  set_up("idle");
  struct reply reply = ask("GET", GOOD_AUTH, TAILNET_PEER, 0);
  expect(reply.status == 403, test, "Tailscale address refused");
  reply_free(&reply);
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 1);
  expect(reply.status == 403, test, "the box itself refused");
  reply_free(&reply);
  reply = ask("GET", GOOD_AUTH, 0, 0);
  expect(reply.status == 403, test, "unknown address refused");
  reply_free(&reply);
  expect(all_fetches == 0, test, "TVHeadend never asked");
}

static void test_method_refused(void) {
  const char *test = "method refused";
  set_up("idle");
  struct reply reply = ask("POST", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 405, test, "POST refused");
  expect(strstr(reply.text, "\r\nAllow: GET\r\n") != NULL, test, "Allow header");
  reply_free(&reply);
}

static void test_switch_off(void) {
  const char *test = "switch off";
  set_up("idle");
  switch_on = 0;
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 403, test, "403 with the right login");
  const char *body = reply.text ? strstr(reply.text, "\r\n\r\n") : NULL;
  expect_text(body ? body + 4 : "", OFF_BODY, test, "error text");
  reply_free(&reply);
  reply = ask("GET", "", HOME_PEER, 0);
  expect(reply.status == 403, test, "403 with no login");
  reply_free(&reply);
  expect(all_fetches == 0, test, "TVHeadend never asked");
}

static void test_sign_in(void) {
  const char *test = "sign in";
  set_up("idle");
  struct reply reply = ask("GET", "", HOME_PEER, 0);
  expect(reply.status == 401, test, "no login refused");
  expect(strstr(reply.text, "\r\nWWW-Authenticate: Basic realm=\"Freetvbox\"\r\n") != NULL, test,
    "challenge header");
  reply_free(&reply);
  reply = ask("GET", WRONG_PASSWORD_AUTH, HOME_PEER, 0);
  expect(reply.status == 401, test, "wrong password refused");
  reply_free(&reply);
  reply = ask("GET", WRONG_USER_AUTH, HOME_PEER, 0);
  expect(reply.status == 401, test, "right password, wrong username refused");
  reply_free(&reply);
  reply = ask("GET", "Authorization: Basic !!!!\r\n", HOME_PEER, 0);
  expect(reply.status == 401, test, "broken header refused");
  reply_free(&reply);
  reply = ask("GET", "Authorization: Bearer YXBwczprcTdtMnhwejl2aHRyNGFi\r\n", HOME_PEER, 0);
  expect(reply.status == 401, test, "other schemes refused");
  reply_free(&reply);
  expect(all_fetches == 0, test, "TVHeadend never asked before sign in");
  reply = ask("GET", LOWER_CASE_AUTH, HOME_PEER, 0);
  expect(reply.status == 200, test, "header names in any case");
  reply_free(&reply);
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 200, test, "right login");
  expect(strstr(reply.text, "\r\nContent-Type: application/json\r\n") != NULL, test, "JSON");
  reply_free(&reply);
}

static void test_login_changing(void) {
  const char *test = "login changing";
  set_up("idle");
  switch_on = 2;
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 503, test, "503 while the login changes");
  expect(strstr(reply.text, "Try again") != NULL, test, "asks to try again");
  reply_free(&reply);
  expect(all_fetches == 0, test, "TVHeadend never asked");
}

static void test_slow_refresh_tail(void) {
  const char *test = "slow refresh reaches every service";
  set_up("one-live");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  const int first = stream_fetches;
  fetch_cost_ms = 200;
  fake_now = APPS_TUNERS_CATALOGUE_MS;
  for (int poll = 0; poll < 4; poll++) {
    reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
    reply_free(&reply);
    fake_now += APPS_TUNERS_FRESH_MS;
  }
  expect(first == 12, test, "first read complete");
  expect(stream_fetches - first == 12, test, "every service read again once");
  const int done = stream_fetches;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(stream_fetches == done, test, "then kept for a minute");
}

static void test_slots_read_with_subscriptions(void) {
  const char *test = "slots read with subscriptions";
  set_up("one-live");
  fetch_cost_ms = 200;
  set_tuner(0, APPS_TUNER_TVHEADEND, SEVEN_HZ);
  tuner_read_at = -1;
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(tuner_read_at == subscriptions_read_at, test, "no TVHeadend call between them");
}

static void test_cache_timing(void) {
  const char *test = "cache timing";
  set_up("one-live");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(subscription_fetches == 1, test, "first request builds");
  expect(stream_fetches == 12, test, "streams read once per enabled service");
  fake_now = 1999;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(subscription_fetches == 1, test, "served from the cache inside 2 s");
  fake_now = 2000;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(subscription_fetches == 2, test, "rebuilt after 2 s");
  expect(stream_fetches == 12, test, "services kept for a minute");
  fake_now = 62000;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(stream_fetches == 24, test, "services read again after a minute");
}

static void test_concurrent_requests(void) {
  const char *test = "concurrent requests";
  set_up("one-live");
  fetch_delay_ms = 20;
  pthread_t threads[THREADS];
  struct reply replies[THREADS];
  for (int i = 0; i < THREADS; i++) pthread_create(&threads[i], NULL, ask_in_thread, &replies[i]);
  for (int i = 0; i < THREADS; i++) pthread_join(threads[i], NULL);
  int answered = 0;
  for (int i = 0; i < THREADS; i++) {
    answered += replies[i].status == 200;
    reply_free(&replies[i]);
  }
  expect(answered == THREADS, test, "every request answered");
  expect(subscription_fetches == 1, test, "one build for all of them");
}

static void test_kind_mapping(void) {
  const char *test = "kind mapping";
  set_up("one-live");
  set_tuner(0, APPS_TUNER_TVHEADEND, SEVEN_HZ);
  override_path("/api/status/subscriptions", "{\"entries\":["
    "{\"title\":\"DVR: Home and Away\",\"channel\":\"7 Sydney\","
    "\"service\":\"IPTV #1/Freetvbox/177.500 MHz/7 Sydney\"},"
    "{\"title\":\"epggrab\",\"service\":\"IPTV #1/Freetvbox/177.500 MHz\"},"
    "{\"title\":\"HTTP\",\"channel\":\"7two Sydney\",\"weight\":77,"
    "\"service\":\"IPTV #1/Freetvbox/177.500 MHz/7two Sydney\"},"
    "{\"title\":\"streaming\",\"channel\":\"7HD Sydney\","
    "\"service\":\"IPTV #1/Freetvbox/177.500 MHz/7HD Sydney\"},"
    "{\"title\":\"Kodi\",\"channel\":\"7 Sydney\","
    "\"service\":\"IPTV #1/Freetvbox/177.500 MHz/7 Sydney\"},"
    "{\"title\":\"HTTP\",\"channel\":\"9HD Sydney\","
    "\"service\":\"IPTV #2/Freetvbox/191.500 MHz/9HD Sydney\"},"
    "{\"title\":\"HTTP\",\"service\":\"IPTV #3/Elsewhere/177.500 MHz/7 Sydney\"}]}");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  const cJSON *holders = cJSON_GetObjectItem(tuner_of(reply.json, 0), "holders");
  static const char *const kinds[] = {"recording", "guide", "live", "live", "other"};
  expect(cJSON_GetArraySize(holders) == 5, test, "only this mux on this network");
  for (int i = 0; i < 5; i++) {
    expect_text(text_of(cJSON_GetArrayItem(holders, i), "kind"), kinds[i], test, "kind");
  }
  const cJSON *recording = cJSON_GetArrayItem(holders, 0);
  expect_text(text_of(recording, "channelUuid"), "e4f1c2a3b4d5e6f7a8b9c0d1e2f3a401", test,
    "channel found by mux and service name");
  expect(cJSON_GetObjectItem(recording, "weight")->valuedouble == 100, test,
    "weight from the mux input");
  const cJSON *guide = cJSON_GetArrayItem(holders, 1);
  expect(cJSON_IsNull(cJSON_GetObjectItem(guide, "channel")), test, "guide grab has no channel");
  expect(cJSON_IsNull(cJSON_GetObjectItem(guide, "channelUuid")), test,
    "guide grab has no channel uuid");
  expect(cJSON_GetObjectItem(cJSON_GetArrayItem(holders, 2), "weight")->valuedouble == 77, test,
    "own weight wins");
  reply_free(&reply);
}

static void test_tv_state(void) {
  const char *test = "tv state";
  set_up("idle");
  set_tuner(1, APPS_TUNER_TV, ABC_HZ);
  override_path("/api/status/subscriptions", "{\"entries\":[{\"title\":\"HTTP\","
    "\"service\":\"IPTV #1/Freetvbox/226.500 MHz/ABC TV\"}]}");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  const cJSON *tv = tuner_of(reply.json, 1);
  expect_text(text_of(tv, "state"), "tv", test, "state");
  expect_text(text_of(tv, "mux"), "226.500 MHz", test, "TVHeadend mux name");
  expect(cJSON_GetObjectItem(tv, "frequency")->valuedouble == ABC_HZ, test, "frequency");
  const cJSON *holders = cJSON_GetObjectItem(tv, "holders");
  expect(cJSON_GetArraySize(holders) == 1, test, "one holder");
  const cJSON *holder = cJSON_GetArrayItem(holders, 0);
  expect_text(text_of(holder, "kind"), "tv", test, "kind tv");
  expect(cJSON_GetArraySize(holder) == 1, test, "the TV holder has only a kind");
  const cJSON *idle = tuner_of(reply.json, 0);
  expect_text(text_of(idle, "state"), "idle", test, "other tuners idle");
  expect(cJSON_IsNull(cJSON_GetObjectItem(idle, "mux")), test, "idle tuner has no mux");
  expect(cJSON_IsNull(cJSON_GetObjectItem(idle, "frequency")), test,
    "idle tuner hides its last frequency");
  expect(cJSON_GetObjectItem(reply.json, "tunerCount")->valueint == 4, test, "tuner count");
  reply_free(&reply);
}

static void test_malformed_tvheadend(void) {
  const char *test = "malformed TVHeadend JSON";
  set_up("one-live");
  set_tuner(0, APPS_TUNER_TVHEADEND, SEVEN_HZ);
  override_path("/api/mpegts/service/grid", "{\"entries\":[{\"uuid\":123},\"text\",7,"
    "{\"uuid\":\"zz-not-hex\"},{\"uuid\":\"abcdef01\",\"dvb_servicetype\":\"x\",\"sid\":\"y\","
    "\"multiplex\":5,\"multiplex_uuid\":[],\"enabled\":\"no\"}]}");
  override_path("/api/service/streams?uuid=abcdef01", "{\"streams\":{\"index\":1}}");
  override_path("/api/config/load", "[\"not\",\"an\",\"object\"]");
  override_path("/api/channel/grid", "{\"entries\":\"nothing\"}");
  override_path("/api/status/subscriptions", "{\"entries\":[7,null,{\"service\":42},"
    "{\"title\":5,\"service\":\"IPTV #1/Freetvbox/177.500 MHz/7 Sydney\"},"
    "{\"service\":\"no slashes\"},{\"service\":\"IPTV #1/Freetvbox\"}]}");
  override_path("/api/status/inputs", "{\"entries\":[{\"stream\":\"177.500 MHz in Freetvbox\","
    "\"weight\":\"heavy\"}]}");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 200, test, "still answers");
  const cJSON *services = cJSON_GetObjectItem(reply.json, "services");
  expect(cJSON_GetArraySize(services) == 1, test, "only the service with a usable uuid");
  const cJSON *service = cJSON_GetArrayItem(services, 0);
  expect(cJSON_IsNull(cJSON_GetObjectItem(service, "serviceType")), test, "bad type is null");
  expect(cJSON_IsNull(cJSON_GetObjectItem(service, "sid")), test, "bad sid is null");
  expect(cJSON_IsNull(cJSON_GetObjectItem(service, "onid")), test, "unknown mux has no onid");
  expect(cJSON_IsNull(cJSON_GetObjectItem(service, "channelUuid")), test, "no channel");
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(service, "streams")) == 0, test, "no streams");
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(reply.json, "languages")) == 0, test,
    "no languages");
  const cJSON *holders = cJSON_GetObjectItem(tuner_of(reply.json, 0), "holders");
  expect(cJSON_GetArraySize(holders) == 1, test, "one usable subscription");
  const cJSON *holder = cJSON_GetArrayItem(holders, 0);
  expect_text(text_of(holder, "kind"), "other", test, "no title is other");
  expect(cJSON_IsNull(cJSON_GetObjectItem(holder, "weight")), test, "bad weight is null");
  reply_free(&reply);
  set_up("one-live");
  override_path("/api/status/subscriptions", "{\"entries\":[{\"title\":\"HTTP\"");
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 503, test, "cut-off subscriptions give 503");
  reply_free(&reply);
  set_up("one-live");
  override_path("/api/mpegts/mux/grid", "<html>Forbidden</html>");
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 503, test, "unreadable mux grid gives 503");
  reply_free(&reply);
  set_up("one-live");
  override_path("/api/service/streams?uuid=c1a7e0b25d3f4a6e9b8c7d6e5f4a3b21", "{\"streams\":7}");
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  service = service_named(reply.json, "c1a7e0b25d3f4a6e9b8c7d6e5f4a3b21");
  expect(service && cJSON_GetArraySize(cJSON_GetObjectItem(service, "streams")) == 0, test,
    "bad streams give an empty list");
  reply_free(&reply);
}

static void test_tvheadend_down(void) {
  const char *test = "TVHeadend down";
  set_up("one-live");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  override_path("/api/", NULL);
  fake_now = 70000;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 503, test, "503 when subscriptions fail");
  reply_free(&reply);
  const int fetched = all_fetches;
  fake_now = 71000;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 503 && all_fetches == fetched, test, "the failure is cached too");
  reply_free(&reply);
  override_count = 0;
  override_path("/api/service/streams", NULL);
  fake_now = 72000;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  const cJSON *service = service_named(reply.json, "c1a7e0b25d3f4a6e9b8c7d6e5f4a3b22");
  expect(reply.status == 200, test, "answers again");
  expect(service && cJSON_GetArraySize(cJSON_GetObjectItem(service, "streams")) == 4, test,
    "streams kept from the last good read");
  reply_free(&reply);
}

static void test_slow_tvheadend(void) {
  const char *test = "slow TVHeadend";
  set_up("one-live");
  fetch_cost_ms = 200;
  int builds = 0;
  int filled = 0;
  int64_t longest = 0;
  while (builds < 6 && filled < 12) {
    const int64_t started = fake_now;
    struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
    if (fake_now - started > longest) longest = fake_now - started;
    expect(reply.status == 200, test, "every poll answers");
    filled = services_with_streams(reply.json);
    reply_free(&reply);
    builds++;
    fake_now += APPS_TUNERS_FRESH_MS;
  }
  expect(filled == 12, test, "every service gets streams");
  expect(builds <= 3, test, "within three polls");
  expect(longest <= APPS_TUNERS_BUILD_MS, test, "each poll stays inside its time");
  const int fetched = stream_fetches;
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  expect(stream_fetches == fetched, test, "a complete list is kept for a minute");
}

static void test_streams_after_outage(void) {
  const char *test = "streams after an outage";
  set_up("one-live");
  override_path("/api/service/streams", NULL);
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(services_with_streams(reply.json) == 0, test, "no streams while TVHeadend fails");
  reply_free(&reply);
  override_count = 0;
  fake_now = APPS_TUNERS_FRESH_MS;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(services_with_streams(reply.json) == 12, test, "filled on the next poll");
  reply_free(&reply);
}

static void test_languages_after_outage(void) {
  const char *test = "languages after an outage";
  set_up("one-live");
  override_path("/api/config/load", NULL);
  override_path("/api/channel/grid", NULL);
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(reply.json, "languages")) == 0, test,
    "no languages while the config read fails");
  reply_free(&reply);
  const int fetched = stream_fetches;
  override_count = 0;
  fake_now = APPS_TUNERS_FRESH_MS;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  const cJSON *language = cJSON_GetArrayItem(cJSON_GetObjectItem(reply.json, "languages"), 0);
  expect_text(cJSON_IsString(language) ? language->valuestring : "", "eng", test,
    "read on the next poll");
  expect(stream_fetches == fetched, test, "streams already read are kept");
  reply_free(&reply);
}

static void test_poll_time_on_refresh(void) {
  const char *test = "poll time on a catalogue refresh";
  set_up("one-live");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  reply_free(&reply);
  fetch_cost_ms = 200;
  fake_now = APPS_TUNERS_CATALOGUE_MS;
  const int64_t started = fake_now;
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(fake_now - started <= APPS_TUNERS_BUILD_MS, test, "the poll stays inside its time");
  expect(services_with_streams(reply.json) == 12, test, "streams not reached are kept");
  reply_free(&reply);
}

static void test_service_networks(void) {
  const char *test = "service networks";
  set_up("one-live");
  override_path("/api/mpegts/service/grid", "{\"entries\":["
    "{\"uuid\":\"c1a7e0b25d3f4a6e9b8c7d6e5f4a3b21\",\"multiplex\":\"177.500 MHz\","
    "\"multiplex_uuid\":\"3b1f6a2e9c0d4e8f8a7b6c5d4e3f2a10\"},"
    "{\"uuid\":\"8c9d0e1f2a3b4c5d6e7f8091a2b3c4d5\",\"network\":\"My IPTV\","
    "\"multiplex\":\"199.500 MHz\"},"
    "{\"uuid\":\"abcdef0123\",\"multiplex\":\"199.500 MHz\"}]}");
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect_text(text_of(service_named(reply.json, "c1a7e0b25d3f4a6e9b8c7d6e5f4a3b21"), "network"),
    "Freetvbox", test, "box service found through its mux");
  expect_text(text_of(service_named(reply.json, "8c9d0e1f2a3b4c5d6e7f8091a2b3c4d5"), "network"),
    "My IPTV", test, "other network named");
  expect(cJSON_IsNull(cJSON_GetObjectItem(service_named(reply.json, "abcdef0123"), "network")),
    test, "unknown network is null");
  reply_free(&reply);
  set_up("idle");
  reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect_text(text_of(service_named(reply.json, "8c9d0e1f2a3b4c5d6e7f8091a2b3c4d5"), "mux"),
    "199.500 MHz", test, "same mux name style on both networks");
  expect_text(text_of(service_named(reply.json, "c1a7e0b25d3f4a6e9b8c7d6e5f4a3b22"), "network"),
    "Freetvbox", test, "box network from the service grid");
  reply_free(&reply);
}

static int services_with_streams(const cJSON *body) {
  int filled = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(body, "services")) {
    filled += cJSON_GetArraySize(cJSON_GetObjectItem(service, "streams")) > 0;
  }
  return filled;
}

static void test_samples(void) {
  set_up("idle");
  set_tuner(1, APPS_TUNER_FREE, NINE_HZ);
  check_sample("idle");
  set_up("one-live");
  set_tuner(0, APPS_TUNER_TVHEADEND, SEVEN_HZ);
  check_sample("one-live");
  set_up("tv-holding");
  set_tuner(0, APPS_TUNER_TV, ABC_HZ);
  set_tuner(1, APPS_TUNER_TVHEADEND, NINE_HZ);
  check_sample("tv-holding");
  set_up("all-busy");
  set_tuner(0, APPS_TUNER_TV, ABC_HZ);
  set_tuner(1, APPS_TUNER_TVHEADEND, SEVEN_HZ);
  set_tuner(2, APPS_TUNER_TVHEADEND, NINE_HZ);
  set_tuner(3, APPS_TUNER_TVHEADEND, SBS_HZ);
  check_sample("all-busy");
}

static void check_sample(const char *name) {
  char test[64];
  snprintf(test, sizeof test, "sample %s", name);
  char path[160];
  snprintf(path, sizeof path, "%s/apps-tuners-%s.json", SAMPLES, name);
  struct reply reply = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  expect(reply.status == 200, test, "answered");
  if (getenv("APPS_TUNERS_WRITE_SAMPLES")) {
    FILE *file = fopen(path, "w");
    char *text = cJSON_Print(reply.json);
    if (file && text) fprintf(file, "%s\n", text);
    if (file) fclose(file);
    free(text);
  }
  char *sample_text = read_file(path);
  cJSON *sample = sample_text ? cJSON_Parse(sample_text) : NULL;
  expect(sample != NULL, test, "sample file readable");
  expect(cJSON_Compare(sample, reply.json, 1), test, "matches what the code builds");
  cJSON_Delete(sample);
  free(sample_text);
  reply_free(&reply);
}

static void set_up(const char *name) {
  scenario = name;
  fake_now = 0;
  switch_on = 1;
  override_count = 0;
  fetch_delay_ms = 0;
  fetch_cost_ms = 0;
  subscription_fetches = 0;
  stream_fetches = 0;
  all_fetches = 0;
  for (int i = 0; i < 4; i++) {
    fake_tuners[i] = (struct apps_tuner){i + 1, APPS_TUNER_FREE, 0};
  }
  const struct apps_tuners_hooks hooks = {allowed_peer, app_password, read_tuners, measured_height,
    tvheadend_get, clock_ms, VERSION};
  apps_tuners_configure(&hooks);
}

static void set_tuner(int index, enum apps_tuner_holder holder, uint32_t frequency_hz) {
  fake_tuners[index].holder = holder;
  fake_tuners[index].frequency_hz = frequency_hz;
}

static void override_path(const char *prefix, const char *text) {
  if (override_count == OVERRIDE_LIMIT) return;
  overrides[override_count++] = (struct override){prefix, text};
}

static struct reply ask(const char *method, const char *auth, unsigned peer, int from_box) {
  char request[512];
  snprintf(request, sizeof request, "%s " APPS_TUNERS_PATH " HTTP/1.1\r\nHost: box:9990\r\n%s"
    "Accept: application/json\r\n\r\n", method, auth);
  size_t size = 0;
  struct reply reply = {0, NULL, NULL};
  reply.text = apps_tuners_answer(method, request, peer, from_box, &size);
  if (!reply.text) return reply;
  sscanf(reply.text, "HTTP/1.1 %d", &reply.status);
  const char *body = strstr(reply.text, "\r\n\r\n");
  if (body) reply.json = cJSON_Parse(body + 4);
  return reply;
}

static void *ask_in_thread(void *result) {
  *(struct reply *)result = ask("GET", GOOD_AUTH, HOME_PEER, 0);
  return NULL;
}

static void reply_free(struct reply *reply) {
  free(reply->text);
  cJSON_Delete(reply->json);
  reply->text = NULL;
  reply->json = NULL;
}

static const cJSON *tuner_of(const cJSON *body, int index) {
  return cJSON_GetArrayItem(cJSON_GetObjectItem(body, "tuners"), index);
}

static const cJSON *service_named(const cJSON *body, const char *uuid) {
  const cJSON *service;
  cJSON_ArrayForEach(service, cJSON_GetObjectItem(body, "services")) {
    if (!strcmp(text_of(service, "uuid"), uuid)) return service;
  }
  return NULL;
}

static int allowed_peer(unsigned address, int from_this_box) {
  return !from_this_box && (address >> 16) == 0xC0A8;
}

static enum apps_login_state app_password(char *out, size_t size) {
  snprintf(out, size, "%s", switch_on ? PASSWORD : "");
  if (switch_on == 2) return APPS_LOGIN_CHANGING;
  return switch_on ? APPS_LOGIN_ON : APPS_LOGIN_OFF;
}

static int read_tuners(struct apps_tuner *tuners, int limit) {
  tuner_read_at = fake_now;
  const int count = limit < 4 ? limit : 4;
  memcpy(tuners, fake_tuners, sizeof fake_tuners[0] * (size_t)count);
  return count;
}

static unsigned measured_height(const char *service) {
  if (!strcmp(service, "c1a7e0b25d3f4a6e9b8c7d6e5f4a3b21")) return 576;
  if (!strcmp(service, "c1a7e0b25d3f4a6e9b8c7d6e5f4a3b22")) return 1080;
  if (!strcmp(service, "a6bcec2a4a00293298c7aaf4e6be4112")) return 576;
  if (!strcmp(service, "9bfd8412369ab0fb26c7c2c54828b74a")) return 720;
  return 0;
}

static cJSON *tvheadend_get(const char *path, int budget_ms) {
  count(&all_fetches);
  if (!spend(budget_ms)) return NULL;
  if (!strcmp(path, "/api/status/subscriptions")) count(&subscription_fetches);
  if (!strcmp(path, "/api/status/subscriptions")) subscriptions_read_at = fake_now;
  if (!strncmp(path, "/api/service/streams", 20)) count(&stream_fetches);
  if (fetch_delay_ms) {
    const struct timespec wait = {0, fetch_delay_ms * 1000000L};
    nanosleep(&wait, NULL);
  }
  for (int i = 0; i < override_count; i++) {
    if (strncmp(path, overrides[i].prefix, strlen(overrides[i].prefix))) continue;
    return overrides[i].text ? cJSON_Parse(overrides[i].text) : NULL;
  }
  char *text = fixture_text(path);
  cJSON *json = text ? cJSON_Parse(text) : NULL;
  free(text);
  return json;
}

static int spend(int budget_ms) {
  if (!fetch_cost_ms) return 1;
  pthread_mutex_lock(&count_lock);
  const int done = budget_ms >= fetch_cost_ms;
  fake_now += done ? fetch_cost_ms : budget_ms;
  pthread_mutex_unlock(&count_lock);
  return done;
}

static char *fixture_text(const char *path) {
  char file[256] = "";
  const char *uuid = strstr(path, "uuid=");
  if (!strncmp(path, "/api/config/load", 16)) snprintf(file, sizeof file, "config-load");
  else if (!strncmp(path, "/api/mpegts/mux/grid", 20)) snprintf(file, sizeof file, "mux-grid");
  else if (!strncmp(path, "/api/mpegts/service/grid", 24)) {
    snprintf(file, sizeof file, "service-grid");
  }
  else if (!strncmp(path, "/api/channel/grid", 17)) snprintf(file, sizeof file, "channel-grid");
  else if (!strncmp(path, "/api/service/streams", 20) && uuid) {
    snprintf(file, sizeof file, "streams-%s", uuid + 5);
  }
  else if (!strcmp(path, "/api/status/subscriptions")) {
    snprintf(file, sizeof file, "subscriptions-%s", scenario);
  }
  else if (!strcmp(path, "/api/status/inputs")) snprintf(file, sizeof file, "inputs-%s", scenario);
  if (!file[0]) return NULL;
  char full[320];
  snprintf(full, sizeof full, "%s/%s.json", FIXTURES, file);
  return read_file(full);
}

static char *read_file(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  fseek(file, 0, SEEK_END);
  const long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  char *text = size >= 0 ? malloc((size_t)size + 1) : NULL;
  const size_t got = text ? fread(text, 1, (size_t)size, file) : 0;
  fclose(file);
  if (text) text[got] = 0;
  return text;
}

static int64_t clock_ms(void) {
  return fake_now;
}

static void count(int *counter) {
  pthread_mutex_lock(&count_lock);
  (*counter)++;
  pthread_mutex_unlock(&count_lock);
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void expect_text(const char *got, const char *wanted, const char *test, const char *what) {
  if (!strcmp(got, wanted)) return;
  failures++;
  printf("FAIL %s: %s: got \"%s\", wanted \"%s\"\n", test, what, got, wanted);
}

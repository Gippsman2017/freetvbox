#include <stdio.h>
#include <string.h>
#include "guide_grab.h"

static int failures;

static void expect_holds(const char *json, int wanted, const char *test);
static void expect_recording(const char *json, uint32_t frequency_hz, int wanted,
  const char *test);
static void expect_channel(const char *json, uint32_t frequency_hz, const char *wanted,
  const char *test);
static void expect_grab_only(const char *json, uint32_t wanted, const char *test);

int main(void) {
  expect_holds("{\"entries\":[{\"title\":\"epggrab\",\"service\":\"IPTV #1/Freetvbox/226.500 MHz/Raw PID "
    "Subscription\"},{\"title\":\"epggrab\"},{\"title\":\"epggrab\"},{\"title\":\"epggrab\"}]}", 1,
    "boot grab on every tuner");
  expect_holds("{\"entries\":[{\"title\":\"epggrab\"},{\"title\":\"DVR: News\"}]}", 0,
    "recording beside the grab");
  expect_holds("{\"entries\":[{\"title\":\"HTTP\",\"client\":\"curl/8.23.0\"},{\"title\":\"epggrab\"}]}",
    0, "clock stream beside the grab");
  expect_holds("{\"entries\":[{\"service\":\"IPTV #1/Freetvbox/219.500 MHz\"}]}", 0,
    "subscription without a title");
  expect_holds("{\"entries\":[],\"totalCount\":0}", 0, "no subscriptions");
  expect_holds("{}", 0, "no entries list");
  expect_recording("{\"entries\":[{\"title\":\"epggrab\"},{\"title\":\"DVR: News\","
    "\"service\":\"IPTV #1/Freetvbox/226.500 MHz/ABC TV\"}]}", 226500000, 1,
    "recording on the asked mux");
  expect_recording("{\"entries\":[{\"title\":\"DVR: News\","
    "\"service\":\"IPTV #1/Freetvbox/226.500 MHz/ABC TV\"}]}", 191625000, 0,
    "recording on another mux");
  expect_recording("{\"entries\":[{\"title\":\"epggrab\","
    "\"service\":\"IPTV #1/Freetvbox/191.625 MHz/9HD\"}]}", 191625000, 0, "grab on the mux");
  expect_recording("{\"entries\":[{\"title\":\"DVR: News\"}]}", 226500000, 0,
    "recording without a service");
  expect_recording("{}", 226500000, 0, "no entries list for recordings");
  expect_channel("{\"entries\":[{\"title\":\"epggrab\",\"channel\":\"ABC TV\","
    "\"service\":\"IPTV #1/Freetvbox/226.500 MHz/ABC TV\"},{\"title\":\"DVR: News\","
    "\"channel\":\"ABC NEWS\",\"service\":\"IPTV #2/Freetvbox/226.500 MHz/ABC NEWS\"}]}",
    226500000, "ABC NEWS", "channel of the waiting recording");
  expect_channel("{\"entries\":[{\"title\":\"DVR: News\","
    "\"service\":\"IPTV #2/Freetvbox/226.500 MHz/ABC NEWS\"}]}", 226500000, "",
    "recording without a channel name");
  expect_channel("{\"entries\":[{\"title\":\"DVR: News\",\"channel\":\"ABC NEWS\","
    "\"service\":\"IPTV #2/Freetvbox/226.500 MHz/ABC NEWS\"}]}", 177500000, "-",
    "no recording on the mux");
  expect_grab_only("{\"entries\":[{\"title\":\"epggrab\","
    "\"service\":\"IPTV #1/Freetvbox/191.625 MHz/9HD\"}]}", 191625000, "a grab alone on its mux");
  expect_grab_only("{\"entries\":[{\"title\":\"epggrab\","
    "\"service\":\"IPTV #1/Freetvbox/226.500 MHz/ABC TV\"},{\"title\":\"DVR: News\","
    "\"service\":\"IPTV #2/Freetvbox/226.500 MHz/ABC NEWS\"},{\"title\":\"epggrab\","
    "\"service\":\"IPTV #3/Freetvbox/177.500 MHz/7\"}]}", 177500000,
    "skips a grab that shares its mux with a recording");
  expect_grab_only("{\"entries\":[{\"title\":\"epggrab\","
    "\"service\":\"IPTV #1/Freetvbox/226.500 MHz/ABC TV\"},{\"title\":\"DVR: News\","
    "\"service\":\"IPTV #2/Freetvbox/226.500 MHz/ABC NEWS\"}]}", 0, "no grab to cut");
  expect_grab_only("{\"entries\":[{\"title\":\"epggrab\"}]}", 0, "a grab without a service");
  expect_grab_only("{}", 0, "no entries list for grabs");
  if (failures) return 1;
  printf("guide_grab_test: all passed\n");
  return 0;
}

static void expect_holds(const char *json, int wanted, const char *test) {
  cJSON *subscriptions = cJSON_Parse(json);
  const int holds = guide_grab_holds_every_tuner(subscriptions);
  cJSON_Delete(subscriptions);
  if (holds == wanted) return;
  printf("FAIL %s: wanted %d, got %d\n", test, wanted, holds);
  failures++;
}

static void expect_recording(const char *json, uint32_t frequency_hz, int wanted,
  const char *test) {
  cJSON *subscriptions = cJSON_Parse(json);
  const int found = subscriptions_record_on(subscriptions, frequency_hz);
  cJSON_Delete(subscriptions);
  if (found == wanted) return;
  printf("FAIL %s: wanted %d, got %d\n", test, wanted, found);
  failures++;
}

static void expect_channel(const char *json, uint32_t frequency_hz, const char *wanted,
  const char *test) {
  cJSON *subscriptions = cJSON_Parse(json);
  char channel[64] = "-";
  const int found = subscriptions_recording_channel_on(subscriptions, frequency_hz, channel,
    sizeof channel);
  cJSON_Delete(subscriptions);
  const char *got = found ? channel : "-";
  if (!strcmp(got, wanted)) return;
  printf("FAIL %s: wanted \"%s\", got \"%s\"\n", test, wanted, got);
  failures++;
}

static void expect_grab_only(const char *json, uint32_t wanted, const char *test) {
  cJSON *subscriptions = cJSON_Parse(json);
  const uint32_t got = subscriptions_grab_only_frequency(subscriptions);
  cJSON_Delete(subscriptions);
  if (got == wanted) return;
  printf("FAIL %s: wanted %u, got %u\n", test, wanted, got);
  failures++;
}

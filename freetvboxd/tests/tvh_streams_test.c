#include <stdio.h>
#include <string.h>
#include "tvh_streams.h"

static int failures;

static void expect_offer(const char *json, int wanted, const char *what) {
  cJSON *body = cJSON_Parse(json);
  const int offered = tvh_streams_offer_subtitles(cJSON_GetObjectItem(body, "streams"));
  cJSON_Delete(body);
  if (offered == wanted) return;
  printf("FAIL tvh_streams_test: %s (got %d)\n", what, offered);
  failures++;
}

static void check_page_matches_player(void) {
  struct ts_tracks tracks;
  memset(&tracks, 0, sizeof tracks);
  tvh_streams_keep_teletext(&tracks, 576, "TELETEXT");
  tvh_streams_keep_teletext(&tracks, 8993, "TEXTSUB");
  tvh_streams_settle_teletext(&tracks);
  if (tracks.teletext_pid == 576 && tracks.subtitle_page == 0x801) return;
  printf("FAIL tvh_streams_test: page 801 on pid 576 (got pid %u page %x)\n",
    tracks.teletext_pid, tracks.subtitle_page);
  failures++;
}

int main(void) {
  expect_offer("{\"streams\":[{\"pid\":512,\"type\":\"PCR\"},{\"pid\":256,\"type\":\"PMT\"},"
    "{\"pid\":512,\"type\":\"MPEG2VIDEO\"},{\"pid\":650,\"type\":\"MPEG2AUDIO\"},"
    "{\"pid\":576,\"type\":\"TELETEXT\"},{\"pid\":8993,\"type\":\"TEXTSUB\"}]}", 1,
    "teletext with a subtitle page offers subtitles");
  expect_offer("{\"streams\":[{\"pid\":8993,\"type\":\"TEXTSUB\"},"
    "{\"pid\":576,\"type\":\"TELETEXT\"}]}", 1, "stream order does not matter");
  expect_offer("{\"streams\":[{\"pid\":512,\"type\":\"H264\"},{\"pid\":576,\"type\":\"TELETEXT\"}]}",
    0, "teletext without a subtitle page offers none");
  expect_offer("{\"streams\":[{\"pid\":8993,\"type\":\"TEXTSUB\"}]}", 0,
    "a subtitle page without teletext offers none");
  expect_offer("{\"streams\":[{\"pid\":576,\"type\":\"TELETEXT\"},"
    "{\"pid\":4096,\"type\":\"TEXTSUB\"}]}", 0, "a TEXTSUB pid below the page base offers none");
  expect_offer("{\"streams\":[{\"pid\":600,\"type\":\"DVBSUB\"}]}", 0,
    "DVB bitmap subtitles are not played, so they offer none");
  expect_offer("{\"streams\":[{\"pid\":650,\"type\":\"MPEG2AUDIO\"}]}", 0, "radio offers none");
  expect_offer("{\"streams\":[]}", 0, "no streams offer none");
  expect_offer("{}", 0, "a missing streams list offers none");
  expect_offer("{\"streams\":[{\"type\":\"TELETEXT\"},{\"pid\":8993,\"type\":\"TEXTSUB\"}]}", 0,
    "teletext without a pid offers none");
  check_page_matches_player();
  if (failures) return 1;
  printf("tvh_streams_test: all passed\n");
  return 0;
}

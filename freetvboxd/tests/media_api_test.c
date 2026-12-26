#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "captions.h"
#include "durable_save.h"
#include "media_api.h"
#include "media_helper.h"
#include "media_home.h"
#include "media_picture.h"
#include "media_progress.h"
#include "player.h"
#include "settings.h"

const char media_helper_sha256[] = "";
static int failures;
static char last_call[64];

struct film_choices settings_film_choices(void) {
  return (struct film_choices){0};
}

void settings_set_film_choices(const struct film_choices *choices) {
  (void)choices;
}

int settings_prefer_audio_description(void) {
  return 0;
}

void captions_forget_cues(void) {
}

void captions_start_file(void) {
}

void captions_take_file_line(uint32_t start, uint32_t end, const char *text) {
  (void)start;
  (void)end;
  (void)text;
}

void captions_take_cue(uint32_t start, uint32_t end, const char *text) {
  (void)start;
  (void)end;
  (void)text;
}

void player_read(struct player_view *view) {
  memset(view, 0, sizeof *view);
}

void player_set_paused(int paused) {
  snprintf(last_call, sizeof last_call, "paused %d", paused);
}

void player_skip(int seconds) {
  snprintf(last_call, sizeof last_call, "skip %d", seconds);
}

void player_seek_media(unsigned to_ms) {
  snprintf(last_call, sizeof last_call, "seek %u", to_ms);
}

void player_set_audio_track(int index) {
  snprintf(last_call, sizeof last_call, "audio %d", index);
}

void player_choose_subtitles(int id) {
  snprintf(last_call, sizeof last_call, "subtitles %d", id);
}

unsigned player_stop(void) {
  snprintf(last_call, sizeof last_call, "stop");
  return 1;
}

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void test_paths(void) {
  char encoded[256];
  char decoded[64];
  const char *const names[] = {"Films/Show 1.mp4",
    "\xe6\x9d\xb1\xe4\xba\xac.mp4", "bad\xff%25.mp3"};
  for (int i = 0; i < 3; i++) {
    media_path_encode(names[i], encoded, sizeof encoded);
    expect(!media_path_decode(encoded, decoded, sizeof decoded) && !strcmp(decoded, names[i]),
      "a path comes back the same");
  }
  expect(!strcmp(encoded, "bad%FF%2525.mp3"), "encoded text");
  expect(media_path_decode("a%0", decoded, sizeof decoded) &&
    media_path_decode("a%00b", decoded, sizeof decoded) &&
    media_path_decode("a%zz", decoded, sizeof decoded), "bad codes are refused");
}

static void test_targets(void) {
  struct media_target target;
  cJSON *good = cJSON_Parse("{\"place\":\"usb-sdb1\",\"path\":\"a%20b.mp4\"}");
  expect(!media_target_read(good, &target) && !strcmp(target.path, "a b.mp4"), "a target");
  cJSON_Delete(good);
  cJSON *top = cJSON_Parse("{\"place\":\"usb-sdb1\"}");
  expect(!media_target_read(top, &target) && !target.path[0], "no path is the top folder");
  cJSON_Delete(top);
  cJSON *bad = cJSON_Parse("{\"path\":\"a\"}");
  expect(media_target_read(bad, &target), "a place is needed");
  cJSON_Delete(bad);
}

static void test_control(void) {
  static const char *const calls[][2] = {
    {"{\"action\":\"pause\"}", "paused 1"},
    {"{\"action\":\"pause\",\"value\":0}", "paused 0"},
    {"{\"action\":\"pause\",\"value\":5}", "paused 1"},
    {"{\"action\":\"skip\",\"value\":-10}", "skip -10"},
    {"{\"action\":\"seek\",\"value\":5000}", "seek 5000"},
    {"{\"action\":\"audio\",\"value\":1}", "audio 1"},
    {"{\"action\":\"subtitles\",\"value\":2}", "subtitles 2"}, {"{\"action\":\"stop\"}", "stop"},
  };
  for (size_t i = 0; i < sizeof calls / sizeof calls[0]; i++) {
    cJSON *request = cJSON_Parse(calls[i][0]);
    expect(!media_control(request) && !strcmp(last_call, calls[i][1]), calls[i][1]);
    cJSON_Delete(request);
  }
  cJSON *wrong = cJSON_Parse("{\"action\":\"seek\",\"value\":-1}");
  expect(media_control(wrong), "no seek before the start");
  cJSON_Delete(wrong);
}

static void test_facts(void) {
  static struct media_facts facts;
  const char *text = "{\"kind\":\"video\",\"plays\":true,\"refusal\":\"\",\"length_ms\":61000,"
    "\"title\":\"T\",\"artist\":\"\",\"album\":\"\",\"video\":{\"codec\":\"hevc\",\"width\":1920,"
    "\"height\":1080,\"rate\":25,\"waits_for_box_test\":true},\"first_audio\":1,\"audio\":["
    "{\"index\":0,\"codec\":\"cook\",\"channels\":2,\"action\":\"refuse\",\"language\":\"eng\"},"
    "{\"index\":1,\"codec\":\"dts\",\"channels\":6,\"action\":\"convert\",\"default\":true,\"language\":\"fre\"}],"
    "\"subtitles\":[{\"index\":0,\"forced\":true,\"hearing_impaired\":true,"
    "\"commentary\":true,\"language\":\"eng\"}]}";
  expect(!media_facts_read(text, &facts) && facts.kind == MEDIA_VIDEO && facts.plays &&
    facts.length_ms == 61000 && facts.width == 1920 && facts.waits_for_box_test, "video facts");
  expect(facts.audio_count == 2 && !facts.audio[0].plays && facts.audio[1].plays &&
    facts.first_audio == 1 && facts.subtitle_count == 1, "tracks");
  expect(!facts.audio[0].first_choice && facts.audio[1].first_choice && !facts.audio[1].forced &&
    facts.subtitles[0].forced && facts.subtitles[0].hearing_impaired &&
    facts.subtitles[0].commentary && !facts.subtitles[0].first_choice, "marks of the tracks");
  expect(!media_facts_read("{\"plays\":true,\"length_ms\":1e300,\"first_audio\":-1e53,"
    "\"video\":{\"width\":1e53,\"height\":-7}}", &facts) && !facts.width && !facts.height &&
    !facts.first_audio && !facts.length_ms, "numbers out of range");
  expect(media_facts_read("", &facts) && media_facts_read("[1]", &facts), "no facts");
  char *json = media_facts_json(&facts, 0);
  expect(json && strstr(json, "\"kind\":"), "facts as JSON");
  free(json);
}

static void test_home(void) {
  const char *text = "{\"servers\":[{\"name\":\"Study PC\",\"id\":\"uuid:1\","
    "\"control\":\"http://192.0.2.9:80/c\"},{\"name\":\"No control\",\"id\":\"uuid:2\"}]}";
  char path[64];
  snprintf(path, sizeof path, "/tmp/freetvbox-media-home-test-%d", (int)getpid());
  media_home_use(path);
  expect(!media_home_take_servers(text), "servers are read");
  struct media_place places[4];
  expect(media_home_places(places, 4) == 1 && !strcmp(places[0].name, "Study PC") &&
    places[0].readable && media_place_is_home(places[0].id), "a server is a place");
  char id[MEDIA_PLACE_ID];
  snprintf(id, sizeof id, "%s", places[0].id);
  expect(media_home_present(id), "present");
  media_home_leave_out("192.0.2.9");
  expect(!media_home_take_servers(text) && !media_home_places(places, 4),
    "the server of this box is left out");
  media_home_leave_out("192.0.2.50");
  expect(!media_home_take_servers(text) && media_home_places(places, 4) == 1,
    "other servers stay");
  expect(!media_home_take_servers("{\"servers\":[]}") && !media_home_places(places, 4),
    "a server that was never opened goes when it leaves");
  FILE *file = fopen(path, "w");
  fprintf(file, "%s\thttp://192.0.2.9:80/c\tStudy PC\nbroken line\n", id);
  fclose(file);
  media_home_use(path);
  expect(!media_home_take_servers("{\"servers\":[]}") && media_home_places(places, 4) == 1 &&
    !places[0].readable && places[0].opened_before, "an opened server stays, not on the network");
  expect(!media_home_forget(id) && !media_home_places(places, 4), "forgotten");
  expect(media_home_take_servers("nothing"), "no answer changes nothing");
  durable_save_flush();
  unlink(path);
}

static void test_home_listing(void) {
  struct media_listing listing;
  const char *text = "{\"entries\":["
    "{\"id\":\"9/a%b\",\"title\":\"Trip 10\",\"kind\":\"video\",\"bytes\":5000000000,"
    "\"seconds\":60,\"date\":\"2026-11-14T10:00:00\",\"address\":\"http://192.0.2.9/9\"},"
    "{\"id\":\"8\",\"title\":\"Trip 2\",\"kind\":\"photo\",\"bytes\":4,"
    "\"artist\":\"A\",\"album\":\"\"},"
    "{\"id\":\"7\",\"title\":\"Zoo\",\"kind\":\"folder\",\"children\":8},"
    "{\"id\":\"6\",\"title\":\"Odd\",\"kind\":\"else\"}],\"more\":true}";
  expect(media_home_read_listing(text, &listing) == MEDIA_OK && listing.count == 3 &&
    listing.more && listing.names_are_paths, "a listing from a server");
  media_listing_sort(&listing, MEDIA_BY_NAME);
  expect(!strcmp(listing.entries[0].title, "Zoo") && !strcmp(listing.entries[1].title, "Trip 2") &&
    !strcmp(listing.entries[2].name, "9/a%b") && listing.entries[2].bytes == 5000000000LL &&
    listing.entries[2].seconds == 60 && listing.entries[2].modified > 1700000000,
    "titles sort like file names");
  expect(listing.entries[0].children == 8 && listing.entries[1].children == -1 &&
    listing.entries[1].artist && !strcmp(listing.entries[1].artist, "A") &&
    !listing.entries[1].album, "item count, artist and album");
  media_listing_free(&listing);
  expect(media_home_read_listing("{}", &listing) == MEDIA_UNREADABLE, "no listing");
}

static void test_bitmap(void) {
  uint32_t pixels[2] = {0xff112233, 0xff445566};
  const struct picture picture = {2, 1, pixels};
  size_t size = 0;
  unsigned char *file = media_picture_bitmap(&picture, &size);
  expect(file && size == 62 && !memcmp(file, "BM", 2) && file[54] == 0x33 && file[58] == 0x66,
    "a bitmap file");
  free(file);
}

static void test_progress(void) {
  char path[64];
  snprintf(path, sizeof path, "/tmp/freetvbox-media-progress-test-%d", (int)getpid());
  media_progress_use(path);
  struct media_progress progress;
  media_progress_note(100, "film.mp4", 5000, 3600000);
  expect(!media_progress_find(100, "film.mp4", &progress), "a short look keeps nothing");
  media_progress_note(100, "film.mp4", 600000, 3600000);
  expect(media_progress_find(100, "film.mp4", &progress) &&
    progress.position_seconds == 600, "a place in a film");
  expect(!media_progress_find(101, "film.mp4", &progress), "another size is another file");
  media_progress_note(100, "film.mp4", 3590000, 3600000);
  expect(media_progress_find(100, "film.mp4", &progress) && progress.finished &&
    !progress.position_seconds, "the end counts as watched");
  media_progress_note_finished(7, "short.mp4", 40000);
  expect(media_progress_find(7, "short.mp4", &progress) && progress.finished, "a short video");
  media_progress_note_refusal(9, "x.wmv", "video_codec");
  for (int i = 0; i < MEDIA_PROGRESS_LIMIT + 50; i++) {
    media_progress_note(1000 + i, "many.mp4", 60000, 3600000);
  }
  expect(!media_progress_find(100, "film.mp4", &progress), "the oldest goes at the limit");
  media_progress_note_refusal(9, "x.wmv", "video_codec");
  durable_save_flush();
  media_progress_use(path);
  expect(media_progress_find(9, "x.wmv", &progress) && !strcmp(progress.refusal, "video_codec"),
    "a file that can't play is remembered after a restart");
  expect(media_progress_find(2040, "many.mp4", &progress) && progress.position_seconds == 60 &&
    !progress.refusal[0], "a place is remembered after a restart");
  unlink(path);
}

int main(void) {
  test_paths();
  test_targets();
  test_control();
  test_facts();
  test_home();
  test_home_listing();
  test_bitmap();
  test_progress();
  if (failures) return 1;
  printf("media api tests passed\n");
  return 0;
}

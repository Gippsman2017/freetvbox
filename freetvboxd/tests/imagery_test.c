#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "freeview.h"
#include "logo_cache.h"
#include "picture.h"

#define EIGHT_PM_UTC 1765396800
#define IMAGE "http://img-store-prod.switch.tv/images/"

static int failures;

static void expect(int condition, const char *test, const char *what);
static void expect_text(const char *actual, const char *wanted, const char *test);
static void test_times(void);
static void test_title_matching(void);
static void test_channels(void);
static void test_listings(void);
static void test_episode_text(void);
static void test_jpeg(void);
static void test_scaling(void);
static void test_ppm(void);
static void test_logo_cache(void);
static struct freeview_listing listing_of(int season, int episode, int news, int64_t start);

static const char channels_json[] =
  "{\"data\":["
  "{\"lcn\":2,\"dvb_triplet\":\"1010:0221:0221\",\"related\":{\"images\":["
  "{\"url\":\"" IMAGE "a/ABC-light.png\",\"tags\":[\"channel-logo-light-bg\"]},"
  "{\"url\":\"" IMAGE "a/ABC.png\",\"tags\":[\"channel-logo-dark-bg\"]}]}},"
  "{\"lcn\":200,\"dvb_triplet\":\"1010:0221:0230\",\"related\":{\"images\":[]}},"
  "{\"lcn\":7,\"dvb_triplet\":\"1013:0502:0520\",\"related\":{\"images\":["
  "{\"url\":\"http://evil.example/x.png\",\"tags\":[\"channel-logo-dark-bg\"]}]}}"
  "]}";

static const char listings_json[] =
  "{\"data\":["
  "{\"start\":\"2025-12-10T20:00:00+00:00\",\"title\":\"Hard Quiz\",\"episode_id\":\"e2\","
  "\"related\":{\"episodes\":["
  "{\"id\":\"e1\",\"episode_number\":\"1\",\"related\":{\"images\":[{\"url\":\"" IMAGE "x/wrong.jpg\"}]}},"
  "{\"id\":\"e2\",\"episode_number\":\"40\",\"categories\":[\"genres/Entertainment\","
  "\"season_number/5\"],\"related\":{\"images\":[{\"url\":\"" IMAGE "x/quiz.jpg\"}]}}],"
  "\"shows\":[{\"related\":{\"images\":[{\"url\":\"" IMAGE "x/quiz-show.jpg\"}]}}]}},"
  "{\"start\":\"2025-12-10T20:30:00Z\",\"title\":\"ABC News\",\"related\":{\"episodes\":["
  "{\"episode_number\":28,\"categories\":[\"genres/News & Current Affairs\","
  "\"season_number/2025\"],\"related\":{\"images\":[{\"url\":\"" IMAGE "x/card.jpg\"}]}}],"
  "\"shows\":[{\"related\":{\"images\":[{\"url\":\"" IMAGE "x/news.png\"}]}}]}},"
  "{\"start\":\"2025-12-10T21:00:00Z\",\"title\":\"Gardening Australia\",\"related\":{\"episodes\":["
  "{\"episode_number\":3,\"categories\":[\"season_number/36\"],"
  "\"related\":{\"images\":[{\"url\":\"" IMAGE "x/card.jpg\"}]}}],"
  "\"shows\":[{\"related\":{\"images\":[{\"url\":\"" IMAGE "x/garden.jpg\"}]}}]}},"
  "{\"start\":\"not a time\",\"title\":\"Broken\"}"
  "]}";

int main(void) {
  test_times();
  test_title_matching();
  test_channels();
  test_listings();
  test_episode_text();
  test_jpeg();
  test_scaling();
  test_ppm();
  test_logo_cache();
  if (failures) {
    printf("%d imagery test failure(s)\n", failures);
    return 1;
  }
  printf("imagery tests passed\n");
  return 0;
}

static void test_times(void) {
  int64_t moment = 0;
  expect(!freeview_parse_time("2025-12-10T20:00:00Z", &moment) && moment == EIGHT_PM_UTC,
    "times", "reads UTC");
  expect(!freeview_parse_time("2025-12-11T07:00:00+11:00", &moment) && moment == EIGHT_PM_UTC,
    "times", "applies offsets");
  expect(freeview_parse_time("2025-12-10 20:00", &moment), "times", "rejects malformed text");
  char text[32];
  freeview_format_time(EIGHT_PM_UTC, text, sizeof text);
  expect_text(text, "2025-12-10T20:00:00Z", "times");
}

static void test_title_matching(void) {
  char key[UI_LONG_TEXT];
  freeview_title_key("The Dish (2000)", key, sizeof key);
  expect_text(key, "dish", "title key");
  freeview_title_key("Law & Order: SVU", key, sizeof key);
  expect_text(key, "law and order svu", "title key");
  expect(freeview_titles_agree("The Hard Quiz", "Hard Quiz"), "titles", "ignores leading The");
  expect(freeview_titles_agree("Hard Quiz Kids", "Hard Quiz"), "titles", "accepts a longer title");
  expect(freeview_titles_agree("Grand Designs Australia Revisited", "Grand Designs Australia"),
    "titles", "accepts shared words");
  expect(!freeview_titles_agree("ABC News", "Hard Quiz"), "titles", "rejects other titles");
}

static void test_channels(void) {
  struct freeview_channel channels[4];
  const int count = freeview_parse_channels(channels_json, channels, 4);
  expect(count == 3, "channels", "reads every channel");
  const struct freeview_channel *abc = freeview_channel_numbered(channels, count, 2);
  expect(abc && !strcmp(abc->triplet, "1010:0221:0221"), "channels", "finds by channel number");
  expect_text(abc ? abc->logo_url : "", "https://img-store-prod.switch.tv/images/a/ABC.png",
    "channels logo");
  const struct freeview_channel *radio = freeview_channel_numbered(channels, count, 200);
  expect(radio && !radio->logo_url[0], "channels", "leaves radio without a logo");
  const struct freeview_channel *other = freeview_channel_numbered(channels, count, 7);
  expect(other && !other->logo_url[0], "channels", "drops logos from other hosts");
  expect(!freeview_safe_url("https://img-store-prod.switch.tv/a b.jpg"), "urls", "rejects spaces");
  expect(!freeview_safe_url("https://img-store-prod.switch.tv/a.jpg?x=1"), "urls", "rejects queries");
}

static void test_listings(void) {
  static struct freeview_listing listings[8];
  const int count = freeview_parse_listings(listings_json, listings, 8);
  expect(count == 3, "listings", "skips listings without a start time");
  const struct freeview_listing *quiz = freeview_match(listings, count, EIGHT_PM_UTC + 240,
    "Hard Quiz");
  expect(quiz == &listings[0], "listings", "matches within five minutes");
  expect(!freeview_match(listings, count, EIGHT_PM_UTC + 420, "Hard Quiz"), "listings",
    "rejects starts more than five minutes apart");
  expect(!freeview_match(listings, count, EIGHT_PM_UTC + 1800, "Hard Quiz"), "listings",
    "rejects other titles at the same time");
  expect_text(quiz ? freeview_picture_url(quiz) : "",
    "https://img-store-prod.switch.tv/images/x/quiz.jpg", "listings episode picture");
  expect_text(freeview_picture_url(&listings[2]),
    "https://img-store-prod.switch.tv/images/x/garden.jpg", "listings shared card");
  expect(!freeview_picture_url(&listings[1]), "listings", "skips shared cards and PNG pictures");
  char text[UI_TEXT];
  freeview_episode_text(&listings[0], text, sizeof text);
  expect_text(text, "Episode 40 of Season 5", "listings episode text");
}

static void test_episode_text(void) {
  char text[UI_TEXT];
  struct freeview_listing listing = listing_of(5, 40, 0, EIGHT_PM_UTC);
  freeview_episode_text(&listing, text, sizeof text);
  expect_text(text, "Episode 40 of Season 5", "episode text");
  listing = listing_of(2025, 12, 0, EIGHT_PM_UTC);
  freeview_episode_text(&listing, text, sizeof text);
  expect_text(text, "Episode 12", "episode text year season");
  listing = listing_of(25, 3, 0, EIGHT_PM_UTC);
  freeview_episode_text(&listing, text, sizeof text);
  expect_text(text, "Episode 3", "episode text short year season");
  listing = listing_of(36, 0, 0, EIGHT_PM_UTC);
  freeview_episode_text(&listing, text, sizeof text);
  expect_text(text, "Season 36", "episode text season only");
  listing = listing_of(2025, 252, 1, EIGHT_PM_UTC);
  freeview_episode_text(&listing, text, sizeof text);
  expect_text(text, "", "episode text news");
}

static void test_jpeg(void) {
  static const unsigned char header[] = {
    0xff, 0xd8, 0xff, 0xe0, 0x00, 0x04, 0x00, 0x00, 0xff, 0xc0, 0x00, 0x11, 0x08,
    0x08, 0x70, 0x0f, 0x00, 0x03,
  };
  int width = 0, height = 0;
  expect(!picture_jpeg_size(header, sizeof header, &width, &height) && width == 3840 &&
    height == 2160, "jpeg", "reads the frame size");
  expect(picture_jpeg_scale(3840, 2160, 902, 400) == 4, "jpeg", "quarters 4K pictures");
  expect(picture_jpeg_scale(1920, 1080, 902, 400) == 2, "jpeg", "halves HD pictures");
  expect(picture_jpeg_scale(1280, 720, 902, 400) == 1, "jpeg", "keeps small pictures whole");
}

static void test_scaling(void) {
  struct picture source;
  static unsigned char rgba[40 * 10 * 4];
  for (int i = 0; i < 40 * 10; i++) {
    rgba[i * 4] = 255;
    rgba[i * 4 + 3] = 255;
  }
  expect(!picture_from_rgba(rgba, 40, 10, &source), "scaling", "converts RGBA");
  uint32_t contained[20 * 20];
  picture_contain(&source, contained, 20, 20);
  expect(contained[0] == 0 && contained[19 * 20] == 0, "scaling", "pads with transparency");
  expect(contained[10 * 20 + 10] == 0xffff0000, "scaling", "keeps colour in the middle");
  uint32_t covered[20 * 20];
  picture_cover(&source, covered, 20, 20);
  expect(covered[0] == 0xffff0000 && covered[399] == 0xffff0000, "scaling", "fills the target");
  picture_free(&source);
}

static void test_ppm(void) {
  static const unsigned char ppm[] = "P6\n# comment\n2 1\n255\n\x10\x20\x30\x40\x50\x60";
  struct picture picture;
  expect(!picture_parse_ppm(ppm, sizeof ppm - 1, &picture) && picture.width == 2 &&
    picture.pixels[1] == 0xff405060, "ppm", "reads pixels");
  picture_free(&picture);
  expect(picture_parse_ppm(ppm, 12, &picture) != 0, "ppm", "rejects short files");
}

static struct freeview_listing listing_of(int season, int episode, int news, int64_t start) {
  struct freeview_listing listing;
  memset(&listing, 0, sizeof listing);
  listing.season = season;
  listing.episode = episode;
  listing.news = news;
  listing.start = start;
  return listing;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}

static void expect_text(const char *actual, const char *wanted, const char *test) {
  if (!strcmp(actual, wanted)) return;
  printf("FAIL %s: got \"%s\", wanted \"%s\"\n", test, actual, wanted);
  failures++;
}

static int cache_file_exists(const char *directory, const char *kind, const char *url) {
  char path[256];
  logo_cache_path(directory, kind, url, path, sizeof path);
  return !access(path, F_OK);
}

static void touch_cache_file(const char *directory, const char *kind, const char *url) {
  char path[256];
  logo_cache_path(directory, kind, url, path, sizeof path);
  FILE *file = fopen(path, "wb");
  if (file) fclose(file);
}

static void test_logo_cache(void) {
  char directory[] = "/tmp/freetvbox-logo-cache-XXXXXX";
  if (!mkdtemp(directory)) {
    expect(0, "logo cache", "creates a directory");
    return;
  }
  struct freeview_channel channels[2] = {0};
  snprintf(channels[0].logo_url, sizeof channels[0].logo_url, "%sa/ABC.png", IMAGE);
  snprintf(channels[1].logo_url, sizeof channels[1].logo_url, "%sa/SBS.png", IMAGE);
  const char *old_url = IMAGE "a/OLD.png";
  const char *kinds[] = {"logo", "logo-large"};
  for (int i = 0; i < 2; i++) {
    touch_cache_file(directory, kinds[i], channels[0].logo_url);
    touch_cache_file(directory, kinds[i], channels[1].logo_url);
    touch_cache_file(directory, kinds[i], old_url);
  }
  touch_cache_file(directory, "picture", old_url);
  const int removed = logo_cache_remove_unlisted(directory, channels, 2);
  expect(removed == 2, "logo cache", "removes both sizes of an unlisted logo");
  expect(!cache_file_exists(directory, "logo", old_url), "logo cache", "deletes the old logo");
  expect(!cache_file_exists(directory, "logo-large", old_url), "logo cache",
    "deletes the old large logo");
  expect(cache_file_exists(directory, "logo", channels[0].logo_url), "logo cache",
    "keeps a listed logo");
  expect(cache_file_exists(directory, "logo-large", channels[1].logo_url), "logo cache",
    "keeps a listed large logo");
  expect(cache_file_exists(directory, "picture", old_url), "logo cache", "leaves pictures alone");
  char command[320];
  snprintf(command, sizeof command, "rm -rf %s", directory);
  if (system(command)) expect(0, "logo cache", "removes the test directory");
}

#include <stdio.h>
#include <string.h>
#include "ui_media_rules.h"

static int failures;

static void expect(int passed, const char *check) {
  if (passed) return;
  printf("FAIL %s\n", check);
  failures++;
}

static void expect_text(const char *got, const char *wanted, const char *check) {
  if (!strcmp(got, wanted)) return;
  printf("FAIL %s: got \"%s\", wanted \"%s\"\n", check, got, wanted);
  failures++;
}

static struct ui_media_place stick(const char *id, int readable) {
  struct ui_media_place place = {.readable = readable, .bytes = 30752636928, .maker = "SanDisk"};
  snprintf(place.id, sizeof place.id, "%s", id);
  return place;
}

static void check_stick_notices(void) {
  struct ui_stick_watch watch = {0};
  struct ui_media_place places[3] = {stick("usb-sda1", 1)};
  expect(ui_stick_watch_step(&watch, places, 1, 1000) < 0, "a stick that was in at start is silent");
  places[1] = stick("usb-sdb1", 1);
  expect(ui_stick_watch_step(&watch, places, 2, 9000) < 0,
    "a stick that shows late at start is silent");
  expect(ui_stick_watch_step(&watch, places, 2, 40000) < 0, "and it stays silent");
  places[2] = stick("usb-sdc1", 1);
  expect(ui_stick_watch_step(&watch, places, 3, 41000) == 2, "a new stick is ready at once");
  expect(ui_stick_watch_step(&watch, places, 3, 42000) < 0, "one stick gives one notice");
  places[2] = stick("usb-sdd1", 0);
  expect(ui_stick_watch_step(&watch, places, 3, 50000) < 0, "an unmounted stick waits");
  expect(ui_stick_watch_step(&watch, places, 3, 55000) < 0, "and still waits after 5 seconds");
  expect(!ui_stick_settled(&watch, &places[2], 55000), "its row waits too");
  places[2].readable = 1;
  expect(ui_stick_settled(&watch, &places[2], 55000), "a readable stick shows at once");
  expect(ui_stick_watch_step(&watch, places, 3, 56000) == 2, "a slow mount is a ready stick");
  places[2] = stick("usb-sde1", 0);
  ui_stick_watch_step(&watch, places, 3, 60000);
  expect(ui_stick_watch_step(&watch, places, 3, 73000) == 2, "a stick that never mounts is told");
  expect(ui_stick_watch_step(&watch, places, 3, 74000) < 0, "and told once");
  expect(ui_stick_settled(&watch, &places[2], 73000), "and its row shows");
  ui_stick_watch_step(&watch, places, 2, 80000);
  expect(ui_stick_watch_step(&watch, places, 3, 81000) < 0 &&
    ui_stick_watch_step(&watch, places, 3, 94000) == 2, "a stick that comes back is new again");
  struct ui_media_place home = {.home = 1, .readable = 1, .id = "dlna-1"};
  expect(ui_stick_watch_step(&watch, &home, 1, 99000) < 0, "a home device gives no notice");
  expect_text(ui_stick_notice_text(ui_stick_notice_of(1, 1, 0)),
    "USB stick ready: Recordings › Your media", "media only");
  expect_text(ui_stick_notice_text(ui_stick_notice_of(1, 0, 1)),
    "USB stick ready: Games › Your games", "games only");
  expect_text(ui_stick_notice_text(ui_stick_notice_of(1, 1, 1)),
    "USB stick ready: see Your media and Your games", "both");
  expect_text(ui_stick_notice_text(ui_stick_notice_of(1, 0, 0)),
    "No videos, music, photos or games on this USB stick", "nothing");
  expect_text(ui_stick_notice_text(ui_stick_notice_of(0, 1, 1)),
    "This USB stick can't be read: see Your media", "unreadable");
}

static void check_pin(void) {
  struct ui_parental parental = {.pin_set = 1, .limit = UI_LIMIT_PG};
  expect(ui_media_needs_pin(&parental, UI_MEDIA_KIND_VIDEO, 600),
    "a video needs the PIN with a rating limit, whatever the unrated switch says");
  expect(!ui_media_needs_pin(&parental, UI_MEDIA_KIND_MUSIC, 600), "music needs no PIN");
  expect(!ui_media_needs_pin(&parental, UI_MEDIA_KIND_PHOTO, 600), "photos need no PIN");
  parental.hours = (struct ui_pin_hours){1, 6 * 60, 20 * 60};
  expect(ui_media_needs_pin(&parental, UI_MEDIA_KIND_VIDEO, 7 * 60), "inside the PIN hours");
  expect(!ui_media_needs_pin(&parental, UI_MEDIA_KIND_VIDEO, 21 * 60), "outside the PIN hours");
  expect(ui_media_needs_pin(&parental, UI_MEDIA_KIND_VIDEO, UI_MINUTE_UNKNOWN),
    "with no clock the PIN is needed");
  parental = (struct ui_parental){.pin_set = 1};
  expect(!ui_media_needs_pin(&parental, UI_MEDIA_KIND_VIDEO, 600), "no controls, no PIN");
  parental = (struct ui_parental){.limit = UI_LIMIT_PG};
  expect(!ui_media_needs_pin(&parental, UI_MEDIA_KIND_VIDEO, 600), "no PIN is set");
}

static void check_unlock_keys(void) {
  struct ui_media_play file = {.place = "usb-sdb1", .path = "Films/Beach.mp4"};
  char first[UI_UNLOCK_KEY_SIZE];
  char other[UI_UNLOCK_KEY_SIZE];
  ui_media_unlock_key(&file, INT64_MAX, UINT32_MAX, first, sizeof first);
  expect(strlen(first) == strlen("media:") + 16 + 1 + 16 + 1 + 8, "the longest key fits");
  ui_media_unlock_key(&file, 5, 1, first, sizeof first);
  ui_media_unlock_key(&file, 5, 1, other, sizeof other);
  expect(!strcmp(first, other), "one file has one key");
  ui_media_unlock_key(&file, 5, 2, other, sizeof other);
  expect(strcmp(first, other), "a stick that comes back has new keys");
  ui_media_unlock_key(&file, 6, 1, other, sizeof other);
  expect(strcmp(first, other), "another size is another file");
  snprintf(file.path, sizeof file.path, "Other/Beach.mp4");
  ui_media_unlock_key(&file, 5, 1, other, sizeof other);
  expect(strcmp(first, other), "the same name in another folder is another file");
  file = (struct ui_media_play){.place = "usb-sdc1", .path = "Films/Beach.mp4"};
  ui_media_unlock_key(&file, 5, 1, other, sizeof other);
  expect(strcmp(first, other), "the same path on another stick is another file");
  struct ui_media_place before[2] = {stick("usb-sdb1", 1), {.home = 1, .id = "dlna-1"}};
  struct ui_media_place after[2] = {stick("usb-sdb1", 1), stick("usb-sdc1", 1)};
  expect(!ui_media_stick_changed(before, 2, after, 2), "a second stick changes nothing");
  expect(ui_media_stick_changed(before, 2, after, 0), "a stick that leaves is a change");
  after[0].bytes++;
  expect(ui_media_stick_changed(before, 2, after, 2), "another stick in the same place is a change");
}

static void check_order(void) {
  expect(ui_media_next(2, 4, 1, 0) == 3, "the next track");
  expect(ui_media_next(3, 4, 1, 0) < 0, "nothing after the last track");
  expect(ui_media_next(3, 4, 1, 1) == 0, "repeat goes back to the start");
  expect(ui_media_next(0, 4, -1, 1) == 3, "repeat goes back to the end");
  expect(ui_media_next(0, 0, 1, 1) < 0, "an empty list has no next");
  int order[50];
  int seen[50] = {0};
  ui_media_fill_order(order, 50, 7, 1, 12345);
  expect(order[0] == 7, "shuffle starts at the chosen file");
  for (int i = 0; i < 50; i++) seen[order[i]]++;
  int each_once = 1;
  int moved = 0;
  for (int i = 0; i < 50; i++) {
    each_once = each_once && seen[i] == 1;
    moved += order[i] != i;
  }
  expect(each_once, "shuffle keeps each file once");
  expect(moved > 30, "shuffle changes the order");
  ui_media_fill_order(order, 50, -1, 0, 1);
  expect(order[0] == 0 && order[49] == 49, "no shuffle keeps the order");
}

static void check_texts(void) {
  char text[UI_MEDIA_PATH];
  struct ui_media_place place = stick("usb-sdb1", 1);
  ui_media_place_line(&place, text, sizeof text);
  expect_text(text, "SANDISK · 28GB", "a stick");
  place.readable = 0;
  ui_media_place_line(&place, text, sizeof text);
  expect_text(text, "Can't be read", "an unreadable stick");
  place = (struct ui_media_place){.home = 1, .readable = 1, .name = "Study PC"};
  ui_media_place_line(&place, text, sizeof text);
  expect_text(text, "On your home network (DLNA)", "a home device");
  expect(!ui_media_place_is_drive(&place) && !ui_media_place_away(&place), "a computer");
  place.readable = 0;
  ui_media_place_line(&place, text, sizeof text);
  expect_text(text, "Not on the network now", "a device that is away");
  expect(ui_media_place_away(&place), "a device that is away is away");
  snprintf(place.name, sizeof place.name, "Family network drive");
  expect(ui_media_place_is_drive(&place), "a drive");
  snprintf(place.name, sizeof place.name, "Jonas's laptop");
  expect(!ui_media_place_is_drive(&place), "NAS inside a name is no drive");
  struct ui_media_item item = {.name = "Surf comp final.mp4", .kind = UI_MEDIA_KIND_VIDEO,
    .bytes = 1400000000, .children = UI_MEDIA_UNKNOWN};
  ui_media_title(&item, text, sizeof text);
  expect_text(text, "Surf comp final", "a title has no ending");
  ui_media_item_line(&item, text, sizeof text);
  expect_text(text, "Video · 1.4GB", "a video line");
  ui_media_item_end(&item, text, sizeof text);
  expect_text(text, "", "a video that was never played");
  item.seconds = 2840;
  item.position_seconds = 1750;
  ui_media_item_end(&item, text, sizeof text);
  expect_text(text, "18 min left", "minutes left round as in Recordings");
  item.seconds = 9000;
  item.position_seconds = 60;
  ui_media_item_end(&item, text, sizeof text);
  expect_text(text, "2h 29 min left", "hours left");
  snprintf(item.refusal, sizeof item.refusal, "video_codec");
  ui_media_item_end(&item, text, sizeof text);
  expect_text(text, "Can't play", "a refused file");
  item = (struct ui_media_item){.name = "Headland.mp3", .kind = UI_MEDIA_KIND_MUSIC,
    .artist = "The Salt Flats", .album = "Low Tide", .seconds = 245, .bytes = 400000};
  ui_media_item_line(&item, text, sizeof text);
  expect_text(text, "The Salt Flats · Low Tide", "a track line");
  ui_media_item_end(&item, text, sizeof text);
  expect_text(text, "4:05", "a track length");
  item.artist = item.album = NULL;
  ui_media_item_line(&item, text, sizeof text);
  expect_text(text, "Music · 400KB", "a track with no tags");
  item = (struct ui_media_item){.name = "Dr. No", .kind = UI_MEDIA_KIND_FOLDER, .children = 1};
  ui_media_title(&item, text, sizeof text);
  expect_text(text, "Dr. No", "a folder keeps its dots");
  ui_media_item_line(&item, text, sizeof text);
  expect_text(text, "1 item", "one item");
  struct ui_media_problem problem;
  ui_media_problem_of(UI_MEDIA_KIND_VIDEO, "Films/School concert.wmv", "video_codec", 1, &problem);
  expect_text(problem.title, "This video can't play", "the title of a problem");
  expect_text(problem.detail, "School concert.wmv · The box doesn't support this kind of video. "
    "MP4 and MKV files are more likely to play.", "the words of a problem");
  ui_media_problem_of(UI_MEDIA_KIND_PHOTO, "IMG_1.JPG", "photo", 1, &problem);
  expect_text(problem.detail, "IMG_1.JPG · The file is damaged or not complete. "
    "Copy it to the stick again.", "a JPEG that fails is a damaged file");
  ui_media_problem_of(UI_MEDIA_KIND_PHOTO, "IMG_1.heic", "photo", 1, &problem);
  expect(strstr(problem.detail, "JPEG and PNG files") != NULL, "another kind names the kinds");
  ui_media_problem_of(UI_MEDIA_KIND_MUSIC, "Headland", "unreadable", 0, &problem);
  expect_text(problem.detail, "Headland · The file is damaged or not complete.",
    "a damaged file on a home device does not name a stick");
}

static void check_names(void) {
  expect(ui_media_name_order("Track 2", "track 10") < 0, "numbers sort by their value");
  expect(ui_media_name_order("beach", "Beach") == 0, "capitals do not count");
  expect(ui_media_name_order("Beach", "Beach 2") < 0, "a shorter name is first");
}

static void check_shelf(void) {
  const struct ui_media_item items[] = {
    {.name = "One.mp3", .kind = UI_MEDIA_KIND_MUSIC}, {.name = "Two.jpg", .kind = UI_MEDIA_KIND_PHOTO},
  };
  struct ui_media_shelf shelf = {0};
  struct ui_media_list list = {.items = items, .count = 2};
  char path[UI_MEDIA_PATH];
  expect(!ui_media_shelf_fill(&shelf, &list, "Mixed/Bag"), "a list fills the shelf");
  expect(!ui_media_shelf_path(&shelf, 1, path, sizeof path), "a path is made");
  expect_text(path, "Mixed/Bag/Two.jpg", "a path below a folder");
  char small[8];
  expect(ui_media_shelf_path(&shelf, 1, small, sizeof small) < 0, "a long path is refused");
  expect(ui_media_shelf_path(&shelf, 2, path, sizeof path) < 0, "no path past the end");
  expect(!ui_media_shows_grid(&shelf), "a mixed folder shows rows");
  expect(ui_media_best_kind(&shelf) == UI_MEDIA_KIND_MUSIC, "music plays first in a mixed folder");
  const struct ui_media_details first = {.children = UI_MEDIA_UNKNOWN, .seconds = 10,
    .title = "First", .artist = "Someone"};
  const struct ui_media_details second = {.children = UI_MEDIA_UNKNOWN, .album = "Album"};
  ui_media_shelf_take_details(&shelf, 0, &first);
  ui_media_shelf_take_details(&shelf, 0, &second);
  ui_media_shelf_take_details(&shelf, 9, &second);
  expect_text(shelf.items[0].title, "First", "a later answer keeps the title");
  expect_text(shelf.items[0].album, "Album", "a later answer adds the album");
  expect(shelf.items[0].seconds == 10, "a later answer keeps the length");
  list = (struct ui_media_list){.items = &items[1], .count = 1, .names_are_paths = 1};
  expect(!ui_media_shelf_fill(&shelf, &list, "Mixed"), "a new list replaces the old list");
  ui_media_shelf_path(&shelf, 0, path, sizeof path);
  expect_text(path, "Two.jpg", "names that are paths stand alone");
  expect(ui_media_shows_grid(&shelf), "a folder of photos shows a grid");
  ui_media_shelf_free(&shelf);
  expect(!ui_media_shows_grid(&shelf), "an empty folder shows no grid");
}

static void check_slideshow(void) {
  expect(ui_slide_seconds_step(10, 1) == 20 && ui_slide_seconds_step(60, 1) == 60 &&
    ui_slide_seconds_step(5, -1) == 5, "the time steps and stops at both ends");
  expect_text(ui_slide_seconds_name(60), "1 minute", "a minute");
  const struct ui_slideshow_choices usual = ui_slideshow_checked(
    (struct ui_slideshow_choices){7, (enum ui_slide_order)9, 5});
  expect(usual.seconds == 10 && usual.order == UI_SLIDES_BY_NAME && usual.repeats == 1,
    "unknown choices become the usual choices");
}

int main(void) {
  check_stick_notices();
  check_pin();
  check_unlock_keys();
  check_order();
  check_texts();
  check_names();
  check_shelf();
  check_slideshow();
  if (failures) return 1;
  printf("Media rules: all checks passed\n");
  return 0;
}

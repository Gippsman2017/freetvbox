#include "ui_playback.h"
#include "ui_media_internal.h"

#define SAMPLE_PHOTOS 24

struct media_folder {
  const char *path;
  const struct ui_media_item *items;
  int count;
  int has_games;
};

#define MEDIA_FOLDER(title, items) \
  {.name = title, .kind = UI_MEDIA_KIND_FOLDER, .children = items}
#define MEDIA_VIDEO(file, size) \
  {.name = file, .kind = UI_MEDIA_KIND_VIDEO, .bytes = size, .children = UI_MEDIA_UNKNOWN}
#define MEDIA_TRACK(file, length) \
  {.name = file, .kind = UI_MEDIA_KIND_MUSIC, .bytes = 6000000, .seconds = length, \
    .children = UI_MEDIA_UNKNOWN, .artist = "The Salt Flats", .album = "Low Tide"}

static const struct ui_media_item media_top[] = {
  MEDIA_FOLDER("Movies", UI_MEDIA_UNKNOWN), MEDIA_FOLDER("Music", 46), MEDIA_FOLDER("Surf trip", 24),
  MEDIA_VIDEO("Surf comp final.mp4", 1400000000), MEDIA_VIDEO("School concert.wmv", 640000000),
};
static const struct ui_media_item media_tracks[] = {
  MEDIA_TRACK("Morning Swell.mp3", 221), MEDIA_TRACK("Headland.mp3", 245),
  MEDIA_TRACK("Long Way Down the Coast.mp3", 312), MEDIA_TRACK("Salt on the Window.mp3", 208),
  MEDIA_TRACK("Ferry Lights.mp3", 284), MEDIA_TRACK("Low Tide.mp3", 362),
  MEDIA_TRACK("Breakwater.mp3", 199), MEDIA_TRACK("Offshore.mp3", 240),
};
static const struct ui_media_item media_albums[] = {MEDIA_FOLDER("Low Tide", 8)};
static struct ui_media_item media_photos[SAMPLE_PHOTOS];
static char media_photo_names[SAMPLE_PHOTOS][16];

static struct ui_media_place media_places[4];
static int media_place_total;
static unsigned media_list_request;
static char media_list_folder[UI_MEDIA_PATH];
static int media_lists;
static int media_last_order;
static int media_scans;
static int media_opens;
static char media_forgotten[UI_MEDIA_PLACE_ID];
static struct ui_media_play media_played;
static int media_plays;
static int media_stops;
static int media_picture_failures;
static struct {
  unsigned request;
  int index;
  int video;
} media_details[32];
static int media_detail_count;
static struct {
  unsigned request;
  int number;
  int width;
  int height;
  int cover;
} media_pictures[64];
static int media_picture_count;
static struct ui_slideshow_choices media_saved_choices;

static void media_opened(void) {
  media_opens++;
}

static void media_scanned(void) {
  media_scans++;
}

static void media_listed(unsigned request, const char *place, const char *folder,
  enum ui_media_order order, int folders_too) {
  (void)place;
  (void)folders_too;
  media_list_request = request;
  media_last_order = order;
  media_lists++;
  snprintf(media_list_folder, sizeof media_list_folder, "%s", folder);
}

static void media_asked_details(unsigned request, int index, const char *place, const char *path,
  enum ui_media_kind kind, const char *name, int64_t bytes) {
  (void)place;
  (void)path;
  (void)bytes;
  if (media_detail_count == 32) return;
  media_details[media_detail_count].request = request;
  media_details[media_detail_count].index = index;
  media_details[media_detail_count++].video = kind == UI_MEDIA_KIND_VIDEO &&
    !strncmp(name, "Surf", 4);
}

static void media_asked_picture(unsigned request, const char *place, const char *path, int width,
  int height, int cover) {
  (void)place;
  const char *digits = strstr(path, "IMG_");
  if (media_picture_count == 64) return;
  media_pictures[media_picture_count].request = request;
  media_pictures[media_picture_count].number = digits ? atoi(digits + 4) - 2041 : 0;
  media_pictures[media_picture_count].width = width;
  media_pictures[media_picture_count].height = height;
  media_pictures[media_picture_count++].cover = cover;
}

static void media_forgot_pictures(void) {
  media_picture_count = 0;
}

static void media_started(const struct ui_media_play *play) {
  media_played = *play;
  media_plays++;
}

static void media_forgot(const char *place) {
  snprintf(media_forgotten, sizeof media_forgotten, "%s", place);
}

static void media_saved(const struct ui_slideshow_choices *choices) {
  media_saved_choices = *choices;
}

static void media_stopped(void) {
  media_stops++;
}

static void media_paused(int paused) {
  ui_player_update(paused ? UI_PLAYER_PAUSED : UI_PLAYER_PLAYING, "");
}

static struct media_folder media_folder_of(const char *path) {
  if (!strcmp(path, "")) return (struct media_folder){path, media_top, 5, 1};
  if (!strcmp(path, "Music")) return (struct media_folder){path, media_albums, 1, 0};
  if (strstr(path, "Low Tide")) return (struct media_folder){path, media_tracks, 8, 0};
  if (strstr(path, "Surf trip")) return (struct media_folder){path, media_photos, SAMPLE_PHOTOS, 0};
  return (struct media_folder){path, NULL, 0, 0};
}

static void answer_media_list(const char *instead) {
  const struct media_folder folder = media_folder_of(instead ? instead : media_list_folder);
  const struct ui_media_list list = {.answer = UI_MEDIA_ANSWER_OK, .items = folder.items,
    .count = folder.count, .has_games = folder.has_games};
  ui_media_set_list(media_list_request, &list);
  const int count = media_detail_count;
  media_detail_count = 0;
  for (int i = 0; i < count; i++) {
    const struct ui_media_details details = {.children = 8, .seconds = media_details[i].video ? 2840 : 0,
      .position_seconds = media_details[i].video ? 1750 : 0};
    ui_media_set_details(media_details[i].request, media_details[i].index, &details);
  }
}

static uint32_t *media_photo_pixels(int number, int width, int height, int cover) {
  uint32_t *pixels_out = malloc(sizeof *pixels_out * (size_t)width * (size_t)height);
  const char *folder = getenv("FREETVBOX_MEDIA_PHOTOS");
  char path[512];
  snprintf(path, sizeof path, "%s/%d.ppm", folder ? folder : "", number % 15);
  size_t size = 0;
  unsigned char *file = folder ? read_whole_file(path, &size) : NULL;
  struct picture picture = {0};
  if (file && !picture_parse_ppm(file, size, &picture)) {
    if (cover) picture_cover(&picture, pixels_out, width, height);
    else picture_contain(&picture, pixels_out, width, height);
    picture_free(&picture);
  } else {
    for (int i = 0; i < width * height; i++) {
      pixels_out[i] = 0xff000000U | (uint32_t)(number * 9 + 20) << 16 |
        (uint32_t)(i % width * 160 / width) << 8 | (uint32_t)(i / width * 200 / height);
    }
  }
  free(file);
  return pixels_out;
}

static void answer_media_pictures(void) {
  while (media_picture_count) {
    const int at = --media_picture_count;
    const unsigned request = media_pictures[at].request;
    const int width = media_pictures[at].width;
    const int height = media_pictures[at].height;
    const int failed = media_picture_failures > 0 && !media_pictures[at].cover;
    if (failed) media_picture_failures--;
    const struct ui_media_picture picture = {request, width, height, failed ? NULL
      : media_photo_pixels(media_pictures[at].number, width, height, media_pictures[at].cover)};
    ui_media_set_picture(&picture);
  }
}

static void set_media_places(int stick, int stick_readable, int computer, int drive) {
  media_place_total = 0;
  if (stick) {
    media_places[media_place_total++] = (struct ui_media_place){.id = "usb-sdb1", .maker = "SanDisk",
      .bytes = 30752636928, .readable = stick_readable};
  }
  if (computer) {
    media_places[media_place_total++] = (struct ui_media_place){.id = "dlna-1", .name = "Study PC",
      .home = 1, .readable = computer > 0};
  }
  if (drive) {
    media_places[media_place_total++] = (struct ui_media_place){.id = "dlna-2",
      .name = "Family network drive", .home = 1, .readable = 1};
  }
  ui_media_set_places(media_places, media_place_total, 0);
}

static void press_media(enum ui_key key, int times) {
  for (int i = 0; i < times; i++) ui_handle_key(key);
}

static void open_your_media(void) {
  ui_open_place(UI_PLACE_RECORDINGS);
  press_media(UI_KEY_REWIND, 10);
  press_media(UI_KEY_RIGHT, 3);
  ui_handle_key(UI_KEY_DOWN);
  expect(ui_recordings_on_media(), "your media: the tab opens");
}

static void open_media_stick(void) {
  open_your_media();
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
}

static void prepare_media(void) {
  static const struct ui_media_handlers handlers = {
    .open = media_opened, .scan = media_scanned, .list = media_listed,
    .details = media_asked_details, .picture = media_asked_picture,
    .forget_pictures = media_forgot_pictures, .play = media_started,
    .forget_place = media_forgot, .save_slideshow = media_saved,
  };
  for (int i = 0; i < SAMPLE_PHOTOS; i++) {
    snprintf(media_photo_names[i], sizeof media_photo_names[i], "IMG_%d.jpg", 2041 + i);
    media_photos[i] = (struct ui_media_item){.name = media_photo_names[i],
      .kind = UI_MEDIA_KIND_PHOTO, .bytes = 3000000, .modified = SAMPLE_NOW - i,
      .children = UI_MEDIA_UNKNOWN};
  }
  ui_set_media_handlers(&handlers);
  ui_set_player_handlers(ignore_play, media_stopped, media_paused);
  ui_show_home();
}

static void capture_media_places(lv_display_t *display, const char *directory) {
  set_media_places(0, 0, 0, 0);
  open_your_media();
  capture(display, directory, "m2-03-empty");
  expect(ui_recordings_focusable() && words_shown("Nothing to show yet"), "your media: empty page");
  ui_media_set_places(media_places, 0, 1);
  set_media_places(1, 1, 0, 0);
  ui_media_set_places(media_places, 1, 1);
  open_your_media();
  capture(display, directory, "m2-02-scanning");
  set_media_places(1, 1, 1, 1);
  capture(display, directory, "m1-03-places");
  ui_handle_key(UI_KEY_DOWN);
  capture(display, directory, "m2-01-devices");
  ui_handle_key(UI_KEY_GREEN);
  expect(media_scans == 1, "your media: green scans again");
  set_media_places(1, 1, -1, 1);
  ui_handle_key(UI_KEY_DOWN);
  capture(display, directory, "m2-07-away");
  ui_handle_key(UI_KEY_UP);
  ui_handle_key(UI_KEY_OK);
  capture(display, directory, "m2-08-away-sheet");
  ui_handle_key(UI_KEY_OK);
  ui_handle_key(UI_KEY_RED);
  expect(!strcmp(media_forgotten, "dlna-1"), "your media: red removes a device that is away");
  ui_handle_key(UI_KEY_RED);
  expect(!strcmp(media_forgotten, "dlna-1"), "your media: red leaves other devices");
  set_media_places(1, 0, 1, 1);
  press_media(UI_KEY_UP, 2);
  ui_handle_key(UI_KEY_OK);
  expect(ui_media_sheet_open() && !ui_media_in_folder(), "your media: a bad stick explains");
  capture(display, directory, "m1-11-unreadable");
  ui_handle_key(UI_KEY_BACK);
  set_media_places(1, 1, 1, 1);
}

static void capture_media_folder(lv_display_t *display, const char *directory) {
  open_your_media();
  ui_handle_key(UI_KEY_OK);
  capture(display, directory, "ga-2a-loading");
  answer_media_list(NULL);
  capture(display, directory, "m1-05-stick");
  ui_handle_key(UI_KEY_GREEN);
  expect(media_last_order == UI_MEDIA_BY_DATE, "your media: green sorts by date");
  answer_media_list(NULL);
  expect(words_shown("By date"), "your media: the order shows");
  press_media(UI_KEY_GREEN, 1);
  answer_media_list(NULL);
  press_media(UI_KEY_GREEN, 1);
  answer_media_list(NULL);
  expect(media_last_order == UI_MEDIA_BY_NAME, "your media: green comes back to the name");
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_INFO);
  ui_handle_key(UI_KEY_DOWN);
  capture(display, directory, "m1-14-folder-options");
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_UP);
  ui_handle_key(UI_KEY_OK);
  answer_media_list("Movies");
  capture(display, directory, "ga-2-empty-folder");
  ui_handle_key(UI_KEY_BACK);
  answer_media_list(NULL);
}

static void expect_no_tempo(const char *what);

static const struct ui_subtitle_tracks sintel_subtitles = {10, 0, {1, 0, 2, 3, 4, 5, 6, 7, 8, 9},
  {"English", "German", "Spanish", "French", "Italian", "Dutch", "Polish", "Portuguese", "Russian",
    "Vietnamese"}};

static void check_subtitle_list(lv_display_t *display, const char *directory) {
  const struct ui_audio_choices one_sound = {1, 0, 1, {"English"}, 1};
  ui_subtitles_set_on(1);
  set_subtitle_handlers();
  ui_player_set_audio_choices(&one_sound);
  ui_player_set_subtitle_tracks(&sintel_subtitles);
  chosen_subtitle_track = -1;
  ui_handle_key(UI_KEY_YELLOW);
  capture_after(display, directory, "subtitle-list", 400);
  expect(ui_subtitles_sheet_open() && ui_subtitles_on(), "subtitle list: Yellow opens it");
  ui_handle_key(UI_KEY_YELLOW);
  capture(display, directory, "subtitle-list-closed");
  expect(!ui_subtitles_sheet_open() && chosen_subtitle_track == -1, "subtitle list: Yellow closes it");
  ui_handle_key(UI_KEY_YELLOW);
  press_media(UI_KEY_DOWN, 3);
  ui_handle_key(UI_KEY_BACK);
  expect(!ui_subtitles_sheet_open() && ui_watching() && chosen_subtitle_track == -1,
    "subtitle list: Back closes it and changes nothing");
  ui_handle_key(UI_KEY_YELLOW);
  press_media(UI_KEY_DOWN, 8);
  capture_after(display, directory, "subtitle-list-lower", 600);
  ui_handle_key(UI_KEY_OK);
  expect(!ui_subtitles_sheet_open() && chosen_subtitle_track == 8,
    "subtitle list: OK takes the track and closes the list");
  ui_handle_key(UI_KEY_YELLOW);
  capture_after(display, directory, "subtitle-list-again", 600);
  ui_handle_key(UI_KEY_OK);
  expect(chosen_subtitle_track == 8 && ui_subtitles_on(), "subtitle list: it opens on the new track");
  ui_handle_key(UI_KEY_YELLOW);
  press_media(UI_KEY_UP, 9);
  ui_handle_key(UI_KEY_OK);
  expect(!ui_subtitles_on() && !ui_subtitles_sheet_open(), "subtitle list: Off turns them off");
  ui_handle_key(UI_KEY_YELLOW);
  capture_after(display, directory, "subtitle-list-off", 600);
  chosen_subtitle_track = -1;
  press_media(UI_KEY_DOWN, 9);
  ui_handle_key(UI_KEY_OK);
  expect(ui_subtitles_on() && chosen_subtitle_track == -1,
    "subtitle list: the track from before turns on with no new start");
  capture_after(display, directory, "subtitle-list-gone", 3000);
  ui_handle_key(UI_KEY_BLUE);
  capture(display, directory, "help-video");
  ui_handle_key(UI_KEY_BACK);
}

static void check_subtitle_and_audio_list(lv_display_t *display, const char *directory) {
  const struct ui_audio_choices two_sounds = {2, 0, 1, {"English", "French"}, 1};
  const struct ui_subtitle_tracks three = {4, 0, {0, 1, 2, 3},
    {"English", "English (SDH)", "English (Commentary)", "European Portuguese"}};
  ui_player_set_audio_choices(&two_sounds);
  ui_player_set_subtitle_tracks(&three);
  ui_handle_key(UI_KEY_YELLOW);
  capture_after(display, directory, "subtitle-audio-list", 600);
  press_media(UI_KEY_DOWN, 5);
  chosen_audio_track = -1;
  ui_handle_key(UI_KEY_OK);
  expect(chosen_audio_track == 1 && !ui_subtitles_sheet_open(),
    "subtitle and audio list: OK takes the audio track and closes the list");
  ui_player_set_subtitle_tracks(&sintel_subtitles);
  ui_player_set_audio_choices(&two_sounds);
  ui_handle_key(UI_KEY_YELLOW);
  capture_after(display, directory, "subtitle-audio-long", 600);
  press_media(UI_KEY_DOWN, 10);
  capture_after(display, directory, "subtitle-audio-long-lower", 600);
  ui_handle_key(UI_KEY_DOWN);
  capture_after(display, directory, "subtitle-audio-long-end", 600);
  ui_handle_key(UI_KEY_UP);
  ui_handle_key(UI_KEY_BACK);
}

static void check_media_subtitles(lv_display_t *display, const char *directory) {
  const struct ui_audio_choices one_sound = {1, 0, 1, {"English"}, 1};
  const struct ui_audio_choices two_sounds = {2, 0, 1, {"English", "French"}, 1};
  const struct ui_audio_choices none = {0};
  const int on = ui_subtitles_on();
  ui_player_set_audio_choices(&one_sound);
  ui_handle_key(UI_KEY_YELLOW);
  expect(ui_subtitles_on() != on && !ui_subtitles_sheet_open(),
    "your media: Yellow turns the subtitles of a video with one sound track on or off");
  ui_handle_key(UI_KEY_YELLOW);
  ui_player_set_audio_choices(&two_sounds);
  ui_handle_key(UI_KEY_YELLOW);
  capture(display, directory, "video-sound-sheet");
  expect(ui_subtitles_on() == on && ui_subtitles_sheet_open(),
    "your media: Yellow opens the sheet of a video with two sound tracks");
  ui_handle_key(UI_KEY_BACK);
  check_subtitle_list(display, directory);
  check_subtitle_and_audio_list(display, directory);
  ui_subtitles_set_on(on);
  ui_player_set_subtitle_tracks(&(struct ui_subtitle_tracks){0});
  ui_player_set_audio_choices(&none);
  ui_handle_key(UI_KEY_YELLOW);
  expect(text_contains_shown(lv_screen_active(), "this\xc2\xa0" "video") ||
    text_contains_shown(lv_screen_active(), "this video"),
    "your media: Yellow in a video with no subtitles speaks of a video");
}

static void capture_media_video(lv_display_t *display, const char *directory) {
  press_media(UI_KEY_DOWN, 3);
  ui_handle_key(UI_KEY_OK);
  capture(display, directory, "resume-sheet");
  ui_handle_key(UI_KEY_OK);
  expect(media_plays == 1 && media_played.from_seconds == 1750 && media_played.video_allowed &&
    !strcmp(media_played.path, "Surf comp final.mp4"), "your media: a video continues");
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(1750, 2840);
  capture_after(display, directory, "m1-07-video", 400);
  expect_no_tempo("speed: a video in Your media has no speed");
  check_media_subtitles(display, directory);
  const struct ui_media_facts silent = {.seconds = 2840, .sound_refused = 1, .kind = UI_MEDIA_KIND_VIDEO};
  ui_media_set_facts(&silent);
  ui_media_set_progress(4, 3131);
  capture_after(display, directory, "m1-10-no-sound", 400);
  ui_handle_key(UI_KEY_OK);
  capture_after(display, directory, "video-paused", 400);
  ui_handle_key(UI_KEY_OK);
  ui_media_ended(UI_MEDIA_END_FINISHED, "");
  expect(!ui_watching() && ui_recordings_on_media(), "your media: a finished video goes back");
  press_media(UI_KEY_DOWN, 1);
  ui_handle_key(UI_KEY_OK);
  ui_media_ended(UI_MEDIA_END_REFUSED, "video_codec");
  capture(display, directory, "m1-08-cannot-play");
  ui_handle_key(UI_KEY_OK);
  const int plays = media_plays;
  ui_handle_key(UI_KEY_OK);
  expect(media_plays == plays && ui_media_sheet_open(), "your media: a refused file explains again");
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_UP);
  capture(display, directory, "m1-09-row-afterwards");
}

static void capture_media_removed(lv_display_t *display, const char *directory) {
  ui_handle_key(UI_KEY_OK);
  ui_player_update(UI_PLAYER_PLAYING, "");
  set_media_places(0, 0, 1, 1);
  expect(ui_watching(), "your media: the places do not stop a video");
  ui_media_ended(UI_MEDIA_END_PLACE_GONE, "");
  capture_after(display, directory, "m1-12-stick-removed", 400);
  expect(!ui_watching() && !ui_media_in_folder(), "your media: a removed stick goes to the places");
  settle(display);
  settle(display);
  settle(display);
  set_media_places(1, 1, 1, 1);
}

static void capture_media_music(lv_display_t *display, const char *directory) {
  open_media_stick();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  ui_handle_key(UI_KEY_DOWN);
  capture(display, directory, "m1-13-music-folder");
  ui_handle_key(UI_KEY_OK);
  expect(!strcmp(media_played.path, "Music/Low Tide/Headland.mp3"), "your media: a track plays");
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(6, 245);
  capture_after(display, directory, "m1-15-track-starts", 400);
  ui_media_set_progress(93, 245);
  for (int i = 0; i < 3; i++) settle(display);
  ui_media_set_progress(93, 245);
  capture(display, directory, "m1-16-now-playing");
  ui_handle_key(UI_KEY_FAST_FORWARD);
  expect(strstr(media_played.path, "Long Way") != NULL, "your media: the next track");
  ui_handle_key(UI_KEY_REWIND);
  ui_handle_key(UI_KEY_REWIND);
  expect(strstr(media_played.path, "Morning") != NULL, "your media: the previous track");
  ui_handle_key(UI_KEY_REWIND);
  expect(ui_watching() && strstr(media_played.path, "Morning"), "your media: the first track stays");
  ui_media_ended(UI_MEDIA_END_FINISHED, "");
  expect(strstr(media_played.path, "Headland") != NULL, "your media: a track runs into the next");
  ui_media_ended(UI_MEDIA_END_REFUSED, "audio_codec");
  expect(strstr(media_played.path, "Long Way") != NULL, "your media: a bad track is skipped");
  ui_handle_key(UI_KEY_BLUE);
  capture(display, directory, "help-music");
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_STOP);
  expect(!ui_watching() && ui_recordings_on_media(), "your media: Stop goes back to the folder");
  capture(display, directory, "music-after-stop");
  press_media(UI_KEY_BACK, 2);
  answer_media_list(NULL);
  ui_handle_key(UI_KEY_INFO);
  press_media(UI_KEY_DOWN, 1);
  ui_handle_key(UI_KEY_OK);
  const int plays = media_plays;
  answer_media_list("Music/Low Tide");
  expect(media_plays == plays + 1 && !strcmp(media_played.path, "Music/Morning Swell.mp3"),
    "your media: Play all starts with the first track");
  for (int i = 0; i < 7; i++) ui_media_ended(UI_MEDIA_END_FINISHED, "");
  expect(ui_watching() && strstr(media_played.path, "Offshore"), "your media: Play all plays each");
  ui_media_ended(UI_MEDIA_END_FINISHED, "");
  expect(!ui_watching(), "your media: Play all ends after the last track");
}

static void walk_photo_grid(lv_display_t *display, enum ui_key key, int times) {
  for (int i = 0; i < times; i++) {
    ui_handle_key(key);
    answer_media_pictures();
    for (int frame = 0; frame < 20; frame++) {
      run_for(20);
      lv_refr_now(display);
      expect(expect_marks_whole("your media: a photo in motion", RING_SIDES_ACROSS) == 1,
        "your media: one photo has the ring");
    }
    settle(display);
    expect_marks_whole("your media: a photo", RING_SIDES_ALL);
  }
}

static void check_photo_grid_rings(lv_display_t *display, const char *directory) {
  open_media_stick();
  press_media(UI_KEY_DOWN, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  answer_media_pictures();
  capture(display, directory, "photo-grid-first");
  walk_photo_grid(display, UI_KEY_RIGHT, 4);
  capture(display, directory, "photo-grid-right");
  walk_photo_grid(display, UI_KEY_DOWN, 4);
  walk_photo_grid(display, UI_KEY_UP, 4);
  walk_photo_grid(display, UI_KEY_LEFT, 3);
  walk_photo_grid(display, UI_KEY_DOWN, 4);
  capture(display, directory, "photo-grid-last-row");
  walk_photo_grid(display, UI_KEY_FAST_FORWARD, 2);
  walk_photo_grid(display, UI_KEY_REWIND, 2);
  ui_show_home();
}

static void capture_media_photos(lv_display_t *display, const char *directory) {
  open_media_stick();
  press_media(UI_KEY_DOWN, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  answer_media_pictures();
  ui_handle_key(UI_KEY_DOWN);
  press_media(UI_KEY_RIGHT, 2);
  capture(display, directory, "m2-05-grid");
  press_media(UI_KEY_DOWN, 3);
  answer_media_pictures();
  capture(display, directory, "photo-grid-end");
  press_media(UI_KEY_UP, 3);
  answer_media_pictures();
  ui_handle_key(UI_KEY_OK);
  expect(!ui_slideshow_showing(), "your media: the slideshow waits for its first photo");
  ui_handle_key(UI_KEY_LEFT);
  answer_media_pictures();
  expect(!ui_slideshow_showing(), "your media: a key before the first photo cancels it");
  ui_handle_key(UI_KEY_RIGHT);
  ui_handle_key(UI_KEY_OK);
  ui_handle_key(UI_KEY_MENU);
  answer_media_pictures();
  expect(!ui_slideshow_showing(), "your media: Menu before the first photo cancels it");
  ui_open_place(UI_PLACE_RECORDINGS);
  open_media_stick();
  press_media(UI_KEY_DOWN, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  answer_media_pictures();
  ui_handle_key(UI_KEY_DOWN);
  press_media(UI_KEY_RIGHT, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_pictures();
  expect(ui_slideshow_showing(), "your media: the slideshow shows");
  capture_after(display, directory, "m2-09-slideshow", 400);
  ui_handle_key(UI_KEY_OK);
  capture(display, directory, "m2-10-paused");
  ui_handle_key(UI_KEY_INFO);
  capture(display, directory, "m2-11-options");
  ui_handle_key(UI_KEY_RIGHT);
  expect(media_saved_choices.seconds == 20, "your media: the time of each photo is kept");
  ui_handle_key(UI_KEY_LEFT);
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_BLUE);
  capture(display, directory, "m2-12-help");
  ui_handle_key(UI_KEY_BACK);
  expect(ui_slideshow_showing(), "your media: closing Help keeps the slideshow");
  answer_media_pictures();
  ui_handle_key(UI_KEY_RIGHT);
  answer_media_pictures();
  capture(display, directory, "slideshow-next");
  expect(words_shown("9 / 24") , "your media: Right shows the next photo");
  ui_handle_key(UI_KEY_OK);
  for (int i = 0; i < 6; i++) {
    settle(display);
    answer_media_pictures();
  }
  ui_handle_key(UI_KEY_RIGHT);
  answer_media_pictures();
  expect(words_shown("11 / 24"), "your media: photos change by themselves");
  media_picture_failures = 2;
  ui_handle_key(UI_KEY_RIGHT);
  for (int i = 0; i < 4; i++) answer_media_pictures();
  expect(ui_slideshow_showing(), "your media: a bad photo is skipped");
  ui_handle_key(UI_KEY_BACK);
  expect(!ui_slideshow_showing() && ui_recordings_on_media(), "your media: Back leaves the photos");
  media_picture_failures = 1;
  ui_handle_key(UI_KEY_OK);
  for (int i = 0; i < 3; i++) answer_media_pictures();
  expect(ui_media_sheet_open() && !ui_slideshow_showing(), "your media: a bad photo explains");
  capture(display, directory, "ga-5-photo-problem");
  media_picture_failures = 0;
  ui_handle_key(UI_KEY_OK);
  ui_handle_key(UI_KEY_OK);
  for (int i = 0; i < 3; i++) answer_media_pictures();
  expect(ui_slideshow_showing(), "your media: the slideshow opens again");
  ui_show_home();
  expect(!ui_slideshow_showing(), "your media: standby closes the slideshow");
}

static void check_media_pin(lv_display_t *display, const char *directory) {
  const struct ui_parental controls = {.pin_set = 1, .limit = UI_LIMIT_PG};
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  ui_set_parental(&controls);
  open_media_stick();
  press_media(UI_KEY_DOWN, 4);
  const int plays = media_plays;
  ui_handle_key(UI_KEY_OK);
  expect(media_plays == plays && ui_lock_screen_showing(), "your media: a video waits for the PIN");
  capture(display, directory, "ga-3a-video-locked");
  ui_handle_key(UI_KEY_BACK);
  expect(!ui_watching() && media_plays == plays, "your media: no PIN, no video");
  for (int visit = 0; visit < 2; visit++) {
    ui_handle_key(UI_KEY_OK);
    expect(ui_lock_screen_showing(), "your media: each visit needs the PIN again");
    ui_handle_key(UI_KEY_OK);
    if (!visit) capture(display, directory, "ga-3a-pin");
    for (int digit = 1; digit <= 4; digit++) ui_handle_key(UI_KEY_DIGIT_0 + digit);
    finish_pin_check();
    settle(display);
    expect(media_plays == plays + visit + 1 && media_played.video_allowed,
      "your media: the right PIN starts the video");
    ui_handle_key(UI_KEY_STOP);
  }
  press_media(UI_KEY_UP, 3);
  ui_handle_key(UI_KEY_INFO);
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  answer_media_list("Music/Low Tide");
  expect(media_plays == plays + 3 && !ui_lock_screen_showing(), "your media: music needs no PIN");
  expect(!media_played.video_allowed, "your media: music carries no permission for a video");
  const int music_plays = media_plays;
  ui_media_ended(UI_MEDIA_END_LOCKED, "");
  expect(ui_lock_screen_showing() && media_plays == music_plays,
    "your media: a video with a music name waits for the PIN");
  ui_handle_key(UI_KEY_STOP);
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
}

static void type_media_pin(lv_display_t *display) {
  ui_handle_key(UI_KEY_OK);
  for (int digit = 1; digit <= 4; digit++) ui_handle_key(UI_KEY_DIGIT_0 + digit);
  finish_pin_check();
  settle(display);
}

static void start_second_video(void) {
  ui_handle_key(UI_KEY_OK);
  if (ui_media_sheet_open()) ui_handle_key(UI_KEY_OK);
}

static void play_whole_folder(const char *folder) {
  open_media_stick();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_INFO);
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  if (folder) answer_media_list(folder);
}

static void check_media_unlocks(lv_display_t *display) {
  static const struct ui_media_item films[] = {
    MEDIA_VIDEO("One.mp4", 100), MEDIA_VIDEO("Two.mp4", 200),
  };
  static const struct ui_media_list film_list = {.items = films, .count = 2};
  const struct ui_settings_lock_handlers lock = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&lock);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  for (int minutes = 0; minutes <= 60; minutes += 60) {
    ui_set_parental(&(struct ui_parental){.pin_set = 1, .limit = UI_LIMIT_PG,
      .unlock_minutes = minutes});
    ui_parental_relock();
    open_media_stick();
    press_media(UI_KEY_DOWN, 4);
    ui_handle_key(UI_KEY_OK);
    type_media_pin(display);
    expect(ui_watching() && !ui_lock_screen_showing(), "unlock: the PIN starts a video");
    ui_handle_key(UI_KEY_STOP);
    ui_handle_key(UI_KEY_OK);
    expect(ui_lock_screen_showing() == !minutes, "unlock: a set time keeps this video open");
    ui_handle_key(UI_KEY_STOP);
    ui_handle_key(UI_KEY_UP);
    start_second_video();
    expect(ui_lock_screen_showing(), "unlock: another video needs its own PIN");
    ui_handle_key(UI_KEY_STOP);
    set_media_places(0, 0, 1, 1);
    set_media_places(1, 1, 1, 1);
    open_media_stick();
    press_media(UI_KEY_DOWN, 4);
    ui_handle_key(UI_KEY_OK);
    expect(ui_lock_screen_showing(), "unlock: a swapped stick keeps no unlock");
    ui_handle_key(UI_KEY_STOP);
    play_whole_folder(NULL);
    ui_media_set_list(media_list_request, &film_list);
    type_media_pin(display);
    const int plays = media_plays;
    const int stops = media_stops;
    ui_media_ended(UI_MEDIA_END_FINISHED, "");
    expect(ui_lock_screen_showing() && media_plays == plays && media_stops == stops + 1,
      "unlock: the next video of a queue stops on its lock screen");
    type_media_pin(display);
    expect(media_plays == plays + 1 && !strcmp(media_played.path, "Music/Two.mp4"),
      "unlock: its own PIN starts it");
    ui_handle_key(UI_KEY_STOP);
    play_whole_folder("Music/Low Tide");
    ui_media_ended(UI_MEDIA_END_LOCKED, "");
    type_media_pin(display);
    expect(media_played.video_allowed, "unlock: a hidden video plays after its PIN");
    ui_media_ended(UI_MEDIA_END_FINISHED, "");
    expect(ui_watching() && !media_played.video_allowed,
      "unlock: the next track carries no permission for a video");
    ui_handle_key(UI_KEY_STOP);
  }
  ui_set_parental(&(struct ui_parental){0});
  ui_set_settings_lock(0);
  ui_set_settings_lock_handlers(&(struct ui_settings_lock_handlers){0});
}

static void check_media_skips(lv_display_t *display, const char *directory) {
  ui_set_skip_handler(note_skip);
  ui_set_skip_lengths(30, 120);
  play_whole_folder("Music/Low Tide");
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(40, 245);
  ui_handle_key(UI_KEY_LEFT);
  expect(skipped_seconds == -30, "skip: music goes back by the chosen length");
  ui_handle_key(UI_KEY_RIGHT);
  expect(skipped_seconds == 120, "skip: music goes forward by the chosen length");
  ui_handle_key(UI_KEY_BLUE);
  expect(words_shown(ui_skip_help()) && ui_help_fits(), "skip: Help shows the chosen lengths");
  capture(display, directory, "help-music-skip-lengths");
  ui_handle_key(UI_KEY_BACK);
  ui_handle_key(UI_KEY_STOP);
  open_media_stick();
  press_media(UI_KEY_DOWN, 4);
  ui_handle_key(UI_KEY_OK);
  ui_player_update(UI_PLAYER_PLAYING, "");
  ui_media_set_progress(400, 3000);
  ui_handle_key(UI_KEY_LEFT);
  expect(skipped_seconds == -30, "skip: a video goes back by the chosen length");
  ui_handle_key(UI_KEY_RIGHT);
  expect(skipped_seconds == 120, "skip: a video goes forward by the chosen length");
  capture_after(display, directory, "video-skip-2-minutes", 400);
  ui_handle_key(UI_KEY_GREEN);
  expect(ui_watching(), "skip: the speed key does nothing in a video");
  ui_handle_key(UI_KEY_STOP);
  ui_set_skip_lengths(10, 30);
}

static void check_media_late_start(lv_display_t *display) {
  load_samples();
  play_whole_folder(NULL);
  int plays = media_plays;
  ui_show_home();
  answer_media_list("Music/Low Tide");
  expect(media_plays == plays && !ui_watching(), "late start: standby cancels Play all");
  play_whole_folder(NULL);
  plays = media_plays;
  expect(ui_watch_channel(7), "late start: a channel starts from outside");
  settle(display);
  answer_media_list("Music/Low Tide");
  expect(media_plays == plays && ui_watched_channel_number() == 7,
    "late start: a channel cancels Play all");
  ui_stop_live();
  play_whole_folder(NULL);
  plays = media_plays;
  ui_watch_recording_from_web(0);
  answer_media_list("Music/Low Tide");
  expect(media_plays == plays, "late start: a recording cancels Play all");
  ui_handle_key(UI_KEY_STOP);
  play_whole_folder(NULL);
  plays = media_plays;
  ui_open_sleep_timer();
  answer_media_list("Music/Low Tide");
  expect(media_plays == plays, "late start: nothing starts under a question");
  ui_sleep_close();
}

static void check_media_keys(lv_display_t *display) {
  static const enum ui_media_kind kinds[] = {UI_MEDIA_KIND_VIDEO, UI_MEDIA_KIND_MUSIC};
  for (int kind = 0; kind < 2; kind++) {
    for (int key = UI_KEY_UP; key < UI_KEY_COUNT; key++) {
      if (key == UI_KEY_POWER) continue;
      ui_close_overlays();
      if (ui_watching()) ui_handle_key(UI_KEY_STOP);
      open_media_stick();
      press_media(UI_KEY_DOWN, kinds[kind] == UI_MEDIA_KIND_VIDEO ? 4 : 1);
      ui_handle_key(UI_KEY_OK);
      if (kinds[kind] == UI_MEDIA_KIND_MUSIC) {
        answer_media_list("Music/Low Tide");
        ui_handle_key(UI_KEY_OK);
      }
      expect(ui_watching(), "your media: a file plays before each key");
      ui_player_update(UI_PLAYER_PLAYING, "");
      ui_media_set_progress(10, 100);
      ui_handle_key((enum ui_key)key);
      settle(display);
      ui_media_set_progress(12, 100);
      ui_handle_key((enum ui_key)key);
      settle(display);
      ui_media_ended(UI_MEDIA_END_FINISHED, "");
      settle(display);
    }
  }
  ui_close_overlays();
  if (ui_watching()) ui_handle_key(UI_KEY_STOP);
}

static int capture_your_media(lv_display_t *display, const char *directory) {
  const int failures_before = failures;
  prepare_media();
  capture_media_places(display, directory);
  capture_media_folder(display, directory);
  capture_media_video(display, directory);
  capture_media_removed(display, directory);
  capture_media_music(display, directory);
  check_photo_grid_rings(display, directory);
  capture_media_photos(display, directory);
  check_media_pin(display, directory);
  check_media_unlocks(display);
  check_media_skips(display, directory);
  check_media_late_start(display);
  check_media_keys(display);
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  return failures > failures_before;
}

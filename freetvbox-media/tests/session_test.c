#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include "captions.h"
#include "media_helper.h"
#include "media_picture.h"
#include "media_progress.h"
#include "media_session.h"
#include "settings.h"

#define CLIPS "/v/build/media/clips"
#define DATA "/tmp/session-data"
#define WAIT_STEPS 300
#define WHOLE_FILE 0x7fffffffL
#define FEWEST_REQUESTS 4

const char media_helper_sha256[] = "";

struct asked {
  int client;
  unsigned id;
  unsigned run;
  int from_ms;
  int after_ms;
  int result;
};

static int failures;

static int server_count(const char *what);
static int place_present = 1;
static int cues;
static char first_cue[256];
static uint32_t first_cue_pts;
static int file_lines;
static uint32_t first_line_pts;

static struct film_choices last_choices;

struct film_choices settings_film_choices(void) {
  return last_choices;
}

void settings_set_film_choices(const struct film_choices *choices) {
  last_choices = *choices;
}

int settings_prefer_audio_description(void) {
  return 0;
}

struct media_place_sources media_places_of_box(void) {
  return (struct media_place_sources){0};
}

static enum media_answer open_at_home(const char *path, struct media_source *source) {
  const char *server = getenv("SERVER");
  const char *subtitles = strchr(path, '+');
  const int film = (int)strcspn(path, "+");
  snprintf(source->name, sizeof source->name, "Film");
  snprintf(source->host, sizeof source->host, "%s", server);
  snprintf(source->address, sizeof source->address, "http://%s:8099/%.*s", server, film, path);
  if (subtitles) {
    snprintf(source->subtitles, sizeof source->subtitles, "http://%s:8099/%s", server,
      subtitles + 1);
  }
  source->bytes = 1000;
  return MEDIA_OK;
}

enum media_answer media_place_open(const struct media_place_sources *sources, const char *id,
  const char *path, struct media_source *source) {
  (void)sources;
  memset(source, 0, sizeof *source);
  source->file = -1;
  if (!place_present) return MEDIA_GONE;
  if (!strcmp(id, "dlna-test")) return open_at_home(path, source);
  if (strcmp(id, "usb-test")) return MEDIA_GONE;
  snprintf(source->name, sizeof source->name, "%s", path);
  if (!strcmp(path, "silent.mp3")) {
    snprintf(source->address, sizeof source->address, "http://%s:8098/silent", getenv("SERVER"));
    snprintf(source->host, sizeof source->host, "%s", getenv("SERVER"));
    return MEDIA_OK;
  }
  return media_files_open(CLIPS, path, &source->file, &source->bytes);
}

void media_source_close(struct media_source *source) {
  if (source->file >= 0) close(source->file);
  source->file = -1;
}

int media_place_is_home(const char *id) {
  return !strcmp(id, "dlna-test");
}

int media_place_present(const struct media_place_sources *sources, const char *id) {
  (void)sources;
  (void)id;
  return place_present;
}

void captions_take_cue(uint32_t start, uint32_t end, const char *text) {
  (void)end;
  if (!cues++) {
    first_cue_pts = start;
    snprintf(first_cue, sizeof first_cue, "%s", text);
  }
}

void captions_forget_cues(void) {
  cues = 0;
}

void captions_start_file(void) {
  file_lines = 0;
}

void captions_take_file_line(uint32_t start, uint32_t end, const char *text) {
  (void)end;
  (void)text;
  if (!file_lines++) first_line_pts = start;
}

void media_progress_note_refusal(int64_t bytes, const char *path, const char *refusal) {
  (void)bytes;
  (void)path;
  (void)refusal;
}

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void *stream(void *argument) {
  struct asked *asked = argument;
  asked->result = media_session_stream(asked->client, asked->id, asked->run, asked->from_ms,
    asked->after_ms);
  close(asked->client);
  return NULL;
}

static int start(struct asked *asked, pthread_t *thread) {
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return -1;
  asked->client = pair[1];
  pthread_create(thread, NULL, stream, asked);
  return pair[0];
}

static long read_all(int file, long limit) {
  static char buffer[65536];
  long total = 0;
  while (total < limit) {
    const ssize_t got = read(file, buffer, sizeof buffer);
    if (got <= 0) break;
    if (!total) expect(buffer[0] == 0x47, "the stream starts with a TS packet");
    total += got;
  }
  return total;
}

static void test_play(void) {
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", "tracks.mkv", 1, &id, &facts) == MEDIA_OK && facts.plays &&
    facts.audio_count == 2 && facts.length_ms > 11000, "open reads the facts");
  struct asked asked = {.id = id, .run = media_session_next_run(id), .from_ms = 0};
  pthread_t thread;
  const int out = start(&asked, &thread);
  const long bytes = read_all(out, WHOLE_FILE);
  close(out);
  pthread_join(thread, NULL);
  static struct media_session_view view;
  for (int i = 0; i < WAIT_STEPS; i++) {
    media_session_read(id, &view);
    if (view.sent_all) break;
    usleep(10000);
  }
  expect(!asked.result && bytes > 100000, "the whole file goes out");
  expect(view.started && view.sent_all && !view.failed && view.start_ms < 100, "start and end");
  expect(cues == 2 && !strcmp(first_cue, "Hello there") && first_cue_pts == 3000 * 45,
    "subtitles in the time of the picture");
  struct asked again = {.id = id, .run = asked.run};
  for (int i = 0; i < WAIT_STEPS && again.result != -1; i++) {
    const int more = start(&again, &thread);
    read_all(more, 1);
    close(more);
    pthread_join(thread, NULL);
    usleep(50000);
  }
  expect(again.result == -1, "a file that was sent does not play from its start again later");
  media_session_close(id);
  expect(media_session_read(id, &view), "closed");
}

static void test_player_opens_four_times(const char *name, int from_ms, int key_gap_ms,
  long whole_bytes) {
  static const long first_bytes[] = {4000, 4000, 100000};
  enum { PROBES = 3 };
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", name, 1, &id, &facts) == MEDIA_OK, name);
  const unsigned run = media_session_next_run(id);
  static struct media_session_view view;
  struct asked probes[PROBES];
  pthread_t threads[PROBES];
  int outs[PROBES];
  unsigned first_start_ms = 0;
  for (int i = 0; i < PROBES; i++) {
    probes[i] = (struct asked){.id = id, .run = run, .from_ms = from_ms};
    outs[i] = start(&probes[i], &threads[i]);
    expect(read_all(outs[i], first_bytes[i]) > 0, "each connection gets the start");
    if (i == 1) continue;
    close(outs[i]);
    pthread_join(threads[i], NULL);
    media_session_read(id, &view);
    expect(!view.failed, "a connection that the player closes is no failure");
    if (!i) first_start_ms = view.start_ms;
  }
  struct asked play = {.id = id, .run = run, .from_ms = from_ms};
  pthread_t last;
  const int out = start(&play, &last);
  const long bytes = read_all(out, WHOLE_FILE);
  pthread_join(last, NULL);
  close(out);
  close(outs[1]);
  pthread_join(threads[1], NULL);
  for (int i = 0; i < WAIT_STEPS && !view.sent_all; i++) {
    usleep(10000);
    media_session_read(id, &view);
  }
  expect(bytes > whole_bytes && !play.result, "the fourth connection plays the file");
  expect(view.sent_all && !view.failed, "and the end is its end");
  expect((int)view.start_ms <= from_ms && (int)view.start_ms > from_ms - key_gap_ms,
    "from its place");
  expect(view.start_ms == first_start_ms, "each connection starts at the place of the first");
  expect(!facts.subtitle_count || cues == (from_ms > 3000 ? 1 : 2), "each subtitle comes once");
  media_session_close(id);
}

static int requests_since(void) {
  return server_count("requests");
}

static int server_count(const char *what) {
  char command[128];
  snprintf(command, sizeof command, "wget -q -O - http://%s:8099/%s", getenv("SERVER"), what);
  FILE *answer = popen(command, "r");
  int count = 0;
  if (!answer || fscanf(answer, "%d", &count) != 1) count = -1;
  if (answer) pclose(answer);
  return count;
}

static void test_next_connection_is_quick(void) {
  unsigned id = 0;
  static struct media_facts facts;
  static struct media_session_view view;
  expect(media_session_open("dlna-test", "far.ts", 1, &id, &facts) == MEDIA_OK, "far.ts");
  for (int skip = 0; skip < 2; skip++) {
    const int from_ms = 317800 - skip * 100000;
    const unsigned run = media_session_next_run(id);
    unsigned first_start_ms = 0;
    for (int i = 0; i < 3; i++) {
      requests_since();
      struct asked asked = {.id = id, .run = run, .from_ms = from_ms};
      pthread_t thread;
      const int out = start(&asked, &thread);
      expect(read_all(out, 100000) > 0, "a film from a device plays");
      close(out);
      pthread_join(thread, NULL);
      media_session_read(id, &view);
      if (!i) first_start_ms = view.start_ms;
      const int count = requests_since();
      expect(count > 0 && (!i || count <= 4), "the next connection does not search again");
      expect(view.start_ms == first_start_ms && (int)view.start_ms > from_ms - 10500 &&
        (int)view.start_ms <= from_ms, "and starts at the key picture of this skip");
    }
  }
  media_session_close(id);
}

static void test_last_gap_from_a_device(void) {
  static const char *const films[] = {"gap-250.mkv", "gap-250.mp4", "gap-250.ts"};
  for (size_t i = 0; i < sizeof films / sizeof films[0]; i++) {
    unsigned id = 0;
    static struct media_facts facts;
    static struct media_session_view view;
    expect(media_session_open("dlna-test", films[i], 1, &id, &facts) == MEDIA_OK, films[i]);
    const unsigned run = media_session_next_run(id);
    int first_count = 0;
    for (int opening = 0; opening < 3; opening++) {
      requests_since();
      struct asked asked = {.id = id, .run = run, .from_ms = 35000, .after_ms = 32000};
      pthread_t thread;
      const int out = start(&asked, &thread);
      const long bytes = read_all(out, WHOLE_FILE);
      close(out);
      pthread_join(thread, NULL);
      media_session_read(id, &view);
      const int count = requests_since();
      if (!opening) first_count = count;
      expect(bytes > 100000 && view.start_ms > 29900 && view.start_ms < 30100,
        "a skip in the last gap plays from the last key picture to the end");
      const int fewest = !strcmp(films[i], "gap-250.mkv") ? count <= FEWEST_REQUESTS
        : !opening || count < first_count;
      expect(fewest, "and the next connection does not look past it again");
    }
    media_session_close(id);
  }
}

static void test_start_in_the_last_gap(void) {
  static const struct {
    const char *name;
    int first_kilobytes;
    int next_kilobytes;
  } films[] = {{"late.mkv", 9000, 6500}, {"late.ts", 27000, 5000}};
  for (size_t i = 0; i < sizeof films / sizeof films[0]; i++) {
    unsigned id = 0;
    static struct media_facts facts;
    static struct media_session_view view;
    expect(media_session_open("dlna-test", films[i].name, 1, &id, &facts) == MEDIA_OK,
      films[i].name);
    const unsigned run = media_session_next_run(id);
    for (int opening = 0; opening < 4; opening++) {
      server_count("bytes");
      struct asked asked = {.id = id, .run = run, .from_ms = 115000, .after_ms = 108000};
      pthread_t thread;
      const int out = start(&asked, &thread);
      expect(read_all(out, 188) > 0, "a skip into a long last gap starts");
      const int kilobytes = server_count("bytes") / 1024;
      close(out);
      pthread_join(thread, NULL);
      media_session_read(id, &view);
      const int limit = opening ? films[i].next_kilobytes : films[i].first_kilobytes;
      if (kilobytes >= limit) printf("%s, %d: %d kB\n", films[i].name, opening, kilobytes);
      expect(kilobytes >= 0 && kilobytes < limit, "without reading the last gap again and again");
      expect(view.start_ms > 89900 && view.start_ms < 90100, "at the last key picture");
    }
    media_session_close(id);
  }
}

static int start_after_skip(unsigned id, int from_ms, int after_ms) {
  struct asked asked = {.id = id, .run = media_session_next_run(id), .from_ms = from_ms,
    .after_ms = after_ms};
  pthread_t thread;
  const int out = start(&asked, &thread);
  expect(read_all(out, 1) > 0, "a skip plays");
  close(out);
  pthread_join(thread, NULL);
  static struct media_session_view view;
  media_session_read(id, &view);
  return (int)view.start_ms;
}

static void test_right_through_a_film(void) {
  static const char *const films[] = {"gap-250.ts", "gap-250.m2ts", "gap-250.mkv", "gap-250.mpg"};
  for (size_t i = 0; i < sizeof films / sizeof films[0]; i++) {
    for (int fast = 0; fast < 2; fast++) {
      unsigned id = 0;
      static struct media_facts facts;
      static struct media_session_view view;
      expect(media_session_open("usb-test", films[i], 1, &id, &facts) == MEDIA_OK, films[i]);
      int place_ms = 1;
      int start_ms = 0;
      for (int press = 0; press < 10 && place_ms < 25000; press++) {
        const int before_ms = start_ms;
        start_ms = start_after_skip(id, place_ms + 8000, place_ms);
        media_session_read(id, &view);
        expect(!view.last_key_known, "a key picture with others after it is not the last");
        expect(start_ms >= before_ms && (fast || start_ms > before_ms), "Right goes on");
        place_ms = fast && start_ms < place_ms + 8000 ? place_ms + 8000 : start_ms;
      }
      if (start_ms < 29900 || start_ms > 30200) printf("FAIL %s reached %d\n", films[i], start_ms);
      expect(start_ms >= 29900, "Right reaches the last key picture");
      const int last_ms = start_after_skip(id, 35000, start_ms + 1500);
      media_session_read(id, &view);
      expect(view.last_key_known && last_ms <= start_ms && (int)view.last_key_ms == last_ms,
        "Right after it finds that it is the last");
      media_session_forget_last_key(id);
      media_session_read(id, &view);
      expect(!view.last_key_known, "a skip back forgets it");
      media_session_close(id);
    }
  }
}

static void expect_film(unsigned id, int from_ms, const char *cue, const char *name) {
  struct asked asked = {.id = id, .run = media_session_next_run(id), .from_ms = from_ms};
  pthread_t thread;
  cues = 0;
  first_cue[0] = 0;
  const int out = start(&asked, &thread);
  read_all(out, WHOLE_FILE);
  close(out);
  pthread_join(thread, NULL);
  static struct media_session_view view;
  for (int i = 0; i < WAIT_STEPS; i++) {
    media_session_read(id, &view);
    if (view.sent_all) break;
    usleep(10000);
  }
  if (!strcmp(first_cue, cue)) return;
  printf("FAIL %s: wanted [%s], got [%s]\n", name, cue, first_cue);
  failures++;
}

static void expect_open(const char *film, int audio, int subtitle, unsigned *id) {
  static struct media_facts facts;
  static struct media_session_view view;
  expect(media_session_open("usb-test", film, 1, id, &facts) == MEDIA_OK, film);
  media_session_read(*id, &view);
  if (view.audio == audio && facts.first_audio == audio && view.subtitle == subtitle) return;
  printf("FAIL tracks of %s: wanted %d and %d, got %d and %d\n", film, audio, subtitle,
    view.audio, view.subtitle);
  failures++;
}

static void test_languages(void) {
  unsigned id = 0;
  expect_open("languages.mkv", 0, 3, &id);
  expect_film(id, 0, "English one", "English subtitles at the start");
  expect_film(id, 6000, "English two", "English subtitles after a skip");
  media_session_choose(id, 2, 4);
  expect_film(id, 0, "Spanish one", "the chosen subtitles");
  expect_film(id, 6000, "Spanish two", "the chosen subtitles after a skip");
  media_session_close(id);
  expect_open("languages.mkv", 2, 4, &id);
  media_session_close(id);
  expect_open("beside.mkv", 2, MEDIA_SUBTITLE_FILE, &id);
  media_session_choose(id, 2, 2);
  media_session_close(id);
  expect_open("beside.mkv", 2, 2, &id);
  media_session_choose(id, 2, MEDIA_SUBTITLE_FILE);
  media_session_close(id);
  expect_open("beside.mkv", 2, MEDIA_SUBTITLE_FILE, &id);
  media_session_close(id);
  expect_open("languages.mkv", 2, 2, &id);
  media_session_choose(id, 2, 4);
  media_session_close(id);
  expect_open("tracks.mkv", 0, 0, &id);
  media_session_choose(id, 1, 0);
  expect(!strcmp(last_choices.sound_language, "fre") &&
    !strcmp(last_choices.subtitle_language, "spa"), "a choice of sound keeps the subtitle language");
  media_session_close(id);
  last_choices = (struct film_choices){0};
}

static void test_positions(void) {
  expect(media_position_known(60000, 60029) && media_position_known(61000, 60029), "in the song");
  expect(!media_position_known(95441717, 60029), "a time that the player does not know yet");
  expect(!media_position_known(95441717, 0) && media_position_known(7200000, 0), "no length");
}

static void test_player_that_stays_away(void) {
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", "tracks.mkv", 1, &id, &facts) == MEDIA_OK, "open");
  struct asked probe = {.id = id, .run = media_session_next_run(id)};
  pthread_t one;
  const int first = start(&probe, &one);
  read_all(first, 1);
  close(first);
  pthread_join(one, NULL);
  static struct media_session_view view;
  for (int i = 0; i < WAIT_STEPS * 4 && !view.failed && !view.sent_all; i++) {
    media_session_read(id, &view);
    usleep(10000);
  }
  expect(view.failed || view.sent_all, "a player that does not come back ends the file");
  media_session_close(id);
}

static void test_seek(void) {
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", "h264-aac.mp4", 1, &id, &facts) == MEDIA_OK, "open");
  struct asked first = {.id = id, .run = media_session_next_run(id)};
  pthread_t one;
  const int out = start(&first, &one);
  read_all(out, 1);
  struct asked second = {.id = id, .run = media_session_next_run(id), .from_ms = 7000};
  pthread_join(one, NULL);
  close(out);
  static struct media_session_view view;
  media_session_read(id, &view);
  expect(!view.failed, "a seek stops the old helper and is not a failure");
  pthread_t two;
  const int next = start(&second, &two);
  read_all(next, 1);
  for (int i = 0; i < WAIT_STEPS && !view.started; i++) {
    usleep(10000);
    media_session_read(id, &view);
  }
  expect(view.start_ms >= 6900 && view.start_ms <= 7100, "the new place");
  media_session_close(id);
  pthread_join(two, NULL);
  close(next);
}

static void test_cut(void) {
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", "h264-aac.mp4", 1, &id, &facts) == MEDIA_OK, "open");
  struct asked asked = {.id = id, .run = media_session_next_run(id)};
  pthread_t thread;
  const int out = start(&asked, &thread);
  read_all(out, 1);
  media_session_cut(id + 1);
  static struct media_session_view view;
  usleep(300000);
  expect(!media_session_read(id, &view) && !view.failed, "a cut of another session does nothing");
  media_session_cut(id);
  const struct timeval limit = {5, 0};
  setsockopt(out, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  static char left[65536];
  ssize_t got;
  while ((got = read(out, left, sizeof left)) > 0) {
  }
  expect(!got, "a cut ends the stream at once for the player");
  pthread_join(thread, NULL);
  close(out);
  struct asked repeated = {.id = id, .run = asked.run};
  const int refused = start(&repeated, &thread);
  expect(!read_all(refused, 1), "a run that was cut never plays again");
  pthread_join(thread, NULL);
  close(refused);
  struct asked again = {.id = id, .run = media_session_next_run(id), .from_ms = 7000};
  const int next = start(&again, &thread);
  expect(read_all(next, 1) > 0, "the same file starts again after a cut");
  media_session_close(id);
  pthread_join(thread, NULL);
  close(next);
}

static void test_refusals(void) {
  unsigned id = 77;
  static struct media_facts facts;
  int64_t bytes = 0;
  expect(media_session_open("usb-test", "vp9.webm", 1, &id, &facts) == MEDIA_OK && !facts.plays &&
    !strcmp(facts.refusal, "video_codec") && id == 77, "a refused video opens nothing");
  expect(media_session_facts("usb-test", "noise.mkv", &facts, &bytes) == MEDIA_OK &&
    !strcmp(facts.refusal, "unreadable"), "a broken file");
  expect(media_session_facts("usb-test", "none.mp4", &facts, &bytes) == MEDIA_NOT_FOUND, "no file");
  expect(media_session_open("usb-test", "h264-aac.mp4", 0, &id, &facts) == MEDIA_LOCKED,
    "a video without the PIN");
  expect(media_session_open("usb-test", "disguised.mp3", 0, &id, &facts) == MEDIA_LOCKED,
    "a video with the name of a song");
  expect(media_session_open("usb-test", "song.mp3", 0, &id, &facts) == MEDIA_OK, "a song");
  place_present = 0;
  expect(media_session_open("usb-test", "h264-aac.mp4", 1, &id, &facts) == MEDIA_GONE, "stick out");
  place_present = 1;
}

static void *read_silent_facts(void *argument) {
  static struct media_facts facts;
  int64_t bytes = 0;
  media_session_facts("usb-test", "silent.mp3", &facts, &bytes);
  *(volatile int *)argument = 1;
  return NULL;
}

static void test_start_beside_details(void) {
  unsigned id = 0;
  static struct media_facts facts;
  volatile int done = 0;
  pthread_t details;
  pthread_create(&details, NULL, read_silent_facts, (void *)&done);
  usleep(1000000);
  expect(media_session_open("usb-test", "h264-aac.mp4", 1, &id, &facts) == MEDIA_OK && !done,
    "a start does not wait for the details of a silent device");
  pthread_join(details, NULL);
  media_session_close(id);
}

static void test_long_subtitles(void) {
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", "film.mp4", 1, &id, &facts) == MEDIA_OK &&
    facts.subtitle_file, "a film with a subtitle file beside it");
  for (int from_ms = 0; from_ms <= 6000; from_ms += 6000) {
    struct asked asked = {.id = id, .run = media_session_next_run(id), .from_ms = from_ms};
    pthread_t thread;
    const int out = start(&asked, &thread);
    read_all(out, WHOLE_FILE);
    pthread_join(thread, NULL);
    close(out);
    for (int i = 0; i < WAIT_STEPS && file_lines < 2500; i++) usleep(10000);
    expect(file_lines == 2500 && first_line_pts == 2000 * 45, "all 2,500 subtitle lines arrive");
  }
  media_session_close(id);
}

static int fetched_files(void) {
  int found = 0;
  for (int file = 3; file < 256; file++) {
    char link[32];
    char path[256] = "";
    snprintf(link, sizeof link, "/proc/self/fd/%d", file);
    if (readlink(link, path, sizeof path - 1) > 0) found += strstr(path, "subtitles-") != NULL;
  }
  return found;
}

static void test_home_subtitles(void) {
  static const char *const with[] = {"film.mp4+film.srt", "captioned/film.mp4"};
  static const char *const without[] = {"film.mp4", "film.mp4+none.srt", "film.mp4+huge.srt",
    "film.mp4+page.srt", "film.mp4+to-own", "song.mp3+film.srt", "captioned-away/film.mp4"};
  static struct media_facts facts;
  for (size_t i = 0; i < sizeof with / sizeof with[0]; i++) {
    unsigned id = 0;
    int64_t bytes = 0;
    expect(media_session_facts("dlna-test", with[i], &facts, &bytes) == MEDIA_OK &&
      facts.subtitle_file, with[i]);
    expect(media_session_open("dlna-test", with[i], 1, &id, &facts) == MEDIA_OK && facts.plays &&
      facts.subtitle_file, with[i]);
    expect(fetched_files() == 1, "the subtitles are kept for the film");
    for (int from_ms = 0; from_ms <= 6000; from_ms += 6000) {
      struct asked asked = {.id = id, .run = media_session_next_run(id), .from_ms = from_ms};
      pthread_t thread;
      const int out = start(&asked, &thread);
      read_all(out, WHOLE_FILE);
      pthread_join(thread, NULL);
      close(out);
      for (int step = 0; step < WAIT_STEPS && file_lines < 2500; step++) usleep(10000);
      expect(file_lines == 2500 && first_line_pts == 2000 * 45, "all lines arrive from home");
    }
    media_session_close(id);
    for (int step = 0; step < WAIT_STEPS && fetched_files(); step++) usleep(10000);
    expect(!fetched_files(), "the subtitles go with the film");
  }
  for (size_t i = 0; i < sizeof without / sizeof without[0]; i++) {
    unsigned id = 0;
    expect(media_session_open("dlna-test", without[i], 1, &id, &facts) == MEDIA_OK &&
      facts.plays && !facts.subtitle_file, without[i]);
    media_session_close(id);
  }
}

static void test_large_file(void) {
  int file = -1;
  int64_t bytes = 0;
  char facts[MEDIA_HELPER_FACTS_BYTES] = "";
  const enum media_answer answer = media_files_open("/tmp", "huge.mp4", &file, &bytes);
  const struct media_helper_input input = {file, NULL, NULL, 0, NULL};
  expect(answer == MEDIA_OK && bytes > 5LL << 30, "a file over 4 GB opens with its size");
  expect(!media_helper_probe(&input, facts, sizeof facts) && strstr(facts, "\"plays\":true"),
    "a file over 4 GB reads");
  if (file >= 0) close(file);
}

static void test_streams(void) {
  const char *server = getenv("PUBLIC");
  const char *near = getenv("SERVER");
  if (!server || !near) return;
  char address[128];
  char facts[MEDIA_HELPER_FACTS_BYTES] = "";
  static struct media_facts read;
  static char text[4096];
  size_t used = 0;
  snprintf(address, sizeof address, "http://%s:8098/radio", server);
  struct media_helper_input input = {-1, address, NULL, 1, NULL};
  expect(!media_helper_probe(&input, facts, sizeof facts) && !media_facts_read(facts, &read) &&
    read.plays && !strcmp(read.station, "Caf\xc3\xa9 FM"), "a public station has its name");
  snprintf(address, sizeof address, "http://%s:8098/list.m3u", server);
  expect(!media_helper_text(&input, text, sizeof text, &used) && used == 47 &&
    !memcmp(text, "#EXTM3U\r\n", 9), "a playlist as it is");
  expect(!media_helper_text(&input, text, 47, &used) && used == 47, "a playlist that just fits");
  expect(media_helper_text(&input, text, 46, &used) && !used, "a playlist that is too large");
  snprintf(address, sizeof address, "http://%s:8098/page", server);
  expect(media_helper_text(&input, text, sizeof text, &used) && !used, "a web page");
  snprintf(address, sizeof address, "http://%s:8098/list.m3u", near);
  expect(media_helper_text(&input, text, sizeof text, &used), "a playlist at home");
  snprintf(address, sizeof address, "http://%s:8098/radio", near);
  expect(!media_helper_probe(&input, facts, sizeof facts) && !media_facts_read(facts, &read) &&
    media_facts_unopened(&read) && !strcmp(read.refusal, "address_refused"), "a station at home");
  snprintf(address, sizeof address, "http://%s:8098/file/halves.png", server);
  static unsigned char picture[12 + 200 * 150 * 4];
  expect(!media_helper_picture(&input, 200, 150, picture, sizeof picture, &used) &&
    used == sizeof picture, "a logo");
  snprintf(address, sizeof address, "http://%s:8098/file/halves.png", near);
  expect(media_helper_picture(&input, 200, 150, picture, sizeof picture, &used) || !used,
    "a logo at home");
}

static void *read_pictures(void *argument) {
  int *good = argument;
  for (int i = 0; i < 4; i++) {
    struct picture picture;
    *good += media_picture_read("usb-test", "turned.jpg", 170, 128, &picture) == MEDIA_OK &&
      picture.height == 128;
    picture_free(&picture);
  }
  return NULL;
}

static void *read_facts(void *argument) {
  int *good = argument;
  struct media_facts *facts = calloc(1, sizeof *facts);
  for (int i = 0; facts && i < 4; i++) {
    int64_t bytes = 0;
    *good += media_session_facts("usb-test", "tracks.mkv", facts, &bytes) == MEDIA_OK &&
      facts->plays;
  }
  free(facts);
  return NULL;
}

static void test_together(void) {
  unsigned id = 0;
  static struct media_facts facts;
  expect(media_session_open("usb-test", "h264-aac.mp4", 1, &id, &facts) == MEDIA_OK, "open");
  struct asked playing = {.id = id, .run = media_session_next_run(id)};
  pthread_t player;
  const int out = start(&playing, &player);
  read_all(out, 1);
  int good[4] = {0};
  pthread_t threads[4];
  for (int i = 0; i < 4; i++) {
    pthread_create(&threads[i], NULL, i < 2 ? read_pictures : read_facts, &good[i]);
  }
  for (int i = 0; i < 4; i++) pthread_join(threads[i], NULL);
  expect(good[0] == 4 && good[1] == 4 && good[2] == 4 && good[3] == 4,
    "pictures and facts from four threads while a video plays");
  static struct media_session_view view;
  expect(!media_session_read(id, &view) && !view.failed, "the video still plays");
  media_session_close(id);
  pthread_join(player, NULL);
  close(out);
}

static void test_pictures(void) {
  struct picture picture;
  expect(media_picture_read("usb-test", "turned.jpg", 1280, 720, &picture) == MEDIA_OK &&
    picture.width == 540 && picture.height == 720, "a picture turns upright and fits");
  picture_free(&picture);
  expect(media_picture_read("usb-test", "noise.mkv", 1280, 720, &picture) == MEDIA_UNREADABLE,
    "a file that is no picture");
}

int main(void) {
  mkdir(DATA, 0755);
  if (system("cp /tmp/media-program " DATA "/freetvbox-media")) return 1;
  media_helper_prepare(DATA, "/nowhere");
  expect(media_helper_ready(), "the helper is found");
  test_play();
  test_languages();
  test_player_opens_four_times("tracks.mkv", 0, 1500, 100000);
  test_player_opens_four_times("tracks.mkv", 6000, 1500, 50000);
  test_player_opens_four_times("song.mp3", 0, 1500, 100000);
  test_player_opens_four_times("song.mp3", 8000, 1500, 30000);
  test_player_opens_four_times("gap-250.ts", 27000, 10500, 100000);
  test_player_opens_four_times("gap-50.ts", 27000, 2500, 100000);
  test_next_connection_is_quick();
  test_right_through_a_film();
  test_last_gap_from_a_device();
  test_start_in_the_last_gap();
  test_positions();
  test_player_that_stays_away();
  test_seek();
  test_cut();
  test_refusals();
  test_pictures();
  test_together();
  test_start_beside_details();
  test_long_subtitles();
  test_home_subtitles();
  test_large_file();
  test_streams();
  if (failures) return 1;
  printf("media session tests passed\n");
  return 0;
}

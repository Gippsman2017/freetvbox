#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "apart.h"
#include "captions.h"
#include "cue_store.h"
#include "media_choice.h"
#include "media_helper.h"
#include "media_progress.h"
#include "media_session.h"
#include "monotonic.h"
#include "player_connection.h"
#include "settings.h"

#define LINE_BYTES 1200
#define TICKS_PER_MS (CUE_CLOCK_HZ / 1000)
#define OPEN_AGAIN_MS 10000
#define PLAYER_BACK_MS 5000
#define SUBTITLE_BYTES_LIMIT (4 * 1024 * 1024)
#define FETCHED_SUBTITLES "/tmp/freetvbox-subtitles-XXXXXX"

enum purpose { FOR_DETAILS, FOR_START };

struct line_reader {
  int file;
  unsigned session;
  unsigned run;
  unsigned opening;
  int whole_file;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct media_session_view current;
static struct media_source current_source = {.file = -1};
static int current_subtitles = -1;
static pid_t streaming;
static int streaming_client = -1;
static unsigned newest_run;
static unsigned newest_id;
static unsigned newest_opening;
static unsigned openings_of_run;
static int run_was_sent;
static int64_t run_starts_ms;
static int64_t run_starts_byte;
static int64_t run_after_ms;
static struct player_openings openings;
static int64_t run_began_ms;
static int64_t player_left_ms;

static enum media_answer read_facts_of(const char *place, const char *path,
  const struct media_source *source, enum purpose purpose, struct media_facts *facts);
static int open_subtitles(const char *place, const char *path, const struct media_source *source,
  const struct media_facts *facts);
static int fetch_subtitles(const char *address, const char *host);
static int first_subtitles(const struct media_facts *facts, const struct film_choices *last);
static int take_choice_locked(int audio, int subtitle, struct film_choices *last);
static const struct media_track *newly_chosen(const struct media_track *tracks, int count,
  int before, int chosen);
static void keep_language(const struct media_track *track, char *out, size_t size);
static int file_with(const char *bytes, size_t size);
static int open_subtitles_beside(const char *place, const char *path);
static int start_lines(const struct line_reader *lines);
static void note_last_key_locked(unsigned ms);
static int may_open_locked(unsigned id, unsigned run);
static int64_t place_of_run_locked(int64_t from_ms);
static int64_t after_of_run_locked(int64_t after_ms);
static void start_subtitle_file(unsigned session, unsigned run, unsigned opening);
static void *read_lines(void *argument);
static void take_line(const struct line_reader *reader, char *line);
static void take_cue(const char *line, int whole_file);
static void unfold(char *text);
static int is_run(unsigned id, unsigned run);
static int is_newest(unsigned id, unsigned run, unsigned opening);
static void drop_current(void);

enum media_answer media_session_facts(const char *place, const char *path,
  struct media_facts *facts, int64_t *bytes) {
  const struct media_place_sources sources = media_places_of_box();
  struct media_source source;
  const enum media_answer answer = media_place_open(&sources, place, path, &source);
  if (answer != MEDIA_OK) return answer;
  *bytes = source.bytes;
  const enum media_answer read = read_facts_of(place, path, &source, FOR_DETAILS, facts);
  media_source_close(&source);
  if (read == MEDIA_OK && !facts->plays) {
    media_progress_note_refusal(source.bytes, source.name, facts->refusal);
  }
  return read;
}

enum media_answer media_session_open(const char *place, const char *path, int video_allowed,
  unsigned *id, struct media_facts *facts) {
  const struct media_place_sources sources = media_places_of_box();
  struct media_source source;
  enum media_answer answer = media_place_open(&sources, place, path, &source);
  if (answer == MEDIA_OK) answer = read_facts_of(place, path, &source, FOR_START, facts);
  if (answer == MEDIA_OK && facts->kind == MEDIA_VIDEO && !video_allowed) answer = MEDIA_LOCKED;
  if (answer != MEDIA_OK || !facts->plays) {
    if (answer == MEDIA_OK) {
      media_progress_note_refusal(source.bytes, source.name, facts->refusal);
    }
    media_source_close(&source);
    return answer;
  }
  const int subtitles = open_subtitles(place, path, &source, facts);
  facts->subtitle_file = subtitles >= 0;
  const struct film_choices last = settings_film_choices();
  facts->first_audio = media_choice_sound(facts, last.sound_language,
    last.sound_described || settings_prefer_audio_description());
  const int first_subtitle = first_subtitles(facts, &last);
  pthread_mutex_lock(&lock);
  drop_current();
  current = (struct media_session_view){.id = ++newest_id, .bytes = source.bytes, .facts = *facts,
    .audio = facts->first_audio, .subtitle = first_subtitle, .first_subtitle = first_subtitle};
  snprintf(current.place, sizeof current.place, "%s", place);
  snprintf(current.path, sizeof current.path, "%s", path);
  snprintf(current.name, sizeof current.name, "%s", source.name);
  current_source = source;
  current_subtitles = subtitles;
  *id = current.id;
  pthread_mutex_unlock(&lock);
  return MEDIA_OK;
}

int media_session_read(unsigned id, struct media_session_view *view) {
  pthread_mutex_lock(&lock);
  const int found = id && current.id == id;
  if (found && player_left_ms && monotonic_ms() - player_left_ms > PLAYER_BACK_MS) {
    current.failed = 1;
  }
  if (found) *view = current;
  pthread_mutex_unlock(&lock);
  if (!found) return -1;
  const struct media_place_sources sources = media_places_of_box();
  view->place_gone = !media_place_present(&sources, view->place);
  return 0;
}

void media_session_choose(unsigned id, int audio, int subtitle) {
  struct film_choices last = settings_film_choices();
  pthread_mutex_lock(&lock);
  const int chosen = id && current.id == id && take_choice_locked(audio, subtitle, &last);
  pthread_mutex_unlock(&lock);
  if (chosen) settings_set_film_choices(&last);
}

unsigned media_session_next_run(unsigned id) {
  pthread_mutex_lock(&lock);
  const int known = id && current.id == id;
  if (known) {
    current.run = ++newest_run;
    current.started = 0;
    current.sent_all = 0;
    current.failed = 0;
    openings_of_run = 0;
    run_was_sent = 0;
    run_starts_ms = 0;
    run_starts_byte = 0;
    openings.count = 0;
    run_began_ms = monotonic_ms();
    player_left_ms = 0;
    media_helper_stop(streaming);
  }
  const unsigned run = known ? current.run : 0;
  pthread_mutex_unlock(&lock);
  return run;
}

int media_session_stream(int client, unsigned id, unsigned run, int64_t from_ms,
  int64_t after_ms) {
  int lines[2];
  if (pipe(lines)) return -1;
  fcntl(lines[0], F_SETFD, FD_CLOEXEC);
  fcntl(lines[1], F_SETFD, FD_CLOEXEC);
  pthread_mutex_lock(&lock);
  pid_t child = -1;
  unsigned opening = 0;
  if (may_open_locked(id, run)) {
    opening = ++newest_opening;
    if (openings_of_run++) captions_forget_cues();
    run_after_ms = after_ms;
    current.sent_all = 0;
    player_left_ms = 0;
    media_helper_stop(streaming);
    const int inside = current.subtitle == MEDIA_SUBTITLE_FILE ? MEDIA_HELPER_NO_SUBTITLES
      : current.subtitle;
    const struct media_helper_play play = {
      .input = {current_source.file, current_source.address[0] ? current_source.address : NULL,
        current_source.host, 0, NULL},
      .output = client, .lines = lines[1], .from_ms = place_of_run_locked(from_ms),
      .after_ms = after_of_run_locked(after_ms), .at_byte = run_starts_byte, .audio = current.audio,
      .subtitle = inside};
    child = media_helper_play(&play);
    streaming = child;
    streaming_client = child < 0 ? -1 : client;
    if (child < 0) current.failed = 1;
  }
  pthread_mutex_unlock(&lock);
  close(lines[1]);
  if (child < 0) {
    close(lines[0]);
    return -1;
  }
  if (start_lines(&(struct line_reader){lines[0], id, run, opening, 0})) {
    media_helper_stop(child);
  }
  start_subtitle_file(id, run, opening);
  const int code = media_helper_wait(child);
  const int left = player_connection_left(client);
  pthread_mutex_lock(&lock);
  if (streaming == child) {
    streaming = 0;
    streaming_client = -1;
    if (is_newest(id, run, opening) && code) {
      if (left) player_left_ms = monotonic_ms();
      else current.failed = 1;
    }
  }
  pthread_mutex_unlock(&lock);
  printf("FREETVBOXD MEDIA STREAM SESSION=%u RUN=%u OPENING=%u FROM_MS=%lld PLAYER_LEFT=%d "
    "CODE=%d\n", id, run, opening, (long long)from_ms, left, code);
  return 0;
}

void media_session_forget_last_key(unsigned id) {
  pthread_mutex_lock(&lock);
  if (id && current.id == id) current.last_key_known = 0;
  pthread_mutex_unlock(&lock);
}

void media_session_cut(unsigned id) {
  pthread_mutex_lock(&lock);
  if (id && current.id == id) {
    current.run = 0;
    media_helper_stop(streaming);
    if (streaming_client >= 0) shutdown(streaming_client, SHUT_RDWR);
  }
  pthread_mutex_unlock(&lock);
}

void media_session_close(unsigned id) {
  pthread_mutex_lock(&lock);
  if (id && current.id == id) drop_current();
  pthread_mutex_unlock(&lock);
}

static enum media_answer read_facts_of(const char *place, const char *path,
  const struct media_source *source, enum purpose purpose, struct media_facts *facts) {
  const struct media_helper_input input = {source->file,
    source->address[0] ? source->address : NULL, source->host, 0, NULL};
  static pthread_mutex_t one_at_a_time[] = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER};
  char *text = malloc(MEDIA_HELPER_FACTS_BYTES);
  if (!text) return MEDIA_NO_MEMORY;
  pthread_mutex_lock(&one_at_a_time[purpose]);
  const int unread = media_helper_probe(&input, text, MEDIA_HELPER_FACTS_BYTES);
  pthread_mutex_unlock(&one_at_a_time[purpose]);
  const int unclear = unread || media_facts_read(text, facts) || media_facts_unopened(facts);
  free(text);
  if (unclear) {
    const struct media_place_sources sources = media_places_of_box();
    if (!media_place_present(&sources, place)) return MEDIA_GONE;
    memset(facts, 0, sizeof *facts);
    facts->kind = media_kind_of(source->name);
    facts->first_audio = MEDIA_HELPER_CHOOSE_AUDIO;
    snprintf(facts->refusal, sizeof facts->refusal, "unreadable");
    snprintf(facts->name, sizeof facts->name, "%s", source->name);
    return MEDIA_OK;
  }
  snprintf(facts->name, sizeof facts->name, "%s", source->name);
  if (source->subtitles[0]) {
    snprintf(facts->subtitle_address, sizeof facts->subtitle_address, "%s", source->subtitles);
  }
  if (facts->kind != MEDIA_VIDEO) return MEDIA_OK;
  if (media_place_is_home(place)) {
    facts->subtitle_file = facts->subtitle_address[0] != 0;
    return MEDIA_OK;
  }
  const int subtitles = open_subtitles_beside(place, path);
  facts->subtitle_file = subtitles >= 0;
  if (subtitles >= 0) close(subtitles);
  return MEDIA_OK;
}

static int open_subtitles(const char *place, const char *path, const struct media_source *source,
  const struct media_facts *facts) {
  if (!facts->subtitle_file) return -1;
  return media_place_is_home(place)
    ? fetch_subtitles(facts->subtitle_address, source->host)
    : open_subtitles_beside(place, path);
}

static int first_subtitles(const struct media_facts *facts, const struct film_choices *last) {
  const int track = media_choice_subtitles(facts, last->subtitle_language,
    last->subtitle_hearing_impaired);
  if (!facts->subtitle_file) return track < 0 ? MEDIA_HELPER_NO_SUBTITLES : track;
  const int wanted_inside = last->subtitle_inside && track >= 0 && media_choice_same_language(
    media_choice_language(&facts->subtitles[track]), last->subtitle_language);
  return wanted_inside ? track : MEDIA_SUBTITLE_FILE;
}

static int take_choice_locked(int audio, int subtitle, struct film_choices *last) {
  const struct media_facts *facts = &current.facts;
  const struct media_track *sound = newly_chosen(facts->audio, facts->audio_count, current.audio,
    audio);
  const struct media_track *subtitles = newly_chosen(facts->subtitles, facts->subtitle_count,
    current.subtitle, subtitle);
  const int takes_file = subtitle != current.subtitle && subtitle == MEDIA_SUBTITLE_FILE;
  current.audio = audio;
  current.subtitle = subtitle;
  if (takes_file) last->subtitle_inside = 0;
  if (sound) {
    last->sound_described = media_choice_described(sound);
    keep_language(sound, last->sound_language, sizeof last->sound_language);
  }
  if (subtitles) {
    if (facts->subtitle_file) last->subtitle_inside = 1;
    last->subtitle_hearing_impaired = media_choice_hearing_impaired(subtitles);
    keep_language(subtitles, last->subtitle_language, sizeof last->subtitle_language);
  }
  return sound || subtitles || takes_file;
}

static const struct media_track *newly_chosen(const struct media_track *tracks, int count,
  int before, int chosen) {
  return chosen != before && chosen >= 0 && chosen < count ? &tracks[chosen] : NULL;
}

static void keep_language(const struct media_track *track, char *out, size_t size) {
  const char *language = media_choice_language(track);
  if (language[0]) snprintf(out, size, "%s", language);
}

static int fetch_subtitles(const char *address, const char *host) {
  const struct media_helper_input input = {-1, address, host, 0, NULL};
  char *text = malloc(SUBTITLE_BYTES_LIMIT);
  size_t used = 0;
  const int failed = !text || media_helper_subtitles(&input, text, SUBTITLE_BYTES_LIMIT, &used);
  const int file = failed ? -1 : file_with(text, used);
  free(text);
  printf("FREETVBOXD MEDIA SUBTITLES BYTES=%zu FAILED=%d\n", used, file < 0);
  return file;
}

static int file_with(const char *bytes, size_t size) {
  char path[] = FETCHED_SUBTITLES;
  const int file = mkstemp(path);
  if (file < 0) return -1;
  fcntl(file, F_SETFD, FD_CLOEXEC);
  unlink(path);
  size_t written = 0;
  while (written < size) {
    const ssize_t part = write(file, bytes + written, size - written);
    if (part < 0 && errno == EINTR) continue;
    if (part <= 0) break;
    written += (size_t)part;
  }
  if (written == size) return file;
  close(file);
  return -1;
}

static int open_subtitles_beside(const char *place, const char *path) {
  static const char *const endings[] = {".srt", ".en.srt", ".eng.srt", ".SRT"};
  const struct media_place_sources sources = media_places_of_box();
  const char *dot = strrchr(path, '.');
  if (!dot) return -1;
  for (size_t i = 0; i < sizeof endings / sizeof endings[0]; i++) {
    char beside[MEDIA_PATH_LIMIT + 16];
    snprintf(beside, sizeof beside, "%.*s%s", (int)(dot - path), path, endings[i]);
    struct media_source source;
    if (media_place_open(&sources, place, beside, &source) != MEDIA_OK) continue;
    if (source.bytes > 0 && source.bytes <= SUBTITLE_BYTES_LIMIT) return source.file;
    media_source_close(&source);
  }
  return -1;
}

static int start_lines(const struct line_reader *lines) {
  struct line_reader *reader = malloc(sizeof *reader);
  pthread_t thread;
  if (reader) *reader = *lines;
  if (!reader || pthread_create(&thread, NULL, read_lines, reader)) {
    free(reader);
    close(lines->file);
    return -1;
  }
  pthread_detach(thread);
  return 0;
}

static void note_last_key_locked(unsigned ms) {
  current.last_key_ms = ms;
  current.last_key_known = 1;
}

static int may_open_locked(unsigned id, unsigned run) {
  if (!run || !is_run(id, run) || current.failed) return 0;
  const int64_t now_ms = monotonic_ms();
  if (run_was_sent && now_ms - run_began_ms > OPEN_AGAIN_MS) return 0;
  if (!player_openings_loop(&openings, now_ms)) return 1;
  current.failed = 1;
  media_helper_stop(streaming);
  return 0;
}

static int64_t place_of_run_locked(int64_t from_ms) {
  const int found = from_ms > 0 && run_starts_ms > 0 && current.facts.kind == MEDIA_VIDEO;
  return found ? run_starts_ms + 1 : from_ms;
}

static int64_t after_of_run_locked(int64_t after_ms) {
  const int none_later = run_starts_ms > 0 && run_starts_ms <= after_ms;
  return none_later ? 0 : after_ms;
}

static void start_subtitle_file(unsigned session, unsigned run, unsigned opening) {
  pthread_mutex_lock(&lock);
  const int wanted = is_newest(session, run, opening) && current.subtitle == MEDIA_SUBTITLE_FILE &&
    current_subtitles >= 0;
  const int file = wanted ? fcntl(current_subtitles, F_DUPFD_CLOEXEC, 3) : -1;
  if (is_newest(session, run, opening)) captions_start_file();
  pthread_mutex_unlock(&lock);
  int lines[2];
  if (file < 0) return;
  if (pipe(lines)) {
    close_apart(file);
    return;
  }
  fcntl(lines[0], F_SETFD, FD_CLOEXEC);
  fcntl(lines[1], F_SETFD, FD_CLOEXEC);
  const pid_t child = media_helper_lines(file, lines[1]);
  close_apart(file);
  close(lines[1]);
  const int unread = child < 0 ||
    start_lines(&(struct line_reader){lines[0], session, run, opening, 1});
  if (child < 0) close(lines[0]);
  if (unread) media_helper_stop(child);
  if (child > 0) media_helper_wait(child);
}

static void *read_lines(void *argument) {
  struct line_reader reader = *(struct line_reader *)argument;
  free(argument);
  FILE *lines = fdopen(reader.file, "r");
  if (!lines) {
    close(reader.file);
    return NULL;
  }
  char line[LINE_BYTES];
  while (fgets(line, sizeof line, lines)) take_line(&reader, line);
  fclose(lines);
  return NULL;
}

static void take_line(const struct line_reader *reader, char *line) {
  line[strcspn(line, "\n")] = 0;
  pthread_mutex_lock(&lock);
  const int ours = is_newest(reader->session, reader->run, reader->opening);
  if (ours && !strncmp(line, "start ", 6)) {
    const long long start = atoll(line + 6);
    current.start_ms = start > 0 ? (unsigned)start : 0;
    current.started = 1;
    if (!run_starts_ms) run_starts_ms = current.start_ms;
    const int none_later = run_after_ms > 0 && start <= run_after_ms;
    if (none_later && current.facts.kind == MEDIA_VIDEO) note_last_key_locked(current.start_ms);
  }
  if (ours && !strncmp(line, "byte ", 5) && !run_starts_byte) run_starts_byte = atoll(line + 5);
  if (ours && !strncmp(line, "end ", 4)) {
    const long long end = atoll(line + 4);
    if (!current.facts.length_ms && end > 0) current.facts.length_ms = (unsigned)end;
    current.sent_all = 1;
    run_was_sent = 1;
  }
  if (ours && !strncmp(line, "cue ", 4)) take_cue(line + 4, reader->whole_file);
  pthread_mutex_unlock(&lock);
}

static void take_cue(const char *line, int whole_file) {
  long long start_ms = 0;
  long long end_ms = 0;
  int text_at = 0;
  if (sscanf(line, "%lld %lld %n", &start_ms, &end_ms, &text_at) < 2 || !text_at) return;
  if (start_ms < 0 || end_ms <= start_ms || end_ms > INT32_MAX) return;
  char text[TELETEXT_CUE_TEXT];
  snprintf(text, sizeof text, "%s", line + text_at);
  unfold(text);
  const uint32_t start = (uint32_t)(start_ms + MEDIA_HELPER_LEAD_MS) * TICKS_PER_MS;
  const uint32_t end = (uint32_t)(end_ms + MEDIA_HELPER_LEAD_MS) * TICKS_PER_MS;
  if (whole_file) captions_take_file_line(start, end, text);
  else captions_take_cue(start, end, text);
}

static void unfold(char *text) {
  char *out = text;
  for (const char *at = text; *at; at++) {
    if (*at != '\\' || !at[1]) *out++ = *at;
    else *out++ = *++at == 'n' ? '\n' : *at;
  }
  *out = 0;
}

static int is_run(unsigned id, unsigned run) {
  return id && current.id == id && current.run == run;
}

static int is_newest(unsigned id, unsigned run, unsigned opening) {
  return is_run(id, run) && opening == newest_opening;
}

static void drop_current(void) {
  media_helper_stop(streaming);
  close_apart(current_source.file);
  close_apart(current_subtitles);
  memset(&current_source, 0, sizeof current_source);
  current_source.file = -1;
  current_subtitles = -1;
  memset(&current, 0, sizeof current);
}

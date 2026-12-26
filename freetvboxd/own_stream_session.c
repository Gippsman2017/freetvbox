#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "monotonic.h"
#include "own_stream_engine.h"
#include "own_stream_rules.h"
#include "own_stream_session.h"
#include "player_connection.h"

#define LINE_BYTES 1200
#define TITLE_WORD "title "
#define START_WORD "start "
#define REFUSED_WORD "refused "
#define VIDEO_LINE "kind video"
#define LAST_LINES_SECONDS 1

struct line_reader {
  int file;
  unsigned run;
  unsigned opening;
};

static pthread_mutex_t session_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t lines_change = PTHREAD_COND_INITIALIZER;
static char session_address[OWN_STREAM_ADDRESS_SIZE];
static unsigned session_run;
static unsigned newest_run;
static unsigned newest_opening;
static unsigned lines_read_opening;
static struct player_openings openings;
static enum own_stream_link session_link;
static char session_title[UI_LONG_TEXT];
static char session_refusal[OWN_STREAM_WORD_SIZE];
static int session_video;
static int session_sound_only;
static pid_t streaming;
static int streaming_to = -1;

static void end_locked(void);
static int may_open_locked(unsigned run);
static int is_newest_locked(unsigned run, unsigned opening);
static void wait_for_last_lines_locked(unsigned run, unsigned opening);
static int start_lines(const struct line_reader *lines);
static void *read_lines(void *argument);
static void take_line(const struct line_reader *reader, char *line);

unsigned own_stream_session_open(const char *address, int sound_only) {
  pthread_mutex_lock(&session_lock);
  end_locked();
  snprintf(session_address, sizeof session_address, "%s", address);
  session_sound_only = sound_only;
  session_run = ++newest_run;
  session_link = OWN_STREAM_LINK_CONNECTING;
  const unsigned run = session_run;
  pthread_mutex_unlock(&session_lock);
  return run;
}

void own_stream_session_read(unsigned run, struct own_stream_session_view *view) {
  memset(view, 0, sizeof *view);
  pthread_mutex_lock(&session_lock);
  if (run && run == session_run) {
    view->link = session_link;
    view->video = session_video;
    snprintf(view->title, sizeof view->title, "%s", session_title);
    snprintf(view->refusal, sizeof view->refusal, "%s", session_refusal);
  }
  pthread_mutex_unlock(&session_lock);
}

int own_stream_session_serve(int client, unsigned run) {
  int lines[2];
  if (pipe(lines)) return -1;
  fcntl(lines[0], F_SETFD, FD_CLOEXEC);
  fcntl(lines[1], F_SETFD, FD_CLOEXEC);
  pthread_mutex_lock(&session_lock);
  pid_t child = -1;
  unsigned opening = 0;
  if (may_open_locked(run)) {
    opening = ++newest_opening;
    if (streaming) own_stream_engine_stop(streaming);
    child = own_stream_engine_play(session_address, session_sound_only, client, lines[1]);
    streaming = child > 0 ? child : 0;
    streaming_to = child > 0 ? client : -1;
    if (child < 0) session_link = OWN_STREAM_LINK_ENDED;
  }
  pthread_mutex_unlock(&session_lock);
  close(lines[1]);
  if (child < 0) {
    close(lines[0]);
    return -1;
  }
  const int lines_come = !start_lines(&(struct line_reader){lines[0], run, opening});
  if (!lines_come) own_stream_engine_stop(child);
  own_stream_engine_watch(child);
  const int left = player_connection_left(client);
  pthread_mutex_lock(&session_lock);
  if (streaming == child) {
    streaming = 0;
    streaming_to = -1;
  }
  if (lines_come) wait_for_last_lines_locked(run, opening);
  if (is_newest_locked(run, opening)) {
    session_link = left ? OWN_STREAM_LINK_CONNECTING : OWN_STREAM_LINK_ENDED;
  }
  pthread_mutex_unlock(&session_lock);
  const int code = own_stream_engine_wait(child);
  printf("FREETVBOXD OWN_STREAM RUN=%u OPENING=%u PLAYER_LEFT=%d CODE=%d\n", run, opening, left,
    code);
  return 0;
}

void own_stream_session_fail(void) {
  pthread_mutex_lock(&session_lock);
  if (session_run) session_link = OWN_STREAM_LINK_ENDED;
  pthread_mutex_unlock(&session_lock);
}

void own_stream_session_close(void) {
  pthread_mutex_lock(&session_lock);
  end_locked();
  pthread_mutex_unlock(&session_lock);
}

static void end_locked(void) {
  if (streaming) own_stream_engine_stop(streaming);
  if (streaming_to >= 0) shutdown(streaming_to, SHUT_RDWR);
  session_video = 0;
  session_run = 0;
  openings.count = 0;
  session_link = OWN_STREAM_LINK_CLOSED;
  session_address[0] = 0;
  session_title[0] = 0;
  session_refusal[0] = 0;
  pthread_cond_broadcast(&lines_change);
}

static int may_open_locked(unsigned run) {
  if (!run || run != session_run || session_link == OWN_STREAM_LINK_ENDED) return 0;
  if (!player_openings_loop(&openings, monotonic_ms())) return 1;
  if (streaming) own_stream_engine_stop(streaming);
  session_link = OWN_STREAM_LINK_ENDED;
  return 0;
}

static int is_newest_locked(unsigned run, unsigned opening) {
  return run == session_run && opening == newest_opening;
}

static void wait_for_last_lines_locked(unsigned run, unsigned opening) {
  struct timespec limit;
  clock_gettime(CLOCK_REALTIME, &limit);
  limit.tv_sec += LAST_LINES_SECONDS;
  int waited = 0;
  while (!waited && is_newest_locked(run, opening) && lines_read_opening != opening) {
    waited = pthread_cond_timedwait(&lines_change, &session_lock, &limit);
  }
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

static void *read_lines(void *argument) {
  const struct line_reader reader = *(struct line_reader *)argument;
  free(argument);
  FILE *lines = fdopen(reader.file, "r");
  if (!lines) {
    close(reader.file);
    return NULL;
  }
  char line[LINE_BYTES];
  int whole = 1;
  while (fgets(line, sizeof line, lines)) {
    const int starts = whole;
    whole = strchr(line, '\n') != NULL;
    if (starts) take_line(&reader, line);
  }
  fclose(lines);
  pthread_mutex_lock(&session_lock);
  if (is_newest_locked(reader.run, reader.opening)) lines_read_opening = reader.opening;
  pthread_cond_broadcast(&lines_change);
  pthread_mutex_unlock(&session_lock);
  return NULL;
}

static void take_line(const struct line_reader *reader, char *line) {
  line[strcspn(line, "\n")] = 0;
  const int starts = !strncmp(line, START_WORD, sizeof START_WORD - 1);
  const int titled = !strncmp(line, TITLE_WORD, sizeof TITLE_WORD - 1);
  const int refused = !strncmp(line, REFUSED_WORD, sizeof REFUSED_WORD - 1);
  const int shows_video = !strcmp(line, VIDEO_LINE);
  if (!starts && !titled && !refused && !shows_video) return;
  pthread_mutex_lock(&session_lock);
  const int newest = is_newest_locked(reader->run, reader->opening);
  if (newest && starts && session_link == OWN_STREAM_LINK_CONNECTING) {
    session_link = OWN_STREAM_LINK_PLAYING;
  }
  if (reader->run == session_run && shows_video) session_video = 1;
  if (newest && titled) {
    own_stream_fold_text(line + sizeof TITLE_WORD - 1, session_title, sizeof session_title);
  }
  if (newest && refused) {
    printf("FREETVBOXD OWN_STREAM RUN=%u REFUSAL=%s\n", reader->run,
      line + sizeof REFUSED_WORD - 1);
    own_stream_fold_text(line + sizeof REFUSED_WORD - 1, session_refusal, sizeof session_refusal);
  }
  pthread_mutex_unlock(&session_lock);
}

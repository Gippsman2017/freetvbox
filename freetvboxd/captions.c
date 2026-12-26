#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "captions.h"
#include "cue_store.h"
#include "freetvboxd.h"
#include "large_file.h"
#include "player.h"
#include "subtitle_list.h"
#include "teletext.h"
#include "ts_tracks.h"

#define PATH_TEXT 512
#define CHUNK_PACKETS 512
#define CHUNK_BYTES (TS_PACKET_SIZE * CHUNK_PACKETS)
#define IDLE_US 300000
#define END_OF_FILE_US 500000
#define TAP_IDLE_US 20000
#define AHEAD_TICKS (CUE_CLOCK_HZ * 60)
#define BEHIND_SLACK_TICKS (CUE_CLOCK_HZ * 1)
#define CATCH_UP_TICKS (CUE_CLOCK_HZ * 30)
#define LEAD_TICKS (CUE_CLOCK_HZ * 3)
#define LEAD_MS 3000
#define POSITION_TRIES 5
#define PROBE_BYTES (8 * 1024 * 1024)
#define DEFAULT_BYTES_PER_SECOND 1000000ULL
#define STATS_INTERVAL_SECONDS 30

struct reader {
  int fd;
  uint64_t size;
  uint64_t offset;
  int positioned;
  int first_known;
  uint32_t first_pts;
  unsigned char partial[TS_PACKET_SIZE];
  size_t partial_used;
};

struct probe {
  uint64_t offset;
  uint32_t pts;
};

static pthread_mutex_t captions_lock = PTHREAD_MUTEX_INITIALIZER;
static struct cue_store store;
static struct subtitle_list file_lines;
static struct teletext_decoder live_decoder;
static struct teletext_decoder recording_decoder;
static volatile uint16_t live_pid;
static volatile int wanted;
static pthread_t tap_thread;
static int tap_running;
static volatile int tap_stopping;
static int tap_tuner;
static pthread_t reader_thread;
static int reader_running;
static volatile int reader_stopping;
static char reader_path[PATH_TEXT];
static unsigned cues_added;
static uint32_t cue_end;
static int cue_end_pending;
static unsigned lookups;
static unsigned lookups_shown;

static void end_pending_cue(uint32_t pts);
static void store_cue(void *context, uint32_t pts, const char *text);
static void feed_packet(struct teletext_decoder *decoder, const unsigned char *packet);
static void *read_tap(void *argument);
static int read_live_pid(int tuner, uint16_t pid, const volatile int *stopping);
static void *read_recording(void *argument);
static int needs_position(const struct reader *reader, uint32_t video);
static void position(struct reader *reader, uint32_t video);
static uint64_t first_guess(const struct reader *reader);
static int probe_at(struct reader *reader, uint64_t offset, struct probe *found);
static uint64_t corrected_offset(const struct reader *reader, const struct probe *probes,
  int count, uint32_t video);
static void restart_at(struct reader *reader, uint64_t offset);
static size_t read_chunk(struct reader *reader);
static void take_bytes(struct reader *reader, struct teletext_decoder *decoder,
  const unsigned char *data, size_t size);
static void stop_threads(void);
static uint16_t pid_of(const unsigned char *packet);
static long monotonic_seconds(void);
static void say(const char *format, ...);

void captions_watch_live(int tuner, uint16_t pid, uint16_t page, int fed_by_timeshift) {
  stop_threads();
  pthread_mutex_lock(&captions_lock);
  cue_store_clear(&store);
  subtitle_list_clear(&file_lines);
  teletext_init(&live_decoder, pid, page, store_cue, NULL);
  cues_added = 0;
  live_pid = pid;
  pthread_mutex_unlock(&captions_lock);
  say("CAPTIONS LIVE TUNER=%d PID=%u PAGE=%x SOURCE=%s", tuner, pid, page,
    fed_by_timeshift ? "timeshift" : "tap");
  if (!pid || fed_by_timeshift) return;
  tap_tuner = tuner;
  tap_stopping = 0;
  tap_running = !pthread_create(&tap_thread, NULL, read_tap, NULL);
}

void captions_watch_recording(const char *path, uint16_t pid, uint16_t page) {
  stop_threads();
  pthread_mutex_lock(&captions_lock);
  live_pid = 0;
  cue_store_clear(&store);
  subtitle_list_clear(&file_lines);
  teletext_init(&recording_decoder, pid, page, store_cue, NULL);
  cues_added = 0;
  pthread_mutex_unlock(&captions_lock);
  say("CAPTIONS RECORDING PID=%u PAGE=%x", pid, page);
  if (!pid) return;
  snprintf(reader_path, sizeof reader_path, "%s", path);
  reader_stopping = 0;
  reader_running = !pthread_create(&reader_thread, NULL, read_recording, NULL);
}

void captions_watch_media(void) {
  captions_stop();
  say("CAPTIONS MEDIA");
}

void captions_take_cue(uint32_t start_pts, uint32_t end_pts, const char *text) {
  pthread_mutex_lock(&captions_lock);
  end_pending_cue(start_pts);
  cues_added++;
  cue_store_add(&store, start_pts, text);
  cue_end = end_pts;
  cue_end_pending = 1;
  pthread_mutex_unlock(&captions_lock);
}

void captions_forget_cues(void) {
  pthread_mutex_lock(&captions_lock);
  cue_store_clear(&store);
  cue_end_pending = 0;
  pthread_mutex_unlock(&captions_lock);
}

void captions_start_file(void) {
  pthread_mutex_lock(&captions_lock);
  subtitle_list_clear(&file_lines);
  pthread_mutex_unlock(&captions_lock);
}

void captions_take_file_line(uint32_t start_pts, uint32_t end_pts, const char *text) {
  pthread_mutex_lock(&captions_lock);
  if (!subtitle_list_add(&file_lines, start_pts, end_pts, text)) cues_added++;
  pthread_mutex_unlock(&captions_lock);
}

void captions_stop(void) {
  live_pid = 0;
  stop_threads();
  pthread_mutex_lock(&captions_lock);
  cue_store_clear(&store);
  subtitle_list_clear(&file_lines);
  cue_end_pending = 0;
  pthread_mutex_unlock(&captions_lock);
}

void captions_take_live_packet(const unsigned char *packet) {
  const uint16_t pid = live_pid;
  if (!pid || pid_of(packet) != pid) return;
  feed_packet(&live_decoder, packet);
}

void captions_read_live_tuner(int tuner, const volatile int *stopping) {
  int failed = 0;
  while (!*stopping && !failed) {
    const uint16_t pid = live_pid;
    if (pid) failed = read_live_pid(tuner, pid, stopping);
    else usleep(TAP_IDLE_US);
  }
}

void captions_set_wanted(int is_wanted) {
  wanted = is_wanted;
}

int captions_text_at(uint32_t pts, char *out, size_t size) {
  pthread_mutex_lock(&captions_lock);
  end_pending_cue(pts);
  const int found = file_lines.count
    ? subtitle_list_text_at(&file_lines, pts, out, size)
    : cue_store_text_at(&store, pts, out, size);
  lookups++;
  lookups_shown += found != 0;
  pthread_mutex_unlock(&captions_lock);
  return found;
}

void captions_log_stats(uint32_t video_pts) {
  static long next_log;
  const long now = monotonic_seconds();
  if (now < next_log) return;
  next_log = now + STATS_INTERVAL_SECONDS;
  pthread_mutex_lock(&captions_lock);
  const struct teletext_decoder *decoder = live_pid ? &live_decoder : &recording_decoder;
  const int active = live_pid || reader_running;
  if (!active) {
    pthread_mutex_unlock(&captions_lock);
    return;
  }
  say("CAPTIONS STATS SOURCE=%s PID=%u PES=%u PAGES=%u ROWS=%u CUES=%u STORED=%u LOOKUPS=%u "
    "SHOWN=%u WANTED=%d VIDEO_PTS=%u TEXT_PTS=%u", live_pid ? "live" : "recording", decoder->pid,
    decoder->pes_count, decoder->page_count, decoder->row_count, cues_added,
    store.count, lookups, lookups_shown, wanted, video_pts,
    decoder->last_pts_known ? decoder->last_pts : 0);
  lookups = 0;
  lookups_shown = 0;
  pthread_mutex_unlock(&captions_lock);
}

static void end_pending_cue(uint32_t pts) {
  if (!cue_end_pending || (int32_t)(pts - cue_end) < 0) return;
  cue_store_add(&store, cue_end, "");
  cue_end_pending = 0;
}

static void store_cue(void *context, uint32_t pts, const char *text) {
  (void)context;
  cues_added++;
  cue_store_add(&store, pts, text);
}

static void feed_packet(struct teletext_decoder *decoder, const unsigned char *packet) {
  if (pid_of(packet) != decoder->pid) return;
  pthread_mutex_lock(&captions_lock);
  teletext_take_packet(decoder, packet);
  pthread_mutex_unlock(&captions_lock);
}

static void *read_tap(void *argument) {
  (void)argument;
  captions_read_live_tuner(tap_tuner, &tap_stopping);
  return NULL;
}

static int read_live_pid(int tuner, uint16_t pid, const volatile int *stopping) {
  struct freetvboxd_tap *tap = freetvboxd_tap_open(tuner, &pid, 1);
  if (!tap) {
    say("CAPTIONS TAP_FAILED TUNER=%d", tuner);
    return 1;
  }
  struct reader framing = {0};
  int failed = 0;
  while (!*stopping && !failed && live_pid == pid) {
    const void *data = NULL;
    uint32_t size = 0;
    failed = freetvboxd_tap_read(tap, &data, &size);
    if (failed) continue;
    if (!size || !data) {
      usleep(TAP_IDLE_US);
      continue;
    }
    take_bytes(&framing, &live_decoder, data, size);
    freetvboxd_tap_consumed(tap, size);
  }
  freetvboxd_tap_close(tap);
  return failed;
}

static void *read_recording(void *argument) {
  (void)argument;
  struct reader reader = {0};
  reader.fd = large_file_open(reader_path);
  if (reader.fd < 0) {
    say("CAPTIONS OPEN_FAILED PATH=%s", reader_path);
    return NULL;
  }
  reader.size = large_file_size(reader.fd);
  while (!reader_stopping) {
    const uint32_t video = wanted ? player_video_pts() : 0;
    if (!video) {
      usleep(IDLE_US);
      continue;
    }
    if (needs_position(&reader, video)) {
      position(&reader, video);
      continue;
    }
    const int ahead = recording_decoder.last_pts_known &&
      (int32_t)(recording_decoder.last_pts - video) > AHEAD_TICKS;
    if (ahead) {
      usleep(IDLE_US);
      continue;
    }
    if (!read_chunk(&reader)) usleep(END_OF_FILE_US);
  }
  close(reader.fd);
  return NULL;
}

static int needs_position(const struct reader *reader, uint32_t video) {
  if (!reader->positioned) return 1;
  if (reader->first_known && (int32_t)(reader->first_pts - video) > BEHIND_SLACK_TICKS) return 1;
  return recording_decoder.last_pts_known &&
    (int32_t)(video - recording_decoder.last_pts) > CATCH_UP_TICKS;
}

static void position(struct reader *reader, uint32_t video) {
  struct probe probes[POSITION_TRIES];
  int count = 0;
  reader->size = large_file_size(reader->fd);
  uint64_t offset = first_guess(reader);
  for (int attempt = 0; attempt < POSITION_TRIES && !reader_stopping; attempt++) {
    if (probe_at(reader, offset, &probes[count])) break;
    const int32_t behind = (int32_t)(video - probes[count].pts);
    say("CAPTIONS POSITION TRY=%d OFFSET=%llu PTS=%u VIDEO=%u BEHIND_MS=%d", attempt,
      (unsigned long long)offset, probes[count].pts, video, behind / (CUE_CLOCK_HZ / 1000));
    count++;
    if (behind >= 0 && behind < CATCH_UP_TICKS) break;
    offset = corrected_offset(reader, probes, count, video);
  }
  reader->positioned = 1;
}

static uint64_t first_guess(const struct reader *reader) {
  struct player_view view;
  player_read(&view);
  if (!view.total_ms || !reader->size) return 0;
  const uint64_t at_ms = view.position_ms > LEAD_MS ? view.position_ms - LEAD_MS : 0;
  return reader->size * at_ms / view.total_ms;
}

static int probe_at(struct reader *reader, uint64_t offset, struct probe *found) {
  restart_at(reader, offset);
  uint64_t read_bytes = 0;
  while (!reader->first_known && read_bytes < PROBE_BYTES && !reader_stopping) {
    const size_t got = read_chunk(reader);
    if (!got) return 1;
    read_bytes += got;
  }
  if (!reader->first_known) return 1;
  found->offset = reader->offset;
  found->pts = reader->first_pts;
  return 0;
}

static uint64_t corrected_offset(const struct reader *reader, const struct probe *probes,
  int count, uint32_t video) {
  const struct probe *last = &probes[count - 1];
  double bytes_per_tick = (double)DEFAULT_BYTES_PER_SECOND / CUE_CLOCK_HZ;
  struct player_view view;
  player_read(&view);
  if (view.total_ms && reader->size) {
    bytes_per_tick = (double)reader->size / ((double)view.total_ms * (CUE_CLOCK_HZ / 1000));
  }
  if (count >= 2) {
    const struct probe *before = &probes[count - 2];
    const int32_t ticks = (int32_t)(last->pts - before->pts);
    const double bytes = (double)last->offset - (double)before->offset;
    if (ticks && bytes / ticks > 0) bytes_per_tick = bytes / ticks;
  }
  const int32_t wanted_ticks = (int32_t)(video - last->pts) - LEAD_TICKS;
  const double target = (double)last->offset + wanted_ticks * bytes_per_tick;
  if (target <= 0) return 0;
  return target >= (double)reader->size ? reader->size : (uint64_t)target;
}

static void restart_at(struct reader *reader, uint64_t offset) {
  const uint64_t aligned = offset - offset % TS_PACKET_SIZE;
  large_file_seek(reader->fd, aligned);
  reader->offset = aligned;
  reader->first_known = 0;
  reader->partial_used = 0;
  pthread_mutex_lock(&captions_lock);
  cue_store_clear(&store);
  teletext_init(&recording_decoder, recording_decoder.pid, recording_decoder.page, store_cue,
    NULL);
  pthread_mutex_unlock(&captions_lock);
}

static size_t read_chunk(struct reader *reader) {
  static unsigned char chunk[CHUNK_BYTES];
  const ssize_t got = read(reader->fd, chunk, sizeof chunk);
  if (got <= 0) return 0;
  reader->offset += (uint64_t)got;
  take_bytes(reader, &recording_decoder, chunk, (size_t)got);
  if (!reader->first_known && recording_decoder.last_pts_known) {
    reader->first_known = 1;
    reader->first_pts = recording_decoder.last_pts;
  }
  return (size_t)got;
}

static void take_bytes(struct reader *reader, struct teletext_decoder *decoder,
  const unsigned char *data, size_t size) {
  for (size_t i = 0; i < size; i++) {
    if (!reader->partial_used && data[i] != 0x47) continue;
    reader->partial[reader->partial_used++] = data[i];
    if (reader->partial_used < TS_PACKET_SIZE) continue;
    reader->partial_used = 0;
    feed_packet(decoder, reader->partial);
  }
}

static void stop_threads(void) {
  if (tap_running) {
    tap_stopping = 1;
    pthread_join(tap_thread, NULL);
    tap_running = 0;
  }
  if (reader_running) {
    reader_stopping = 1;
    pthread_join(reader_thread, NULL);
    reader_running = 0;
  }
}

static uint16_t pid_of(const unsigned char *packet) {
  return (uint16_t)(((packet[1] & 0x1f) << 8) | packet[2]);
}

static long monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long)now.tv_sec;
}

static void say(const char *format, ...) {
  va_list args;
  va_start(args, format);
  fputs("FREETVBOXD ", stdout);
  vfprintf(stdout, format, args);
  fputc('\n', stdout);
  va_end(args);
}

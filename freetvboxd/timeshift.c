#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "captions.h"
#include "freetvboxd.h"
#include "monotonic.h"
#include "timeshift.h"
#include "timeshift_rules.h"

#ifndef TIMESHIFT_BASE
#define TIMESHIFT_BASE "/tmp/sda1/freetvbox"
#endif

#ifndef TIMESHIFT_STATVFS
#define TIMESHIFT_STATVFS statvfs
#endif

#define TIMESHIFT_ROOT TIMESHIFT_BASE "/timeshift"
#define DISABLED_MARKER TIMESHIFT_BASE "/timeshift.disabled"
#define TEST_MARKER TIMESHIFT_BASE "/timeshift-test.enabled"
#define SEGMENT_SECONDS 600
#define SEGMENTS_PER_HOUR (3600 / SEGMENT_SECONDS)
#define TEST_SEGMENT_SECONDS 60
#define TEST_BUFFER_MINUTES 5
#define MAX_SEGMENTS 32
#define GIGABYTE (1024ULL * 1024ULL * 1024ULL)
#define FREE_FLOOR_BYTES (4ULL * GIGABYTE)
#define START_HEADROOM_BYTES (1ULL * GIGABYTE)
#define MAX_BUFFER_BYTES (12ULL * GIGABYTE)
#define SEGMENT_BYTE_LIMIT (1536L * 1024L * 1024L)
#define DISK_CHECK_MS 30000
#define SILENCE_LOG_MS 10000
#define IDLE_US 10000
#define TS_PACKET 188
#define OUT_PACKETS 512
#define MAX_PROGRAMS 32
#define MAX_OUTPUT_PIDS 32
#define MAX_PENDING_PIDS 48
#define MARK_MS 500
#define MAX_MARKS 1400
#define STREAM_CHUNK (TS_PACKET * 128)
#define STREAM_EDGE_WAIT_US 40000
#define STREAM_POLL_MS 1000
#define MAX_PICTURES 2048
#define KEPT_SINCE_DRIFT_SECONDS 2
#define PICTURE_CLOCK_HZ 45000
#define MAX_PICTURE_GAP (10 * PICTURE_CLOCK_HZ)

struct segment {
  unsigned number;
  int64_t started_ms;
  int64_t ended_ms;
  int64_t written_ms;
  unsigned long long bytes;
  int closed;
  unsigned marks;
  int64_t mark_ms[MAX_MARKS];
  unsigned long long mark_bytes[MAX_MARKS];
  unsigned pictures;
  uint32_t picture_pts[MAX_PICTURES];
  uint32_t picture_bytes[MAX_PICTURES];
  int64_t picture_ms[MAX_PICTURES];
};

struct stream_cursor {
  unsigned generation;
  unsigned number;
  unsigned long long offset;
  char directory[TIMESHIFT_PATH_TEXT];
  char path[TIMESHIFT_PATH_TEXT];
};

struct leftover {
  char directory[TIMESHIFT_PATH_TEXT];
  unsigned last_number;
  unsigned long long bytes;
};

struct writer {
  pthread_t thread;
  volatile int stopping;
  int running;
  int tuner;
  struct timeshift_pids pids;
  struct freetvboxd_tap *tap;
  char directory[TIMESHIFT_PATH_TEXT];
  int64_t segment_ms;
  int testing;
  int fd;
  int failed;
  unsigned next_number;
  int pat_seen;
  unsigned programs;
  uint16_t program_numbers[MAX_PROGRAMS];
  uint16_t pmt_pids[MAX_PROGRAMS];
  uint16_t transport_id;
  int matched;
  uint16_t program;
  uint16_t pmt_pid;
  unsigned output_count;
  uint16_t output_pids[MAX_OUTPUT_PIDS];
  unsigned pending_count;
  uint16_t pending_pids[MAX_PENDING_PIDS];
  unsigned char pmt_packet[TS_PACKET];
  int pmt_stored;
  unsigned char pat_counter;
  unsigned char partial[TS_PACKET];
  unsigned partial_size;
  unsigned char out[TS_PACKET * OUT_PACKETS];
  size_t out_used;
  unsigned long long unflushed_bytes;
};

static pthread_mutex_t timeshift_lock = PTHREAD_MUTEX_INITIALIZER;
static struct segment segments[MAX_SEGMENTS];
static int segment_count;
static int ready;
static unsigned generation;
static int64_t kept_since_oldest_ms = -1;
static int64_t kept_since;
static char session_directory[TIMESHIFT_PATH_TEXT];
static struct writer writer;
static unsigned long long held_bytes;
static struct timeshift_length length = {
  TIMESHIFT_DEFAULT_HOURS, TIMESHIFT_DEFAULT_HOURS, TIMESHIFT_NOT_SHORTENED,
};
static int disk_full;
static int64_t space_checked_ms;

static void *write_buffer(void *argument);
static void keep_buffer(struct writer *w);
static int open_tap(struct writer *w);
static void pump(struct writer *w);
static void stop_offering(void);
static void take_bytes(struct writer *w, const unsigned char *data, uint32_t size);
static void take_packet(struct writer *w, const unsigned char *packet);
static void note_picture(struct writer *w, const unsigned char *packet);
static int starts_random_access(const struct writer *w, const unsigned char *packet);
static int random_access_code(enum timeshift_codec codec, const unsigned char *code);
static int read_pes_pts(const unsigned char *packet, uint32_t *pts);
static unsigned payload_at(const unsigned char *packet);
static void read_pat(struct writer *w, const unsigned char *packet);
static void read_pmt(struct writer *w, const unsigned char *packet, uint16_t pid);
static void start_next_segment(struct writer *w);
static int segment_full(const struct writer *w, const struct segment *segment);
static void finish_segment(struct writer *w);
static void evict_old_segments(struct writer *w);
static unsigned kept_segments(const struct writer *w);
static int evict_oldest(struct writer *w);
static int keep_floor(struct writer *w);
static void let_go(unsigned long long bytes);
static void note_disk_full(unsigned long long free_now);
static void emit_pat(struct writer *w);
static void emit(struct writer *w, const unsigned char *packet);
static void flush_output(struct writer *w);
static void fill_spot(int index, int64_t offset_ms, struct timeshift_spot *spot);
static void add_mark(struct segment *segment, int64_t now);
static unsigned long long bytes_at(const struct segment *segment, int64_t offset_ms);
static int place_cursor(int64_t from_ms, struct stream_cursor *cursor);
static int place_picture_cursor(unsigned segment, unsigned long long offset,
  struct stream_cursor *cursor);
static void send_from(int client, struct stream_cursor *cursor);
static int send_segment(int client, struct stream_cursor *cursor);
static int read_edge(const struct stream_cursor *cursor, unsigned long long *bytes, int *closed,
  unsigned *next);
static unsigned number_after(unsigned number);
static int send_paced(int client, const unsigned char *data, size_t size, unsigned session);
static int session_changed(unsigned session);
static int index_of(unsigned number);
static int64_t available_ms(const struct segment *segment);
static void segment_path(const char *directory, unsigned number, char *out, size_t size);
static int pmt_index(const struct writer *w, uint16_t pid);
static int is_output_pid(const struct writer *w, uint16_t pid);
static void want_output(struct writer *w, uint16_t pid);
static void want_tap(struct writer *w, uint16_t pid);
static const unsigned char *section_of(const unsigned char *packet);
static unsigned section_end(const unsigned char *section, const unsigned char *packet);
static uint32_t mpeg_crc32(const unsigned char *data, size_t size);
static int room_to_start(unsigned long long free_now);
static unsigned long long free_bytes(void);
static void *remove_later(void *argument);
static void remove_directory(const struct leftover *leftover);
static int marker_exists(const char *path);
static void say(const char *format, ...)
  __attribute__((format(printf, 1, 2)));

void timeshift_clear_leftovers(void) {
  say("TIMESHIFT CLEARED ROOT=%s RC=%d", TIMESHIFT_ROOT, system("rm -rf " TIMESHIFT_ROOT "/*"));
}

int timeshift_begin(int tuner, const struct timeshift_pids *pids) {
  timeshift_end();
  if (marker_exists(DISABLED_MARKER)) {
    say("TIMESHIFT DISABLED_BY_MARKER");
    return 1;
  }
  memset(&writer, 0, sizeof writer);
  writer.tuner = tuner;
  writer.pids = *pids;
  writer.fd = -1;
  writer.testing = marker_exists(TEST_MARKER);
  writer.segment_ms = (writer.testing ? TEST_SEGMENT_SECONDS : SEGMENT_SECONDS) * 1000L;
  snprintf(writer.directory, sizeof writer.directory, "%s/%lld", TIMESHIFT_ROOT,
    (long long)monotonic_ms());
  pthread_mutex_lock(&timeshift_lock);
  segment_count = 0;
  ready = 0;
  disk_full = 0;
  generation++;
  snprintf(session_directory, sizeof session_directory, "%s", writer.directory);
  pthread_mutex_unlock(&timeshift_lock);
  if (pthread_create(&writer.thread, NULL, write_buffer, &writer)) return 1;
  writer.running = 1;
  space_checked_ms = monotonic_ms();
  say("TIMESHIFT BEGIN TUNER=%d VIDEO=%u AUDIO=%u PCR=%u SEGMENT_S=%lld KEEP=%u DIR=%s",
    tuner, pids->video, pids->audio, pids->pcr, (long long)writer.segment_ms / 1000,
    kept_segments(&writer), writer.directory);
  return 0;
}

void timeshift_end(void) {
  if (!writer.running) return;
  writer.stopping = 1;
  pthread_join(writer.thread, NULL);
  writer.running = 0;
  pthread_mutex_lock(&timeshift_lock);
  unsigned long long left_bytes = 0;
  for (int i = 0; i < segment_count; i++) left_bytes += segments[i].bytes;
  segment_count = 0;
  ready = 0;
  generation++;
  session_directory[0] = 0;
  pthread_mutex_unlock(&timeshift_lock);
  say("TIMESHIFT END DIR=%s", writer.directory);
  struct leftover *leftover = malloc(sizeof *leftover);
  if (!leftover) {
    let_go(left_bytes);
    return;
  }
  snprintf(leftover->directory, sizeof leftover->directory, "%s", writer.directory);
  leftover->last_number = writer.next_number;
  leftover->bytes = left_bytes;
  pthread_t cleaner;
  if (!pthread_create(&cleaner, NULL, remove_later, leftover)) {
    pthread_detach(cleaner);
    return;
  }
  remove_later(leftover);
}

int timeshift_restart_with_space(void) {
  if (!writer.running || !timeshift_disk_full()) return 0;
  const int64_t now = monotonic_ms();
  if (now - space_checked_ms < DISK_CHECK_MS) return 0;
  space_checked_ms = now;
  const unsigned long long free_now = free_bytes();
  if (!room_to_start(free_now)) return 0;
  say("TIMESHIFT DISK_SPACE_BACK FREE_MB=%llu", free_now / (1024 * 1024));
  const struct timeshift_pids pids = writer.pids;
  return !timeshift_begin(writer.tuner, &pids);
}

void timeshift_set_limits(int hours, int64_t bytes_per_hour, int64_t wanted_free) {
  const int chosen = timeshift_hours_choice(hours);
  const unsigned long long free_now = free_bytes();
  pthread_mutex_lock(&timeshift_lock);
  const struct timeshift_space space = {(int64_t)free_now, (int64_t)held_bytes, bytes_per_hour,
    wanted_free};
  const int before = length.hours;
  timeshift_length_decide(&length, chosen, &space);
  const int now = length.hours;
  pthread_mutex_unlock(&timeshift_lock);
  if (now == before) return;
  say("TIMESHIFT HOURS=%d CHOSEN=%d FREE_MB=%llu", now, chosen, free_now / (1024 * 1024));
}

int timeshift_hours_now(void) {
  pthread_mutex_lock(&timeshift_lock);
  const int hours = length.hours;
  pthread_mutex_unlock(&timeshift_lock);
  return hours;
}

int timeshift_disk_full(void) {
  pthread_mutex_lock(&timeshift_lock);
  const int full = disk_full;
  pthread_mutex_unlock(&timeshift_lock);
  return full;
}

int64_t timeshift_held_bytes(void) {
  pthread_mutex_lock(&timeshift_lock);
  const int64_t bytes = (int64_t)held_bytes;
  pthread_mutex_unlock(&timeshift_lock);
  return bytes;
}

int timeshift_ready(void) {
  pthread_mutex_lock(&timeshift_lock);
  const int answer = ready;
  pthread_mutex_unlock(&timeshift_lock);
  return answer;
}

int64_t timeshift_oldest_ms(void) {
  pthread_mutex_lock(&timeshift_lock);
  const int64_t oldest = segment_count ? segments[0].started_ms : -1;
  pthread_mutex_unlock(&timeshift_lock);
  return oldest;
}

int64_t timeshift_kept_since(int64_t wall_seconds) {
  const int64_t oldest_ms = timeshift_ready() ? timeshift_oldest_ms() : -1;
  if (oldest_ms < 0) return 0;
  const int64_t fresh = wall_seconds - (monotonic_ms() - oldest_ms) / 1000;
  const int64_t drift = fresh > kept_since ? fresh - kept_since : kept_since - fresh;
  if (oldest_ms != kept_since_oldest_ms || drift > KEPT_SINCE_DRIFT_SECONDS) kept_since = fresh;
  kept_since_oldest_ms = oldest_ms;
  return kept_since;
}

int timeshift_stream(int client, int64_t from_ms) {
  struct stream_cursor cursor;
  if (place_cursor(from_ms, &cursor)) return 1;
  say("TIMESHIFT STREAM_START FROM_MS=%lld SEGMENT=%u OFFSET=%llu", (long long)from_ms,
    cursor.number, cursor.offset);
  send_from(client, &cursor);
  return 0;
}

int timeshift_stream_picture(int client, unsigned segment, unsigned long long offset) {
  struct stream_cursor cursor;
  if (place_picture_cursor(segment, offset, &cursor)) return 1;
  say("TIMESHIFT STREAM_START SEGMENT=%u OFFSET=%llu", cursor.number, cursor.offset);
  send_from(client, &cursor);
  return 0;
}

int timeshift_find_picture(uint32_t pts, struct timeshift_picture *picture) {
  int found = 0;
  int32_t best_gap = 0;
  pthread_mutex_lock(&timeshift_lock);
  for (int i = 0; i < segment_count; i++) {
    const struct segment *segment = &segments[i];
    for (unsigned j = 0; j < segment->pictures; j++) {
      const int32_t gap = (int32_t)(pts - segment->picture_pts[j]);
      if (gap < 0 || gap > MAX_PICTURE_GAP || (found && gap >= best_gap)) continue;
      found = 1;
      best_gap = gap;
      picture->segment = segment->number;
      picture->offset = segment->picture_bytes[j];
      picture->pts = segment->picture_pts[j];
      picture->at_ms = segment->picture_ms[j];
    }
  }
  pthread_mutex_unlock(&timeshift_lock);
  return !found;
}

int64_t timeshift_now_ms(void) {
  return monotonic_ms();
}

int timeshift_find(int64_t at_ms, struct timeshift_spot *spot) {
  pthread_mutex_lock(&timeshift_lock);
  if (!segment_count) {
    pthread_mutex_unlock(&timeshift_lock);
    return 1;
  }
  const struct segment *newest = &segments[segment_count - 1];
  const int64_t oldest_ms = segments[0].started_ms;
  const int64_t live_ms = newest->started_ms + available_ms(newest);
  const int64_t wanted = at_ms < oldest_ms ? oldest_ms : at_ms > live_ms ? live_ms : at_ms;
  int index = 0;
  while (index + 1 < segment_count && segments[index + 1].started_ms <= wanted) index++;
  fill_spot(index, wanted - segments[index].started_ms, spot);
  pthread_mutex_unlock(&timeshift_lock);
  return 0;
}

int timeshift_refresh(unsigned segment, struct timeshift_spot *spot) {
  pthread_mutex_lock(&timeshift_lock);
  const int index = index_of(segment);
  if (index >= 0) fill_spot(index, spot->offset_ms, spot);
  pthread_mutex_unlock(&timeshift_lock);
  return index < 0;
}

int timeshift_neighbour(unsigned segment, int direction, struct timeshift_spot *spot) {
  pthread_mutex_lock(&timeshift_lock);
  const int index = index_of(segment);
  const int next = index < 0 ? -1 : index + (direction > 0 ? 1 : -1);
  const int found = next >= 0 && next < segment_count;
  if (found) fill_spot(next, direction > 0 ? 0 : available_ms(&segments[next]), spot);
  pthread_mutex_unlock(&timeshift_lock);
  return !found;
}

static void *write_buffer(void *argument) {
  struct writer *w = argument;
  keep_buffer(w);
  if (w->stopping) return NULL;
  say("TIMESHIFT CAPTIONS_ONLY TUNER=%d", w->tuner);
  captions_read_live_tuner(w->tuner, &w->stopping);
  return NULL;
}

static void keep_buffer(struct writer *w) {
  const unsigned long long free_now = free_bytes();
  if (!room_to_start(free_now)) {
    note_disk_full(free_now);
    return;
  }
  mkdir(TIMESHIFT_ROOT, 0755);
  if (mkdir(w->directory, 0755)) {
    say("TIMESHIFT MKDIR_FAILED DIR=%s", w->directory);
    return;
  }
  if (open_tap(w)) return;
  pump(w);
  if (!w->stopping) stop_offering();
  finish_segment(w);
  freetvboxd_tap_close(w->tap);
  w->tap = NULL;
}

static int open_tap(struct writer *w) {
  uint16_t first[4];
  unsigned count = 0;
  first[count++] = 0;
  first[count++] = w->pids.video;
  if (w->pids.audio) first[count++] = w->pids.audio;
  if (w->pids.pcr && w->pids.pcr != w->pids.video) first[count++] = w->pids.pcr;
  w->tap = freetvboxd_tap_open(w->tuner, first, count);
  if (!w->tap) say("TIMESHIFT TAP_FAILED TUNER=%d", w->tuner);
  return !w->tap;
}

static void pump(struct writer *w) {
  int64_t last_data = monotonic_ms();
  int64_t last_disk_check = last_data;
  int silence_logged = 0;
  while (!w->stopping && !w->failed) {
    const void *data = NULL;
    uint32_t size = 0;
    if (freetvboxd_tap_read(w->tap, &data, &size)) {
      say("TIMESHIFT READ_FAILED");
      return;
    }
    const int64_t now = monotonic_ms();
    if (!size || !data) {
      if (!silence_logged && now - last_data > SILENCE_LOG_MS) {
        say("TIMESHIFT NO_DATA MS=%lld", (long long)(now - last_data));
        silence_logged = 1;
      }
      usleep(IDLE_US);
      continue;
    }
    last_data = now;
    silence_logged = 0;
    take_bytes(w, data, size);
    freetvboxd_tap_consumed(w->tap, size);
    flush_output(w);
    if (w->pending_count && freetvboxd_tap_add_pids(w->tap, w->pending_pids, w->pending_count)) {
      say("TIMESHIFT ADD_PIDS_FAILED");
      return;
    }
    w->pending_count = 0;
    if (now - last_disk_check < DISK_CHECK_MS) continue;
    last_disk_check = now;
    evict_old_segments(w);
    if (keep_floor(w)) return;
  }
}

static void stop_offering(void) {
  pthread_mutex_lock(&timeshift_lock);
  ready = 0;
  pthread_mutex_unlock(&timeshift_lock);
  say("TIMESHIFT WRITER_STOPPED READY=0");
}

static void take_bytes(struct writer *w, const unsigned char *data, uint32_t size) {
  for (uint32_t i = 0; i < size; i++) {
    if (!w->partial_size && data[i] != 0x47) continue;
    w->partial[w->partial_size++] = data[i];
    if (w->partial_size < TS_PACKET) continue;
    w->partial_size = 0;
    take_packet(w, w->partial);
  }
}

static void take_packet(struct writer *w, const unsigned char *packet) {
  const uint16_t pid = ((packet[1] & 0x1f) << 8) | packet[2];
  if (pid == 0) {
    read_pat(w, packet);
    if (!w->matched) return;
    const int fresh = w->fd < 0 || segment_full(w, &segments[segment_count - 1]);
    if (fresh) start_next_segment(w);
    emit_pat(w);
    if (fresh && w->pmt_stored) emit(w, w->pmt_packet);
    return;
  }
  if (pmt_index(w, pid) >= 0) {
    read_pmt(w, packet, pid);
    if (!w->matched || pid != w->pmt_pid) return;
    if (packet[1] & 0x40) {
      memcpy(w->pmt_packet, packet, TS_PACKET);
      w->pmt_stored = 1;
    }
    if (w->fd >= 0) emit(w, packet);
    return;
  }
  if (!is_output_pid(w, pid)) return;
  captions_take_live_packet(packet);
  if (w->fd < 0) return;
  if (pid == w->pids.video) note_picture(w, packet);
  emit(w, packet);
}

static void note_picture(struct writer *w, const unsigned char *packet) {
  uint32_t pts = 0;
  if (!(packet[1] & 0x40) || read_pes_pts(packet, &pts) || !starts_random_access(w, packet)) return;
  pthread_mutex_lock(&timeshift_lock);
  struct segment *segment = &segments[segment_count - 1];
  if (segment->pictures < MAX_PICTURES) {
    const unsigned index = segment->pictures++;
    segment->picture_pts[index] = pts;
    segment->picture_bytes[index] = (uint32_t)(segment->bytes + w->out_used);
    segment->picture_ms[index] = monotonic_ms();
  }
  pthread_mutex_unlock(&timeshift_lock);
}

static int starts_random_access(const struct writer *w, const unsigned char *packet) {
  if ((packet[3] & 0x20) && packet[4] && (packet[5] & 0x40)) return 1;
  const unsigned at = payload_at(packet);
  const unsigned elementary = at + 9 + packet[at + 8];
  for (unsigned i = elementary; i + 6 <= TS_PACKET; i++) {
    if (packet[i] || packet[i + 1] || packet[i + 2] != 1) continue;
    const int verdict = random_access_code(w->pids.codec, packet + i + 3);
    if (verdict >= 0) return verdict;
  }
  return 0;
}

static int random_access_code(enum timeshift_codec codec, const unsigned char *code) {
  if (codec == TIMESHIFT_H264) {
    const unsigned type = code[0] & 0x1f;
    if (type == 5 || type == 7) return 1;
    return type == 1 ? 0 : -1;
  }
  if (codec == TIMESHIFT_HEVC) {
    const unsigned type = (code[0] >> 1) & 0x3f;
    if ((type >= 16 && type <= 21) || (type >= 32 && type <= 34)) return 1;
    return type < 16 ? 0 : -1;
  }
  if (code[0] == 0xb3 || code[0] == 0xb8) return 1;
  if (code[0] == 0x00) return ((code[2] >> 3) & 7) == 1;
  return -1;
}

static int read_pes_pts(const unsigned char *packet, uint32_t *pts) {
  const unsigned at = payload_at(packet);
  if (!at || at + 14 > TS_PACKET) return 1;
  const unsigned char *pes = packet + at;
  if (pes[0] || pes[1] || pes[2] != 1 || !(pes[7] & 0x80)) return 1;
  const unsigned char *field = pes + 9;
  const uint64_t full = ((uint64_t)(field[0] & 0x0e) << 29) | ((uint64_t)field[1] << 22) |
    ((uint64_t)(field[2] & 0xfe) << 14) | ((uint64_t)field[3] << 7) | (field[4] >> 1);
  *pts = (uint32_t)(full >> 1);
  return 0;
}

static unsigned payload_at(const unsigned char *packet) {
  if (!(packet[3] & 0x10)) return 0;
  const unsigned at = (packet[3] & 0x20) ? 5u + packet[4] : 4u;
  return at < TS_PACKET ? at : 0;
}

static void read_pat(struct writer *w, const unsigned char *packet) {
  const unsigned char *section = section_of(packet);
  if (!section || section[0] != 0x00 || w->pat_seen) return;
  w->transport_id = (uint16_t)((section[3] << 8) | section[4]);
  const unsigned end = section_end(section, packet);
  for (unsigned at = 8; at + 4 <= end && w->programs < MAX_PROGRAMS; at += 4) {
    const uint16_t program = (uint16_t)((section[at] << 8) | section[at + 1]);
    const uint16_t pid = (uint16_t)(((section[at + 2] & 0x1f) << 8) | section[at + 3]);
    if (!program) continue;
    w->program_numbers[w->programs] = program;
    w->pmt_pids[w->programs++] = pid;
    want_tap(w, pid);
  }
  w->pat_seen = 1;
  say("TIMESHIFT PAT TSID=%u PROGRAMS=%u", w->transport_id, w->programs);
}

static void read_pmt(struct writer *w, const unsigned char *packet, uint16_t pid) {
  if (w->matched) return;
  const unsigned char *section = section_of(packet);
  if (!section || section[0] != 0x02) return;
  const unsigned end = section_end(section, packet);
  if (end < 12) return;
  const uint16_t pcr = (uint16_t)(((section[8] & 0x1f) << 8) | section[9]);
  unsigned at = 12 + (((section[10] & 0x0f) << 8) | section[11]);
  uint16_t streams[MAX_OUTPUT_PIDS];
  unsigned count = 0;
  int ours = 0;
  while (at + 5 <= end && count < MAX_OUTPUT_PIDS) {
    const uint16_t stream = (uint16_t)(((section[at + 1] & 0x1f) << 8) | section[at + 2]);
    if (stream == w->pids.video) ours = 1;
    streams[count++] = stream;
    at += 5 + (((section[at + 3] & 0x0f) << 8) | section[at + 4]);
  }
  if (!ours) return;
  w->matched = 1;
  w->pmt_pid = pid;
  w->program = (uint16_t)((section[3] << 8) | section[4]);
  want_output(w, pcr);
  want_tap(w, pcr);
  for (unsigned i = 0; i < count; i++) {
    want_output(w, streams[i]);
    want_tap(w, streams[i]);
  }
  say("TIMESHIFT PMT PROGRAM=%u PMT_PID=%u PCR=%u STREAMS=%u", w->program, pid, pcr, count);
}

static void start_next_segment(struct writer *w) {
  finish_segment(w);
  evict_old_segments(w);
  if (keep_floor(w)) {
    w->failed = 1;
    return;
  }
  const unsigned number = ++w->next_number;
  char path[TIMESHIFT_PATH_TEXT];
  segment_path(w->directory, number, path, sizeof path);
  w->fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (w->fd < 0) {
    say("TIMESHIFT OPEN_FAILED PATH=%s", path);
    w->failed = 1;
    return;
  }
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&timeshift_lock);
  struct segment *segment = &segments[segment_count++];
  memset(segment, 0, sizeof *segment);
  segment->number = number;
  segment->started_ms = now;
  segment->written_ms = now;
  add_mark(segment, now);
  pthread_mutex_unlock(&timeshift_lock);
  say("TIMESHIFT SEGMENT_OPEN NUMBER=%u FREE_MB=%llu", number, free_bytes() / (1024 * 1024));
}

static int segment_full(const struct writer *w, const struct segment *segment) {
  return monotonic_ms() - segment->started_ms >= w->segment_ms ||
    segment->bytes + sizeof w->out >= SEGMENT_BYTE_LIMIT;
}

static void finish_segment(struct writer *w) {
  if (w->fd < 0) return;
  flush_output(w);
  pthread_mutex_lock(&timeshift_lock);
  struct segment *segment = &segments[segment_count - 1];
  segment->closed = 1;
  segment->ended_ms = segment->written_ms;
  const unsigned long long bytes = segment->bytes;
  const unsigned number = segment->number;
  const int64_t length_ms = segment->ended_ms - segment->started_ms;
  const unsigned pictures = segment->pictures;
  pthread_mutex_unlock(&timeshift_lock);
  close(w->fd);
  w->fd = -1;
  say("TIMESHIFT SEGMENT_CLOSED NUMBER=%u BYTES=%llu MS=%lld PICTURES=%u", number, bytes,
    (long long)length_ms, pictures);
}

static void evict_old_segments(struct writer *w) {
  const unsigned kept = kept_segments(w);
  for (;;) {
    pthread_mutex_lock(&timeshift_lock);
    unsigned long long total = 0;
    unsigned closed = 0;
    for (int i = 0; i < segment_count; i++) {
      total += segments[i].bytes;
      closed += (unsigned)segments[i].closed;
    }
    const int evict = closed > kept || total > MAX_BUFFER_BYTES || segment_count >= MAX_SEGMENTS;
    pthread_mutex_unlock(&timeshift_lock);
    if (!evict || evict_oldest(w)) return;
  }
}

static unsigned kept_segments(const struct writer *w) {
  if (w->testing) return TEST_BUFFER_MINUTES * 60 / TEST_SEGMENT_SECONDS;
  return (unsigned)timeshift_hours_now() * SEGMENTS_PER_HOUR;
}

static int evict_oldest(struct writer *w) {
  pthread_mutex_lock(&timeshift_lock);
  const int found = segment_count && segments[0].closed;
  const unsigned number = segments[0].number;
  const unsigned long long bytes = segments[0].bytes;
  if (found) {
    memmove(segments, segments + 1, sizeof segments[0] * (size_t)(segment_count - 1));
    segment_count--;
  }
  pthread_mutex_unlock(&timeshift_lock);
  if (!found) return 1;
  char path[TIMESHIFT_PATH_TEXT];
  segment_path(w->directory, number, path, sizeof path);
  say("TIMESHIFT SEGMENT_EVICTED NUMBER=%u RC=%d", number, unlink(path));
  let_go(bytes);
  return 0;
}

static int keep_floor(struct writer *w) {
  unsigned long long free_now = free_bytes();
  while (free_now < FREE_FLOOR_BYTES) {
    if (evict_oldest(w)) {
      note_disk_full(free_now);
      return 1;
    }
    free_now = free_bytes();
  }
  return 0;
}

static void let_go(unsigned long long bytes) {
  pthread_mutex_lock(&timeshift_lock);
  held_bytes -= bytes < held_bytes ? bytes : held_bytes;
  pthread_mutex_unlock(&timeshift_lock);
}

static void note_disk_full(unsigned long long free_now) {
  pthread_mutex_lock(&timeshift_lock);
  disk_full = 1;
  pthread_mutex_unlock(&timeshift_lock);
  say("TIMESHIFT DISK_LOW FREE_MB=%llu STOPPING", free_now / (1024 * 1024));
}

static void emit_pat(struct writer *w) {
  unsigned char packet[TS_PACKET];
  memset(packet, 0xff, sizeof packet);
  packet[0] = 0x47;
  packet[1] = 0x40;
  packet[2] = 0x00;
  packet[3] = (unsigned char)(0x10 | (w->pat_counter++ & 0x0f));
  packet[4] = 0x00;
  unsigned char *section = packet + 5;
  const unsigned char header[12] = {
    0x00, 0xb0, 13, (unsigned char)(w->transport_id >> 8), (unsigned char)w->transport_id, 0xc1,
    0x00, 0x00, (unsigned char)(w->program >> 8), (unsigned char)w->program,
    (unsigned char)(0xe0 | (w->pmt_pid >> 8)), (unsigned char)w->pmt_pid,
  };
  memcpy(section, header, sizeof header);
  const uint32_t crc = mpeg_crc32(section, sizeof header);
  for (int i = 0; i < 4; i++) section[sizeof header + i] = (unsigned char)(crc >> (24 - 8 * i));
  emit(w, packet);
}

static void emit(struct writer *w, const unsigned char *packet) {
  if (w->fd < 0) return;
  if (w->out_used + TS_PACKET > sizeof w->out) flush_output(w);
  memcpy(w->out + w->out_used, packet, TS_PACKET);
  w->out_used += TS_PACKET;
}

static void flush_output(struct writer *w) {
  if (w->fd < 0 || !w->out_used) return;
  size_t done = 0;
  while (done < w->out_used) {
    const ssize_t wrote = write(w->fd, w->out + done, w->out_used - done);
    if (wrote <= 0) {
      say("TIMESHIFT WRITE_FAILED");
      w->failed = 1;
      break;
    }
    done += (size_t)wrote;
  }
  const int64_t now = monotonic_ms();
  pthread_mutex_lock(&timeshift_lock);
  struct segment *segment = &segments[segment_count - 1];
  segment->bytes += done;
  held_bytes += done;
  segment->written_ms = now;
  if (now - segment->mark_ms[segment->marks - 1] >= MARK_MS) add_mark(segment, now);
  ready = 1;
  pthread_mutex_unlock(&timeshift_lock);
  w->out_used = 0;
}

static void fill_spot(int index, int64_t offset_ms, struct timeshift_spot *spot) {
  const struct segment *segment = &segments[index];
  spot->segment = segment->number;
  segment_path(session_directory, segment->number, spot->path, sizeof spot->path);
  spot->started_ms = segment->started_ms;
  spot->available_ms = available_ms(segment);
  spot->closed = segment->closed;
  spot->newest = index == segment_count - 1;
  spot->offset_ms = offset_ms < 0 ? 0 : offset_ms > spot->available_ms ? spot->available_ms
    : offset_ms;
}

static void add_mark(struct segment *segment, int64_t now) {
  if (segment->marks == MAX_MARKS) return;
  segment->mark_ms[segment->marks] = now;
  segment->mark_bytes[segment->marks] = segment->bytes;
  segment->marks++;
}

static unsigned long long bytes_at(const struct segment *segment, int64_t offset_ms) {
  const int64_t at = segment->started_ms + offset_ms;
  unsigned long long bytes = 0;
  for (unsigned i = 0; i < segment->marks && segment->mark_ms[i] <= at; i++) {
    bytes = segment->mark_bytes[i];
  }
  return bytes - bytes % TS_PACKET;
}

static int place_cursor(int64_t from_ms, struct stream_cursor *cursor) {
  struct timeshift_spot spot;
  if (timeshift_find(from_ms, &spot)) return 1;
  pthread_mutex_lock(&timeshift_lock);
  const int index = index_of(spot.segment);
  if (index >= 0) {
    cursor->generation = generation;
    cursor->number = spot.segment;
    cursor->offset = bytes_at(&segments[index], spot.offset_ms);
    snprintf(cursor->directory, sizeof cursor->directory, "%s", session_directory);
  }
  pthread_mutex_unlock(&timeshift_lock);
  if (index < 0) return 1;
  segment_path(cursor->directory, cursor->number, cursor->path, sizeof cursor->path);
  return 0;
}

static int place_picture_cursor(unsigned segment, unsigned long long offset,
  struct stream_cursor *cursor) {
  pthread_mutex_lock(&timeshift_lock);
  const int index = index_of(segment);
  if (index >= 0) {
    cursor->generation = generation;
    cursor->number = segment;
    cursor->offset = offset - offset % TS_PACKET;
    snprintf(cursor->directory, sizeof cursor->directory, "%s", session_directory);
  }
  pthread_mutex_unlock(&timeshift_lock);
  if (index < 0) return 1;
  segment_path(cursor->directory, cursor->number, cursor->path, sizeof cursor->path);
  return 0;
}

static void send_from(int client, struct stream_cursor *cursor) {
  while (!send_segment(client, cursor)) {
    cursor->offset = 0;
    segment_path(cursor->directory, cursor->number, cursor->path, sizeof cursor->path);
  }
  say("TIMESHIFT STREAM_END SEGMENT=%u OFFSET=%llu", cursor->number, cursor->offset);
}

static int send_segment(int client, struct stream_cursor *cursor) {
  const int fd = open(cursor->path, O_RDONLY);
  if (fd < 0) return 1;
  unsigned char chunk[STREAM_CHUNK];
  int finished = 0;
  int failed = 0;
  while (!finished && !failed) {
    unsigned long long bytes = 0;
    int closed = 0;
    unsigned next = 0;
    if (read_edge(cursor, &bytes, &closed, &next)) {
      failed = 1;
      continue;
    }
    const unsigned long long left = cursor->offset < bytes ? bytes - cursor->offset : 0;
    const size_t wanted = left < sizeof chunk ? (size_t)left : sizeof chunk;
    const ssize_t got = wanted ? pread(fd, chunk, wanted, (off_t)cursor->offset) : 0;
    if (got < 0) {
      failed = 1;
      continue;
    }
    if (got > 0) {
      failed = send_paced(client, chunk, (size_t)got, cursor->generation);
      if (!failed) cursor->offset += (unsigned long long)got;
      continue;
    }
    if (closed && next) {
      cursor->number = next;
      finished = 1;
      continue;
    }
    if (closed && !timeshift_ready()) {
      failed = 1;
      continue;
    }
    usleep(STREAM_EDGE_WAIT_US);
  }
  close(fd);
  return failed;
}

static int read_edge(const struct stream_cursor *cursor, unsigned long long *bytes, int *closed,
  unsigned *next) {
  pthread_mutex_lock(&timeshift_lock);
  const int current = cursor->generation == generation;
  const int index = index_of(cursor->number);
  *bytes = index >= 0 ? segments[index].bytes : ULLONG_MAX;
  *closed = index < 0 || segments[index].closed;
  *next = number_after(cursor->number);
  pthread_mutex_unlock(&timeshift_lock);
  return !current;
}

static unsigned number_after(unsigned number) {
  for (int i = 0; i < segment_count; i++) {
    if (segments[i].number > number) return segments[i].number;
  }
  return 0;
}

static int send_paced(int client, const unsigned char *data, size_t size, unsigned session) {
  while (size) {
    struct pollfd want = {client, POLLOUT, 0};
    const int waiting = poll(&want, 1, STREAM_POLL_MS);
    if (waiting < 0 && errno != EINTR) return 1;
    if (waiting <= 0) {
      if (session_changed(session)) return 1;
      continue;
    }
    if (want.revents & (POLLERR | POLLHUP)) return 1;
    const ssize_t sent = send(client, data, size, MSG_NOSIGNAL | MSG_DONTWAIT);
    if (sent < 0 && (errno == EAGAIN || errno == EINTR)) continue;
    if (sent <= 0) return 1;
    data += sent;
    size -= (size_t)sent;
  }
  return 0;
}

static int session_changed(unsigned session) {
  pthread_mutex_lock(&timeshift_lock);
  const int changed = session != generation;
  pthread_mutex_unlock(&timeshift_lock);
  return changed;
}

static int index_of(unsigned number) {
  for (int i = 0; i < segment_count; i++) if (segments[i].number == number) return i;
  return -1;
}

static int64_t available_ms(const struct segment *segment) {
  return (segment->closed ? segment->ended_ms : segment->written_ms) - segment->started_ms;
}

static void segment_path(const char *directory, unsigned number, char *out, size_t size) {
  snprintf(out, size, "%s/%05u.ts", directory, number);
}

static int pmt_index(const struct writer *w, uint16_t pid) {
  for (unsigned i = 0; i < w->programs; i++) if (w->pmt_pids[i] == pid) return (int)i;
  return -1;
}

static int is_output_pid(const struct writer *w, uint16_t pid) {
  for (unsigned i = 0; i < w->output_count; i++) if (w->output_pids[i] == pid) return 1;
  return 0;
}

static void want_output(struct writer *w, uint16_t pid) {
  if (pid == 0x1fff || is_output_pid(w, pid) || w->output_count == MAX_OUTPUT_PIDS) return;
  w->output_pids[w->output_count++] = pid;
}

static void want_tap(struct writer *w, uint16_t pid) {
  if (pid == 0x1fff || w->pending_count == MAX_PENDING_PIDS) return;
  w->pending_pids[w->pending_count++] = pid;
}

static const unsigned char *section_of(const unsigned char *packet) {
  if (!(packet[1] & 0x40)) return NULL;
  const unsigned adaptation = (packet[3] & 0x20) ? 1u + packet[4] : 0u;
  const unsigned pointer_at = 4 + adaptation;
  if (pointer_at >= TS_PACKET) return NULL;
  const unsigned section_at = pointer_at + 1 + packet[pointer_at];
  return section_at + 3 < TS_PACKET ? packet + section_at : NULL;
}

static unsigned section_end(const unsigned char *section, const unsigned char *packet) {
  const unsigned length = 3 + (((section[1] & 0x0f) << 8) | section[2]);
  const unsigned room = (unsigned)(packet + TS_PACKET - section);
  return (length < room ? length : room) - 4;
}

static uint32_t mpeg_crc32(const unsigned char *data, size_t size) {
  uint32_t crc = 0xffffffffU;
  for (size_t i = 0; i < size; i++) {
    crc ^= (uint32_t)data[i] << 24;
    for (int bit = 0; bit < 8; bit++) crc = crc & 0x80000000U ? (crc << 1) ^ 0x04c11db7U : crc << 1;
  }
  return crc;
}

static int room_to_start(unsigned long long free_now) {
  return free_now >= FREE_FLOOR_BYTES + START_HEADROOM_BYTES;
}

static unsigned long long free_bytes(void) {
  struct statvfs disk;
  if (TIMESHIFT_STATVFS(TIMESHIFT_BASE, &disk)) return 0;
  return (unsigned long long)disk.f_bavail * disk.f_frsize;
}

static void *remove_later(void *argument) {
  const struct leftover *leftover = argument;
  remove_directory(leftover);
  let_go(leftover->bytes);
  free(argument);
  return NULL;
}

static void remove_directory(const struct leftover *leftover) {
  int removed = 0;
  for (unsigned number = 1; number <= leftover->last_number; number++) {
    char file[TIMESHIFT_PATH_TEXT];
    segment_path(leftover->directory, number, file, sizeof file);
    removed += !unlink(file);
  }
  say("TIMESHIFT REMOVED DIR=%s FILES=%d RMDIR=%d", leftover->directory, removed,
    rmdir(leftover->directory));
}

static int marker_exists(const char *path) {
  return access(path, F_OK) == 0;
}

static void say(const char *format, ...) {
  va_list args;
  va_start(args, format);
  fputs("FREETVBOXD ", stdout);
  vfprintf(stdout, format, args);
  fputc('\n', stdout);
  va_end(args);
}

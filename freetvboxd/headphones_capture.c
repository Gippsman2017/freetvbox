#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "bt_service.h"
#include "headphones_capture.h"
#include "monotonic.h"

int ymm_decoder_setAudioCaptureCallback(void (*data)(const void *buffer, size_t bytes),
  void (*rate)(uint8_t started, uint32_t sample_rate));
int ymm_decoder_setEnableAudioCapture(int enable);
int ymm_decoder_getAudioCaptureStatus(uint32_t status[3]);

#define NO_CAPTURE_HANDLE (-100)
#define DETECT_AFTER_MS 1000
#define WIDE_FRAME_THRESHOLD 6
#define NARROW_FRAME_BYTES 4
#define WIDE_FRAME_BYTES 8
#define PEAK_SCAN_BYTES 4096
#define WAIT_STEP_MS 100

enum capture_mode {
  CAPTURE_IDLE,
  CAPTURE_PROBE,
  CAPTURE_LIVE,
};

struct capture_state {
  pthread_mutex_t lock;
  enum capture_mode mode;
  long long enabled_ms;
  long long stopped_ms;
  long long deadline_ms;
  volatile int stop_requested;
  long long bytes;
  int callbacks;
  int rate_callbacks;
  uint32_t reported_rate;
  int reported_started;
  int frame_bytes;
  int wide_shift;
  int peak_narrow;
  int peak_wide_high;
  int peak_wide_low;
  int sender;
  long long forwarded;
  long long dropped;
  int send_errno;
};

static struct capture_state capture = {
  .lock = PTHREAD_MUTEX_INITIALIZER, .sender = -1, .wide_shift = 16,
};

static const char *refusal(void);
static int enable_capture(enum capture_mode mode, int seconds, int wide_shift);
static void disable_capture(char *out, size_t size);
static void *stop_when_due(void *argument);
static void on_data(const void *buffer, size_t bytes);
static void on_rate(uint8_t started, uint32_t sample_rate);
static void note_peaks(const uint8_t *buffer, size_t bytes);
static void detect_frame_bytes(void);
static void forward(const uint8_t *buffer, size_t bytes, int frame_bytes, int shift);
static void send_packet(const int16_t *samples, size_t bytes);
static size_t describe(char *out, size_t size);
static void raise_peak(int *peak, int32_t value);
static void sleep_ms(int ms);

void headphones_capture_probe(int seconds, int playing, char *out, size_t size) {
  const char *refused = playing ? refusal() : "nothing_playing";
  if (refused) {
    snprintf(out, size, "CAPTURE REFUSED reason=%s\n", refused);
    return;
  }
  if (enable_capture(CAPTURE_PROBE, seconds, 16)) {
    snprintf(out, size, "CAPTURE REFUSED reason=no_capture_handle\n");
    return;
  }
  for (int waited = 0; waited < seconds * 1000; waited += WAIT_STEP_MS) sleep_ms(WAIT_STEP_MS);
  disable_capture(out, size);
}

void headphones_capture_live(int seconds, int wide_shift, int playing, char *out, size_t size) {
  const char *refused = playing ? refusal() : "nothing_playing";
  if (refused) {
    snprintf(out, size, "LIVE REFUSED reason=%s\n", refused);
    return;
  }
  if (enable_capture(CAPTURE_LIVE, seconds, wide_shift)) {
    snprintf(out, size, "LIVE REFUSED reason=no_capture_handle\n");
    return;
  }
  pthread_t thread;
  if (pthread_create(&thread, NULL, stop_when_due, NULL)) {
    disable_capture(out, size);
    return;
  }
  pthread_detach(thread);
  const size_t used = (size_t)snprintf(out, size, "LIVE STARTED seconds=%d shift=%d ", seconds,
    wide_shift);
  if (used < size) describe(out + used, size - used);
}

void headphones_capture_stop(void) {
  capture.stop_requested = 1;
}

void headphones_capture_status(char *out, size_t size) {
  describe(out, size);
}

static const char *refusal(void) {
  pthread_mutex_lock(&capture.lock);
  const int busy = capture.mode != CAPTURE_IDLE;
  pthread_mutex_unlock(&capture.lock);
  return busy ? "capture_running" : NULL;
}

static int enable_capture(enum capture_mode mode, int seconds, int wide_shift) {
  uint32_t status[3] = {0};
  if (ymm_decoder_getAudioCaptureStatus(status) == NO_CAPTURE_HANDLE) return 1;
  pthread_mutex_lock(&capture.lock);
  capture.mode = mode;
  capture.enabled_ms = monotonic_ms();
  capture.stopped_ms = 0;
  capture.deadline_ms = capture.enabled_ms + (long long)seconds * 1000;
  capture.stop_requested = 0;
  capture.bytes = 0;
  capture.callbacks = 0;
  capture.rate_callbacks = 0;
  capture.reported_rate = 0;
  capture.reported_started = 0;
  capture.frame_bytes = 0;
  capture.wide_shift = wide_shift;
  capture.peak_narrow = 0;
  capture.peak_wide_high = 0;
  capture.peak_wide_low = 0;
  capture.forwarded = 0;
  capture.dropped = 0;
  capture.send_errno = 0;
  if (capture.sender < 0) capture.sender = socket(AF_UNIX, SOCK_DGRAM, 0);
  pthread_mutex_unlock(&capture.lock);
  ymm_decoder_setAudioCaptureCallback(on_data, on_rate);
  const int rc = ymm_decoder_setEnableAudioCapture(1);
  printf("FREETVBOXD HEADPHONES CAPTURE ON MODE=%d RC=%d\n", mode, rc);
  return 0;
}

static void disable_capture(char *out, size_t size) {
  uint32_t status[3] = {0};
  const int handle_gone = ymm_decoder_getAudioCaptureStatus(status) == NO_CAPTURE_HANDLE;
  const int rc = handle_gone ? NO_CAPTURE_HANDLE : ymm_decoder_setEnableAudioCapture(0);
  ymm_decoder_setAudioCaptureCallback(NULL, NULL);
  pthread_mutex_lock(&capture.lock);
  capture.mode = CAPTURE_IDLE;
  capture.stopped_ms = monotonic_ms();
  pthread_mutex_unlock(&capture.lock);
  printf("FREETVBOXD HEADPHONES CAPTURE OFF RC=%d HANDLE_GONE=%d\n", rc, handle_gone);
  const size_t used = (size_t)snprintf(out, size,
    "CAPTURE DONE off_rc=%d handle_gone=%d status=%u/%u/%u ", rc, handle_gone, status[0],
    status[1], status[2]);
  if (used < size) describe(out + used, size - used);
}

static void *stop_when_due(void *argument) {
  (void)argument;
  while (!capture.stop_requested && monotonic_ms() < capture.deadline_ms) sleep_ms(WAIT_STEP_MS);
  char report[512];
  disable_capture(report, sizeof report);
  printf("FREETVBOXD HEADPHONES %s", report);
  return NULL;
}

static void on_data(const void *buffer, size_t bytes) {
  pthread_mutex_lock(&capture.lock);
  capture.bytes += (long long)bytes;
  capture.callbacks++;
  note_peaks(buffer, bytes);
  if (!capture.frame_bytes) detect_frame_bytes();
  const int forwarding = capture.mode == CAPTURE_LIVE && capture.frame_bytes;
  const int frame_bytes = capture.frame_bytes;
  const int shift = capture.wide_shift;
  pthread_mutex_unlock(&capture.lock);
  if (forwarding) forward(buffer, bytes, frame_bytes, shift);
}

static void on_rate(uint8_t started, uint32_t sample_rate) {
  pthread_mutex_lock(&capture.lock);
  capture.rate_callbacks++;
  capture.reported_started = started;
  capture.reported_rate = sample_rate;
  pthread_mutex_unlock(&capture.lock);
}

static void note_peaks(const uint8_t *buffer, size_t bytes) {
  const size_t scanned = bytes < PEAK_SCAN_BYTES ? bytes : PEAK_SCAN_BYTES;
  for (size_t at = 0; at + 4 <= scanned; at += 4) {
    int16_t narrow;
    int32_t wide;
    memcpy(&narrow, buffer + at, sizeof narrow);
    memcpy(&wide, buffer + at, sizeof wide);
    raise_peak(&capture.peak_narrow, narrow);
    raise_peak(&capture.peak_wide_high, wide >> 16);
    raise_peak(&capture.peak_wide_low, wide >> 8);
  }
}

static void detect_frame_bytes(void) {
  const long long elapsed = monotonic_ms() - capture.enabled_ms;
  if (elapsed < DETECT_AFTER_MS) return;
  const long long bytes_per_second = capture.bytes * 1000 / elapsed;
  const int frame_bytes = (int)(bytes_per_second / BT_AUDIO_RATE);
  capture.frame_bytes = frame_bytes < WIDE_FRAME_THRESHOLD ? NARROW_FRAME_BYTES : WIDE_FRAME_BYTES;
}

static void forward(const uint8_t *buffer, size_t bytes, int frame_bytes, int shift) {
  static int16_t packet[BT_AUDIO_PACKET_BYTES / 2];
  const int wide = frame_bytes == WIDE_FRAME_BYTES;
  const size_t sample_bytes = wide ? 4 : 2;
  const size_t samples = bytes / sample_bytes;
  size_t filled = 0;
  for (size_t i = 0; i < samples; i++) {
    if (wide) {
      int32_t value;
      memcpy(&value, buffer + i * 4, sizeof value);
      const int32_t scaled = value >> shift;
      packet[filled++] = (int16_t)(scaled > INT16_MAX ? INT16_MAX : scaled < INT16_MIN
        ? INT16_MIN : scaled);
    } else {
      memcpy(&packet[filled++], buffer + i * 2, 2);
    }
    if (filled == sizeof packet / sizeof packet[0]) {
      send_packet(packet, sizeof packet);
      filled = 0;
    }
  }
  if (filled) send_packet(packet, filled * 2);
}

static void send_packet(const int16_t *samples, size_t bytes) {
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  snprintf(address.sun_path, sizeof address.sun_path, "%s/%s", BT_RUN_DIRECTORY,
    BT_AUDIO_SOCKET);
  const ssize_t sent = sendto(capture.sender, samples, bytes, MSG_DONTWAIT,
    (struct sockaddr *)&address, sizeof address);
  pthread_mutex_lock(&capture.lock);
  if (sent == (ssize_t)bytes) capture.forwarded += (long long)bytes;
  else {
    capture.dropped += (long long)bytes;
    capture.send_errno = errno;
  }
  pthread_mutex_unlock(&capture.lock);
}

static size_t describe(char *out, size_t size) {
  pthread_mutex_lock(&capture.lock);
  const long long ended = capture.stopped_ms ? capture.stopped_ms : monotonic_ms();
  const long long elapsed = ended - capture.enabled_ms;
  const long long rate = elapsed > 0 ? capture.bytes * 1000 / elapsed : 0;
  const int written = snprintf(out, size,
    "mode=%d bytes=%lld bytes_per_second=%lld callbacks=%d frame_bytes=%d "
    "rate_callbacks=%d reported_rate=%u reported_started=%d peak_s16=%d peak_s32_shift16=%d "
    "peak_s32_shift8=%d forwarded=%lld dropped=%lld send_errno=%d\n",
    capture.mode, capture.bytes, rate, capture.callbacks, capture.frame_bytes,
    capture.rate_callbacks, capture.reported_rate, capture.reported_started, capture.peak_narrow,
    capture.peak_wide_high, capture.peak_wide_low, capture.forwarded, capture.dropped,
    capture.send_errno);
  pthread_mutex_unlock(&capture.lock);
  return written < 0 ? 0 : (size_t)written;
}

static void raise_peak(int *peak, int32_t value) {
  const int magnitude = value < 0 ? -value : value;
  if (magnitude > *peak) *peak = magnitude;
}

static void sleep_ms(int ms) {
  struct timespec wait = {ms / 1000, (long)(ms % 1000) * 1000000};
  while (nanosleep(&wait, &wait) && errno == EINTR) {}
}

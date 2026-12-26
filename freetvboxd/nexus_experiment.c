#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "nexus_experiment.h"
#include "sound_output.h"
#include "volume.h"

typedef uint32_t word;

int ymm_audio_PCMOpen(void **handle, int sample_rate, int bits_per_sample, int channels);
int ymm_audio_PCMGetBuffer(void *handle, void **buffer, size_t *bytes);
int ymm_audio_PCMReadComplete(void *handle, size_t bytes);
int ymm_audio_PCMGetPlayStatus(void);
int ymm_audio_PCMAddToMixer(void);
int ymm_audio_PCMClose(void *handle);
int NEXUS_AudioPlayback_GetStatus(void *playback, void *status);
int ygp_layer_createGraphics(int width, int height, int flags, word *layer);
int ygp_layer_getMemory(word layer, void **buffer, word *pitch);
int ygp_layer_destroyGraphics(word layer);
int ygp_layer_updateScreen(void);
int ygp_layer_copySurface(word output, int output_x, int output_y, int output_width,
  int output_height, word source, int source_x, int source_y, int source_width, int source_height);

#define TONE_DRAIN_MS 1300
#define TONE_PUSH_LIMIT_MS 3000
#define TONE_WAIT_MS 6000
#define TONE_POLL_MS 5
#define BLIT_PHASE_MS 1000
#define BLIT_FRAME_MS 20
#define STATUS_WORDS 32
#define STATUS_QUEUED_WORD 10
#define STATUS_FIFO_WORD 11

struct report {
  char *out;
  size_t size;
  size_t used;
};

struct tone_job {
  pthread_mutex_t lock;
  pthread_cond_t done_signal;
  int done;
  int add_to_mixer;
  char log[3072];
  struct report report;
};

struct push_result {
  size_t pushed;
  int buffer_calls;
  int empty_polls;
  int first_buffer_rc;
  int complete_failures;
  double ms;
};

struct timing {
  int count;
  double total_ms;
  double longest_ms;
  int first_rc;
  int failures;
};

static pthread_mutex_t experiment_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int tone_worker_running;
static int16_t tone[SPIKE_TONE_FRAMES * SPIKE_TONE_CHANNELS];

static void *play_tone(void *argument);
static void open_and_play(struct tone_job *job, void **handle);
static struct push_result push_tone(void *handle);
static int wait_for_tone(struct tone_job *job);
static void note_volume(struct tone_job *job, const char *moment);
static void note_playback_status(struct tone_job *job, void *handle, const char *moment);
static void job_note(struct tone_job *job, const char *format, ...);
static void run_hardware_phase(struct report *report, const struct nexus_layer *layer,
  word source, uint8_t *source_memory, word source_pitch);
static void run_software_phase(struct report *report, const struct nexus_layer *layer,
  uint8_t *source_memory, word source_pitch);
static void draw_pattern(uint8_t *memory, word pitch, int frame);
static void scale_into_layer(const struct nexus_layer *layer, const struct spike_rect *rect,
  const uint8_t *source, word source_pitch);
static void add_timing(struct timing *timing, double started_ms, int rc);
static void note_timing(struct report *report, const char *name, const struct timing *timing);
static double monotonic_ms(void);
static void pause_ms(int ms);
static void note(struct report *report, const char *format, ...);
static void append(struct report *report, const char *text);

void nexus_experiment_pcm_tone(const struct spike_state *state, int add_to_mixer, int over_tv,
  char *out, size_t size) {
  struct report report = {out, size, 0};
  out[0] = 0;
  if (tone_worker_running) {
    note(&report, "PCM REFUSED reason=earlier_tone_still_running");
    return;
  }
  if (pthread_mutex_trylock(&experiment_lock)) {
    note(&report, "PCM REFUSED reason=experiment_running");
    return;
  }
  const char *refusal = over_tv ? spike_over_tv_refusal(state) : spike_refusal(state);
  struct tone_job *job = refusal ? NULL : calloc(1, sizeof *job);
  if (!job) {
    note(&report, "PCM REFUSED reason=%s", refusal ? refusal : "no_memory");
    pthread_mutex_unlock(&experiment_lock);
    return;
  }
  pthread_mutex_init(&job->lock, NULL);
  pthread_cond_init(&job->done_signal, NULL);
  job->add_to_mixer = add_to_mixer;
  job->report = (struct report){job->log, sizeof job->log, 0};
  tone_worker_running = 1;
  pthread_t thread;
  if (pthread_create(&thread, NULL, play_tone, job)) {
    tone_worker_running = 0;
    note(&report, "PCM FAILED reason=thread_start errno=%d", errno);
    free(job);
    pthread_mutex_unlock(&experiment_lock);
    return;
  }
  pthread_detach(thread);
  const int finished = wait_for_tone(job);
  pthread_mutex_lock(&job->lock);
  append(&report, job->log);
  pthread_mutex_unlock(&job->lock);
  if (finished) free(job);
  else note(&report, "PCM TIMEOUT after_ms=%d worker_still_running=1", TONE_WAIT_MS);
  pthread_mutex_unlock(&experiment_lock);
}

void nexus_experiment_blit(const struct spike_state *state, const struct nexus_layer *layer,
  char *out, size_t size) {
  struct report report = {out, size, 0};
  out[0] = 0;
  if (pthread_mutex_trylock(&experiment_lock)) {
    note(&report, "BLIT REFUSED reason=experiment_running");
    return;
  }
  const char *refusal = spike_refusal(state);
  if (refusal || !layer->handle || !layer->memory) {
    note(&report, "BLIT REFUSED reason=%s", refusal ? refusal : "no_graphics_layer");
    pthread_mutex_unlock(&experiment_lock);
    return;
  }
  note(&report, "BLIT LAYER handle=0x%08x size=%dx%d pitch=%u", layer->handle, layer->width,
    layer->height, layer->pitch);
  word source = 0;
  note(&report, "CALL ygp_layer_createGraphics width=%d height=%d flags=0", SPIKE_SOURCE_WIDTH,
    SPIKE_SOURCE_HEIGHT);
  const int created = ygp_layer_createGraphics(SPIKE_SOURCE_WIDTH, SPIKE_SOURCE_HEIGHT, 0, &source);
  note(&report, "RESULT ygp_layer_createGraphics rc=%d handle=0x%08x", created, source);
  if (created || !source) {
    pthread_mutex_unlock(&experiment_lock);
    return;
  }
  void *memory = NULL;
  word pitch = 0;
  const int mapped = ygp_layer_getMemory(source, &memory, &pitch);
  note(&report, "RESULT ygp_layer_getMemory rc=%d memory=%p pitch=%u", mapped, memory, pitch);
  if (!mapped && memory && pitch >= SPIKE_SOURCE_WIDTH * 4) {
    run_hardware_phase(&report, layer, source, memory, pitch);
    run_software_phase(&report, layer, memory, pitch);
  }
  note(&report, "CALL ygp_layer_destroyGraphics handle=0x%08x", source);
  note(&report, "RESULT ygp_layer_destroyGraphics rc=%d", ygp_layer_destroyGraphics(source));
  pthread_mutex_unlock(&experiment_lock);
}

static void *play_tone(void *argument) {
  struct tone_job *job = argument;
  spike_fill_tone(tone, SPIKE_TONE_FRAMES);
  sound_output_hold(SOUND_HOLD_EXPERIMENT, 1);
  note_volume(job, "before");
  job_note(job, "STATUS ymm_audio_PCMGetPlayStatus before=%d", ymm_audio_PCMGetPlayStatus());
  void *handle = NULL;
  open_and_play(job, &handle);
  if (handle) {
    job_note(job, "CALL ymm_audio_PCMClose handle=%p", handle);
    job_note(job, "RESULT ymm_audio_PCMClose rc=%d", ymm_audio_PCMClose(handle));
  }
  job_note(job, "STATUS ymm_audio_PCMGetPlayStatus after=%d", ymm_audio_PCMGetPlayStatus());
  note_volume(job, "after");
  sound_output_hold(SOUND_HOLD_EXPERIMENT, 0);
  pthread_mutex_lock(&job->lock);
  job->done = 1;
  tone_worker_running = 0;
  pthread_cond_signal(&job->done_signal);
  pthread_mutex_unlock(&job->lock);
  return NULL;
}

static void open_and_play(struct tone_job *job, void **handle) {
  job_note(job, "CALL ymm_audio_PCMOpen rate=%d bits=%d channels=%d", SPIKE_TONE_RATE,
    SPIKE_TONE_BITS, SPIKE_TONE_CHANNELS);
  const double opened_at = monotonic_ms();
  const int opened = ymm_audio_PCMOpen(handle, SPIKE_TONE_RATE, SPIKE_TONE_BITS,
    SPIKE_TONE_CHANNELS);
  job_note(job, "RESULT ymm_audio_PCMOpen rc=%d handle=%p ms=%.1f", opened, *handle,
    monotonic_ms() - opened_at);
  if (opened || !*handle) return;
  job_note(job, "STATUS ymm_audio_PCMGetPlayStatus open=%d", ymm_audio_PCMGetPlayStatus());
  note_playback_status(job, *handle, "open");
  if (job->add_to_mixer) {
    job_note(job, "CALL ymm_audio_PCMAddToMixer");
    job_note(job, "RESULT ymm_audio_PCMAddToMixer rc=%d", ymm_audio_PCMAddToMixer());
  }
  job_note(job, "CALL push bytes=%zu hz=%d limit_ms=%d", sizeof tone, SPIKE_TONE_HZ,
    TONE_PUSH_LIMIT_MS);
  const struct push_result pushed = push_tone(*handle);
  job_note(job, "RESULT push bytes=%zu buffer_calls=%d empty_polls=%d first_buffer_rc=%d "
    "complete_failures=%d ms=%.1f", pushed.pushed, pushed.buffer_calls, pushed.empty_polls,
    pushed.first_buffer_rc, pushed.complete_failures, pushed.ms);
  note_playback_status(job, *handle, "pushed");
  if (pushed.ms < TONE_DRAIN_MS) pause_ms(TONE_DRAIN_MS - (int)pushed.ms);
  note_playback_status(job, *handle, "drained");
}

static void note_playback_status(struct tone_job *job, void *handle, const char *moment) {
  uint32_t words[STATUS_WORDS] = {0};
  const int rc = NEXUS_AudioPlayback_GetStatus(*(void **)handle, words);
  job_note(job, "PLAYBACK_STATUS %s rc=%d queued_bytes=%u fifo_bytes=%u", moment, rc,
    words[STATUS_QUEUED_WORD], words[STATUS_FIFO_WORD]);
}

static struct push_result push_tone(void *handle) {
  struct push_result result = {0};
  const uint8_t *data = (const uint8_t *)tone;
  const size_t total = sizeof tone;
  const double started = monotonic_ms();
  while (result.pushed < total && monotonic_ms() - started < TONE_PUSH_LIMIT_MS) {
    void *buffer = NULL;
    size_t room = 0;
    const int rc = ymm_audio_PCMGetBuffer(handle, &buffer, &room);
    if (!result.buffer_calls) result.first_buffer_rc = rc;
    result.buffer_calls++;
    if (rc || !buffer || !room) {
      result.empty_polls++;
      pause_ms(TONE_POLL_MS);
      continue;
    }
    const size_t left = total - result.pushed;
    const size_t chunk = (room < left ? room : left) & ~(size_t)3;
    if (!chunk) {
      result.empty_polls++;
      pause_ms(TONE_POLL_MS);
      continue;
    }
    memcpy(buffer, data + result.pushed, chunk);
    if (ymm_audio_PCMReadComplete(handle, chunk)) result.complete_failures++;
    result.pushed += chunk;
  }
  result.ms = monotonic_ms() - started;
  return result;
}

static int wait_for_tone(struct tone_job *job) {
  struct timespec deadline;
  clock_gettime(CLOCK_REALTIME, &deadline);
  deadline.tv_sec += TONE_WAIT_MS / 1000;
  pthread_mutex_lock(&job->lock);
  int waited = 0;
  while (!job->done && waited != ETIMEDOUT) {
    waited = pthread_cond_timedwait(&job->done_signal, &job->lock, &deadline);
  }
  const int done = job->done;
  pthread_mutex_unlock(&job->lock);
  return done;
}

static void note_volume(struct tone_job *job, const char *moment) {
  int level = 0;
  int muted = 0;
  int silenced = 0;
  volume_read(&level, &muted, &silenced);
  job_note(job, "VOLUME %s level=%d muted=%d silenced=%d", moment, level, muted, silenced);
}

static void job_note(struct tone_job *job, const char *format, ...) {
  char line[512];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof line, format, args);
  va_end(args);
  pthread_mutex_lock(&job->lock);
  note(&job->report, "%s", line);
  pthread_mutex_unlock(&job->lock);
}

static void run_hardware_phase(struct report *report, const struct nexus_layer *layer,
  word source, uint8_t *source_memory, word source_pitch) {
  const struct spike_rect rect = spike_scaled_rect(layer->width, layer->height);
  note(report, "HARDWARE PHASE rect=%d,%d %dx%d factor=%d", rect.x, rect.y, rect.width,
    rect.height, rect.factor);
  if (!rect.factor) return;
  struct timing copies = {0};
  struct timing updates = {0};
  const double started = monotonic_ms();
  for (int frame = 0; monotonic_ms() - started < BLIT_PHASE_MS; frame++) {
    const double frame_at = monotonic_ms();
    draw_pattern(source_memory, source_pitch, frame);
    const double copy_at = monotonic_ms();
    const int copied = ygp_layer_copySurface(layer->handle, rect.x, rect.y, rect.width, rect.height,
      source, 0, 0, SPIKE_SOURCE_WIDTH, SPIKE_SOURCE_HEIGHT);
    add_timing(&copies, copy_at, copied);
    if (copied && copies.failures == 1) note(report, "RESULT ygp_layer_copySurface rc=%d", copied);
    const double update_at = monotonic_ms();
    add_timing(&updates, update_at, ygp_layer_updateScreen());
    if (copies.failures > 3) break;
    const double spent = monotonic_ms() - frame_at;
    if (spent < BLIT_FRAME_MS) pause_ms(BLIT_FRAME_MS - (int)spent);
  }
  note_timing(report, "ygp_layer_copySurface", &copies);
  note_timing(report, "ygp_layer_updateScreen_after_copy", &updates);
}

static void run_software_phase(struct report *report, const struct nexus_layer *layer,
  uint8_t *source_memory, word source_pitch) {
  const struct spike_rect rect = spike_scaled_rect(layer->width, layer->height);
  note(report, "SOFTWARE PHASE rect=%d,%d %dx%d factor=%d", rect.x, rect.y, rect.width,
    rect.height, rect.factor);
  if (!rect.factor) return;
  struct timing scales = {0};
  struct timing updates = {0};
  const double started = monotonic_ms();
  for (int frame = 0; monotonic_ms() - started < BLIT_PHASE_MS; frame++) {
    const double frame_at = monotonic_ms();
    draw_pattern(source_memory, source_pitch, frame);
    const double scale_at = monotonic_ms();
    scale_into_layer(layer, &rect, source_memory, source_pitch);
    add_timing(&scales, scale_at, 0);
    const double update_at = monotonic_ms();
    add_timing(&updates, update_at, ygp_layer_updateScreen());
    const double spent = monotonic_ms() - frame_at;
    if (spent < BLIT_FRAME_MS) pause_ms(BLIT_FRAME_MS - (int)spent);
  }
  note_timing(report, "software_integer_scale", &scales);
  note_timing(report, "ygp_layer_updateScreen_after_software", &updates);
}

static void draw_pattern(uint8_t *memory, word pitch, int frame) {
  for (int y = 0; y < SPIKE_SOURCE_HEIGHT; y++) {
    uint32_t *row = (uint32_t *)(memory + (size_t)y * pitch);
    for (int x = 0; x < SPIKE_SOURCE_WIDTH; x++) row[x] = spike_pattern_pixel(x, y, frame);
  }
}

static void scale_into_layer(const struct nexus_layer *layer, const struct spike_rect *rect,
  const uint8_t *source, word source_pitch) {
  for (int y = 0; y < SPIKE_SOURCE_HEIGHT; y++) {
    const uint32_t *from = (const uint32_t *)(source + (size_t)y * source_pitch);
    uint8_t *first = layer->memory + (size_t)(rect->y + y * rect->factor) * layer->pitch;
    uint32_t *row = (uint32_t *)first + rect->x;
    for (int x = 0; x < SPIKE_SOURCE_WIDTH; x++) {
      uint32_t *wide = row + x * rect->factor;
      for (int repeat = 0; repeat < rect->factor; repeat++) wide[repeat] = from[x];
    }
    for (int copy = 1; copy < rect->factor; copy++) {
      memcpy(first + (size_t)copy * layer->pitch + (size_t)rect->x * 4, row,
        (size_t)rect->width * 4);
    }
  }
}

static void add_timing(struct timing *timing, double started_ms, int rc) {
  const double spent = monotonic_ms() - started_ms;
  if (!timing->count) timing->first_rc = rc;
  timing->count++;
  timing->total_ms += spent;
  if (spent > timing->longest_ms) timing->longest_ms = spent;
  if (rc) timing->failures++;
}

static void note_timing(struct report *report, const char *name, const struct timing *timing) {
  note(report, "TIMING %s count=%d first_rc=%d failures=%d mean_ms=%.2f longest_ms=%.2f", name,
    timing->count, timing->first_rc, timing->failures,
    timing->count ? timing->total_ms / timing->count : 0.0, timing->longest_ms);
}

static double monotonic_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec * 1000.0 + (double)now.tv_nsec / 1e6;
}

static void pause_ms(int ms) {
  usleep((useconds_t)ms * 1000);
}

static void note(struct report *report, const char *format, ...) {
  char line[2048];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof line, format, args);
  va_end(args);
  printf("FREETVBOXD NEXUS_EXPERIMENT %s\n", line);
  if (report->used >= report->size) return;
  const int wrote = snprintf(report->out + report->used, report->size - report->used, "%s\n", line);
  if (wrote > 0) report->used += (size_t)wrote;
}

static void append(struct report *report, const char *text) {
  if (report->used >= report->size) return;
  const int wrote = snprintf(report->out + report->used, report->size - report->used, "%s", text);
  if (wrote > 0) report->used += (size_t)wrote;
  if (report->used > report->size) report->used = report->size;
}

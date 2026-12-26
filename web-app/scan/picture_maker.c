#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include "picture_maker.h"
#include "recording_source.h"
#include "small_picture.h"
#include "../../freetvboxd/recording_pictures_file.h"

#define TIMESTAMP_WRAP (1LL << 33)
#define TICKS_PER_MS 90
#define STEP_BACK_MS 10000
#define TIME_SLACK_MS 600000
#define SEEK_TRIES 3
#define NEAR_ENOUGH_MS (PICTURES_STEP_MS * 6 / 10)
#define ANCHOR_REACH_MS 300000
#define RATE_SPREAD 8
#define PACKET_LIMIT 600
#define READ_LIMIT_BYTES (16LL * 1024 * 1024)
#define PIXEL_LIMIT (1920LL * 1088)
#define SLOT_ALARM_SECONDS 60
#define CPU_BASE_SECONDS 60
#define SLOTS_PER_CPU_SECOND 2
#define TS_PACKET 188

struct anchor {
  int64_t offset;
  int64_t time_ms;
  int known;
};

struct maker {
  struct recording_source source;
  AVFormatContext *format;
  AVCodecContext *decoder;
  AVPacket *packet;
  AVFrame *frame;
  struct small_picture_encoder *encoder;
  int stream;
  int64_t origin;
  double bytes_per_ms;
  struct anchor anchor;
  int output;
  struct pictures_header header;
  struct pictures_slot *slots;
  uint32_t end;
  int opening;
  int trying;
};

static struct maker maker_now;

static int open_output(struct maker *maker, const char *recording, const char *output,
  int duration_seconds);
static int give_up_opening(struct maker *maker);
static int open_recording(struct maker *maker);
static int open_decoder(struct maker *maker);
static void bound_resources(uint32_t slots);
static int make_slot(struct maker *maker, uint32_t index);
static int make_picture(struct maker *maker, uint32_t index, struct pictures_slot *slot);
static int find_key_packet(struct maker *maker, int64_t wanted_ms, int64_t *time_ms);
static int64_t guess_offset(const struct maker *maker, int64_t wanted_ms);
static void note_anchor(struct maker *maker, int64_t offset, int64_t time_ms);
static int64_t clamp_offset(const struct maker *maker, int64_t offset);
static int read_key_packet(struct maker *maker, int64_t offset);
static int read_video_packet(struct maker *maker);
static int64_t packet_time_ms(const struct maker *maker, int64_t offset);
static int decode_key_frame(struct maker *maker);
static int take_frames(struct maker *maker, int *have_key);
static int usable(const AVFrame *frame);
static int finish(struct maker *maker);
static void give_back_try(int signal_number);
static void report(const struct maker *maker);

void ff_aom_uninit_film_grain_params(void *unused);

void ff_aom_uninit_film_grain_params(void *unused) {
  (void)unused;
}

int picture_maker_main(const char *recording, const char *output, int duration_seconds,
  int from_seconds) {
  struct maker *maker = &maker_now;
  maker->trying = -1;
  if (recording_source_open(&maker->source, recording)) return 1;
  if (open_output(maker, recording, output, duration_seconds)) return 1;
  if (maker->header.complete) return 0;
  bound_resources(maker->header.slots);
  if (maker->header.opens >= PICTURES_OPEN_LIMIT) return finish(maker);
  signal(SIGTERM, give_back_try);
  maker->header.opens++;
  maker->opening = 1;
  if (pictures_file_write_header(maker->output, &maker->header)) return 1;
  alarm(SLOT_ALARM_SECONDS);
  const int unopened = open_recording(maker);
  maker->opening = 0;
  if (unopened) return give_up_opening(maker);
  maker->header.opens = 0;
  if (pictures_file_write_header(maker->output, &maker->header)) return 1;
  const uint32_t slots = maker->header.slots;
  const uint32_t wanted = from_seconds > 0
    ? (uint32_t)((int64_t)from_seconds * 1000 / maker->header.step_ms)
    : 0;
  const uint32_t first = wanted < slots ? wanted : 0;
  for (uint32_t i = 0; i < slots; i++) {
    if (make_slot(maker, (first + i) % slots)) return 1;
  }
  return finish(maker);
}

static int open_output(struct maker *maker, const char *recording, const char *output,
  int duration_seconds) {
  maker->output = open(output, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (maker->output < 0) return 1;
  struct pictures_header wanted;
  if (pictures_file_describe(&wanted, recording, maker->source.size, duration_seconds)) return 1;
  maker->slots = calloc(PICTURES_SLOT_LIMIT, sizeof *maker->slots);
  if (!maker->slots) return 1;
  const int kept = !pictures_file_read_header(maker->output, &maker->header) &&
    maker->header.recording_size == wanted.recording_size &&
    !strcmp(maker->header.recording, wanted.recording) &&
    !pictures_file_read_slots(maker->output, &maker->header, maker->slots);
  if (!kept) {
    maker->header = wanted;
    memset(maker->slots, 0, PICTURES_SLOT_LIMIT * sizeof *maker->slots);
    if (pictures_file_create(maker->output, &maker->header)) return 1;
  }
  maker->end = pictures_file_end(&maker->header, maker->slots);
  maker->bytes_per_ms = (double)maker->source.size / maker->header.duration_ms;
  return 0;
}

static int give_up_opening(struct maker *maker) {
  return maker->source.failed ? 1 : finish(maker);
}

static int open_recording(struct maker *maker) {
  maker->format = recording_source_format(&maker->source);
  if (!maker->format) return 1;
  maker->stream = av_find_best_stream(maker->format, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
  if (maker->stream < 0 || open_decoder(maker)) return 1;
  for (unsigned i = 0; i < maker->format->nb_streams; i++) {
    if ((int)i != maker->stream) maker->format->streams[i]->discard = AVDISCARD_ALL;
  }
  maker->origin = maker->format->streams[maker->stream]->start_time;
  maker->packet = av_packet_alloc();
  maker->frame = av_frame_alloc();
  maker->encoder = small_picture_encoder_open();
  return !maker->packet || !maker->frame || !maker->encoder;
}

static int open_decoder(struct maker *maker) {
  const AVCodecParameters *parameters = maker->format->streams[maker->stream]->codecpar;
  const AVCodec *codec = avcodec_find_decoder(parameters->codec_id);
  maker->decoder = codec ? avcodec_alloc_context3(codec) : NULL;
  if (!maker->decoder) return 1;
  if (avcodec_parameters_to_context(maker->decoder, parameters) < 0) return 1;
  maker->decoder->thread_count = 1;
  maker->decoder->max_pixels = PIXEL_LIMIT;
  maker->decoder->flags |= AV_CODEC_FLAG_OUTPUT_CORRUPT;
  maker->decoder->flags2 |= AV_CODEC_FLAG2_SHOW_ALL;
  maker->decoder->skip_loop_filter = AVDISCARD_ALL;
  return avcodec_open2(maker->decoder, codec, NULL) < 0;
}

static void bound_resources(uint32_t slots) {
  const rlim_t cpu = CPU_BASE_SECONDS + slots / SLOTS_PER_CPU_SECOND;
  setrlimit(RLIMIT_CPU, &(struct rlimit){cpu, cpu});
  setrlimit(RLIMIT_FSIZE, &(struct rlimit){PICTURES_FILE_LIMIT, PICTURES_FILE_LIMIT});
  setrlimit(RLIMIT_CORE, &(struct rlimit){0, 0});
}

static int make_slot(struct maker *maker, uint32_t index) {
  struct pictures_slot *slot = &maker->slots[index];
  if (slot->state != PICTURES_SLOT_EMPTY) return 0;
  if (slot->tries >= PICTURES_TRY_LIMIT) {
    slot->state = PICTURES_SLOT_FAILED;
    return pictures_file_write_slot(maker->output, index, slot);
  }
  slot->tries++;
  maker->trying = (int)index;
  if (pictures_file_write_slot(maker->output, index, slot)) return 1;
  alarm(SLOT_ALARM_SECONDS);
  if (!make_picture(maker, index, slot)) return 0;
  if (maker->source.failed) return 1;
  slot->state = PICTURES_SLOT_FAILED;
  return pictures_file_write_slot(maker->output, index, slot);
}

static int make_picture(struct maker *maker, uint32_t index, struct pictures_slot *slot) {
  int64_t time_ms = 0;
  if (find_key_packet(maker, (int64_t)index * maker->header.step_ms, &time_ms)) return 1;
  if (decode_key_frame(maker) || !usable(maker->frame)) return 1;
  static uint8_t bytes[PICTURES_PICTURE_LIMIT];
  const int length = small_picture_encode(maker->encoder, maker->frame, bytes, sizeof bytes);
  av_frame_unref(maker->frame);
  if (length <= 0 || maker->end > PICTURES_FILE_LIMIT - (uint32_t)length) return 1;
  slot->time_ms = (int32_t)time_ms;
  slot->offset = maker->end;
  slot->length = (uint32_t)length;
  if (pictures_file_add_picture(maker->output, index, slot, bytes)) return 1;
  maker->end += slot->length;
  return 0;
}

static int find_key_packet(struct maker *maker, int64_t wanted_ms, int64_t *time_ms) {
  int64_t offset = guess_offset(maker, wanted_ms);
  for (int attempt = 1; attempt <= SEEK_TRIES; attempt++) {
    if (read_key_packet(maker, offset)) {
      if (maker->source.failed || attempt == SEEK_TRIES) return 1;
      offset = clamp_offset(maker, offset - (int64_t)(STEP_BACK_MS * maker->bytes_per_ms));
      continue;
    }
    const int64_t found = maker->packet->pos >= 0 ? maker->packet->pos : offset;
    *time_ms = packet_time_ms(maker, found);
    note_anchor(maker, found, *time_ms);
    const int64_t apart = *time_ms - wanted_ms;
    if (llabs(apart) <= NEAR_ENOUGH_MS || attempt == SEEK_TRIES) return 0;
    const int64_t corrected = guess_offset(maker, wanted_ms);
    if (corrected / TS_PACKET == offset / TS_PACKET) return 0;
    offset = corrected;
  }
  return 1;
}

static int64_t guess_offset(const struct maker *maker, int64_t wanted_ms) {
  const struct anchor *anchor = &maker->anchor;
  const int64_t ahead_ms = wanted_ms - anchor->time_ms;
  const int near = anchor->known && llabs(ahead_ms) <= ANCHOR_REACH_MS;
  return clamp_offset(maker, near
    ? anchor->offset + (int64_t)(ahead_ms * maker->bytes_per_ms)
    : (int64_t)((double)wanted_ms / maker->header.duration_ms * maker->source.size));
}

static void note_anchor(struct maker *maker, int64_t offset, int64_t time_ms) {
  const double average = (double)maker->source.size / maker->header.duration_ms;
  const int64_t elapsed_ms = time_ms - maker->anchor.time_ms;
  const double measured = maker->anchor.known && elapsed_ms
    ? (double)(offset - maker->anchor.offset) / elapsed_ms
    : average;
  const int believable = llabs(elapsed_ms) <= ANCHOR_REACH_MS &&
    measured > average / RATE_SPREAD && measured < average * RATE_SPREAD;
  maker->bytes_per_ms = believable ? measured : average;
  maker->anchor = (struct anchor){offset, time_ms, 1};
}

static int64_t clamp_offset(const struct maker *maker, int64_t offset) {
  if (offset < 0) return 0;
  const int64_t last = (int64_t)maker->source.size - TS_PACKET;
  return offset < last ? offset : last > 0 ? last : 0;
}

static int read_key_packet(struct maker *maker, int64_t offset) {
  if (avformat_seek_file(maker->format, -1, INT64_MIN, offset, INT64_MAX, AVSEEK_FLAG_BYTE) < 0) {
    return 1;
  }
  const uint64_t from = maker->source.position;
  for (int packets = 0; packets < PACKET_LIMIT; packets++) {
    if (maker->source.position > from + READ_LIMIT_BYTES || read_video_packet(maker)) return 1;
    if (maker->packet->flags & AV_PKT_FLAG_KEY) return 0;
    av_packet_unref(maker->packet);
  }
  return 1;
}

static int read_video_packet(struct maker *maker) {
  const uint64_t from = maker->source.position;
  av_packet_unref(maker->packet);
  while (av_read_frame(maker->format, maker->packet) >= 0) {
    if (maker->packet->stream_index == maker->stream) return 0;
    av_packet_unref(maker->packet);
    if (maker->source.position > from + READ_LIMIT_BYTES) return 1;
  }
  return 1;
}

static int64_t packet_time_ms(const struct maker *maker, int64_t offset) {
  const int64_t by_place = (int64_t)((double)offset / maker->source.size *
    maker->header.duration_ms);
  const int64_t stamp = maker->packet->pts != AV_NOPTS_VALUE
    ? maker->packet->pts
    : maker->packet->dts;
  if (stamp == AV_NOPTS_VALUE || maker->origin == AV_NOPTS_VALUE) return by_place;
  int64_t ticks = (stamp - maker->origin) % TIMESTAMP_WRAP;
  if (ticks < 0) ticks += TIMESTAMP_WRAP;
  if (ticks > TIMESTAMP_WRAP - TIME_SLACK_MS * TICKS_PER_MS) ticks = 0;
  const int64_t time_ms = ticks / TICKS_PER_MS;
  return time_ms <= maker->header.duration_ms + TIME_SLACK_MS ? time_ms : by_place;
}

static int decode_key_frame(struct maker *maker) {
  int have_key = 0;
  avcodec_flush_buffers(maker->decoder);
  avcodec_send_packet(maker->decoder, maker->packet);
  if (!read_video_packet(maker)) avcodec_send_packet(maker->decoder, maker->packet);
  avcodec_send_packet(maker->decoder, NULL);
  const int none = take_frames(maker, &have_key);
  avcodec_flush_buffers(maker->decoder);
  av_packet_unref(maker->packet);
  return none;
}

static int take_frames(struct maker *maker, int *have_key) {
  AVFrame *next = av_frame_alloc();
  if (!next) return 1;
  int taken = 0;
  av_frame_unref(maker->frame);
  while (avcodec_receive_frame(maker->decoder, next) >= 0) {
    const int key = next->pict_type == AV_PICTURE_TYPE_I || (next->flags & AV_FRAME_FLAG_KEY);
    if (!taken || (key && !*have_key)) {
      av_frame_unref(maker->frame);
      av_frame_move_ref(maker->frame, next);
      taken = 1;
      *have_key = key;
    }
    av_frame_unref(next);
  }
  av_frame_free(&next);
  return !taken;
}

static int usable(const AVFrame *frame) {
  const int planar = frame->format == AV_PIX_FMT_YUV420P || frame->format == AV_PIX_FMT_YUVJ420P;
  return planar && frame->width >= 16 && frame->height >= 16 &&
    (int64_t)frame->width * frame->height <= PIXEL_LIMIT;
}

static int finish(struct maker *maker) {
  if (fsync(maker->output)) return 1;
  maker->trying = -1;
  maker->header.complete = 1;
  if (pictures_file_write_header(maker->output, &maker->header)) return 1;
  report(maker);
  return 0;
}

static void give_back_try(int signal_number) {
  struct maker *maker = &maker_now;
  (void)signal_number;
  if (maker->opening && maker->header.opens) {
    maker->header.opens--;
    pictures_file_write_header(maker->output, &maker->header);
  }
  struct pictures_slot *slot = maker->trying >= 0 ? &maker->slots[maker->trying] : NULL;
  if (slot && slot->state == PICTURES_SLOT_EMPTY && slot->tries) {
    slot->tries--;
    pictures_file_write_slot(maker->output, (uint32_t)maker->trying, slot);
  }
  _exit(0);
}

static void report(const struct maker *maker) {
  struct rusage usage;
  getrusage(RUSAGE_SELF, &usage);
  const double cpu = usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
    (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
  printf("PICTURES MADE=%d OF=%u CPU_S=%.2f PEAK_KB=%ld BYTES=%u\n",
    pictures_file_ready_count(maker->slots, (int)maker->header.slots), maker->header.slots, cpu,
    usage.ru_maxrss, maker->end);
  fflush(stdout);
}

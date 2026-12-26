#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
#include "channel_io.h"
#include "still_picture.h"

#define READ_STEP (1024 * 1024)
#define PNG_SIGNATURE "\x89PNG\r\n\x1a\n"
#define PNG_SIZE_AT 16
#define LOWEST_DETAIL 3
#define PIXEL_BYTES 4

struct still {
  uint8_t *data;
  int size;
  int width;
  int height;
  enum AVCodecID codec;
};

struct turn {
  int swaps_sides;
  int flips_x;
  int flips_y;
};

static int read_whole(AVIOContext *input, struct still *still);
static int read_size(struct still *still);
static int read_jpeg_size(struct still *still);
static AVFrame *decode(const struct still *still, int width, int height);
static struct turn turn_of(const AVFrame *frame);
static int write_turned(const AVFrame *frame, int width, int height, int out);
static void fit(int width, int height, int *out_width, int *out_height);
static unsigned two_bytes(const uint8_t *at);

int still_picture_write(AVIOContext *input, int width, int height, int out) {
  struct still still = {0};
  int result = -1;
  if (!read_whole(input, &still) && !read_size(&still)) {
    AVFrame *frame = decode(&still, width, height);
    if (frame) result = write_turned(frame, width, height, out);
    av_frame_free(&frame);
  }
  av_free(still.data);
  return result;
}

static int read_whole(AVIOContext *input, struct still *still) {
  if (avio_size(input) > STILL_FILE_BYTES_LIMIT) return -1;
  int room = 0;
  for (;;) {
    if (still->size + READ_STEP > room) {
      room += READ_STEP * 4;
      if (room > STILL_FILE_BYTES_LIMIT + READ_STEP * 4) return -1;
      if (av_reallocp(&still->data, (size_t)room + AV_INPUT_BUFFER_PADDING_SIZE) < 0) return -1;
    }
    const int got = avio_read(input, still->data + still->size, READ_STEP);
    if (got <= 0) break;
    still->size += got;
  }
  memset(still->data + still->size, 0, AV_INPUT_BUFFER_PADDING_SIZE);
  return still->size ? 0 : -1;
}

static int read_size(struct still *still) {
  const int png = still->size > PNG_SIZE_AT + 8 &&
    !memcmp(still->data, PNG_SIGNATURE, strlen(PNG_SIGNATURE));
  if (png) {
    still->codec = AV_CODEC_ID_PNG;
    const uint8_t *at = still->data + PNG_SIZE_AT;
    if (two_bytes(at) || two_bytes(at + 4)) return -1;
    still->width = (int)two_bytes(at + 2);
    still->height = (int)two_bytes(at + 6);
  } else if (read_jpeg_size(still)) return -1;
  const long long pixels = (long long)still->width * still->height;
  return pixels > 0 && pixels <= (png ? STILL_PNG_PIXELS_LIMIT : STILL_JPEG_PIXELS_LIMIT) ? 0 : -1;
}

static int read_jpeg_size(struct still *still) {
  const uint8_t *data = still->data;
  if (still->size < 4 || data[0] != 0xff || data[1] != 0xd8) return -1;
  for (int at = 2; at + 9 < still->size;) {
    if (data[at] != 0xff) return -1;
    const int marker = data[at + 1];
    if (marker == 0xff) {
      at++;
      continue;
    }
    const int frame = marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 &&
      marker != 0xcc;
    if (frame) {
      still->codec = AV_CODEC_ID_MJPEG;
      still->height = (int)two_bytes(data + at + 5);
      still->width = (int)two_bytes(data + at + 7);
      return 0;
    }
    if (marker == 0xda || marker == 0xd9) return -1;
    at += 2 + (int)two_bytes(data + at + 2);
  }
  return -1;
}

static AVFrame *decode(const struct still *still, int width, int height) {
  const AVCodec *codec = avcodec_find_decoder(still->codec);
  AVCodecContext *decoder = codec ? avcodec_alloc_context3(codec) : NULL;
  AVPacket *packet = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  int ready = decoder && packet && frame;
  if (ready) {
    const int longest = FFMAX(still->width, still->height);
    const int wanted = FFMAX(width, height);
    int less = 0;
    while (still->codec == AV_CODEC_ID_MJPEG && less < LOWEST_DETAIL &&
      longest >> (less + 1) >= wanted) less++;
    decoder->lowres = less;
    decoder->max_pixels = STILL_JPEG_PIXELS_LIMIT;
    packet->data = still->data;
    packet->size = still->size;
    ready = avcodec_open2(decoder, codec, NULL) >= 0 &&
      avcodec_send_packet(decoder, packet) >= 0 && avcodec_receive_frame(decoder, frame) >= 0;
    packet->data = NULL;
    packet->size = 0;
  }
  av_packet_free(&packet);
  avcodec_free_context(&decoder);
  if (!ready) av_frame_free(&frame);
  return frame;
}

static struct turn turn_of(const AVFrame *frame) {
  const AVFrameSideData *side = av_frame_get_side_data(frame, AV_FRAME_DATA_DISPLAYMATRIX);
  if (!side || side->size < 9 * sizeof(int32_t)) return (struct turn){0};
  const int32_t *matrix = (const void *)side->data;
  const int swaps = !matrix[0] && !matrix[4];
  if (swaps) return (struct turn){1, matrix[1] < 0, matrix[3] < 0};
  return (struct turn){0, matrix[0] < 0, matrix[4] < 0};
}

static int write_turned(const AVFrame *frame, int width, int height, int out) {
  const struct turn turn = turn_of(frame);
  int shown_width = turn.swaps_sides ? height : width;
  int shown_height = turn.swaps_sides ? width : height;
  fit(frame->width, frame->height, &shown_width, &shown_height);
  struct SwsContext *scaler = sws_getContext(frame->width, frame->height, frame->format,
    shown_width, shown_height, AV_PIX_FMT_BGRA, SWS_AREA, NULL, NULL, NULL);
  const int stride = shown_width * PIXEL_BYTES;
  uint8_t *pixels = av_malloc((size_t)stride * (size_t)shown_height + 64);
  uint8_t *const planes[4] = {pixels};
  const int strides[4] = {stride};
  int result = -1;
  const int turned_width = turn.swaps_sides ? shown_height : shown_width;
  const int turned_height = turn.swaps_sides ? shown_width : shown_height;
  uint8_t *row = av_malloc((size_t)turned_width * PIXEL_BYTES);
  if (scaler && pixels && row && sws_scale(scaler, (const uint8_t *const *)frame->data,
    frame->linesize, 0, frame->height, planes, strides) >= 0) {
    const struct still_header header = {STILL_MAGIC, (uint32_t)turned_width,
      (uint32_t)turned_height};
    result = channel_write(out, &header, sizeof header);
    for (int y = 0; y < turned_height && !result; y++) {
      for (int x = 0; x < turned_width; x++) {
        int from_x = turn.swaps_sides ? y : x;
        int from_y = turn.swaps_sides ? x : y;
        if (turn.flips_x) from_x = shown_width - 1 - from_x;
        if (turn.flips_y) from_y = shown_height - 1 - from_y;
        memcpy(row + x * PIXEL_BYTES, pixels + from_y * stride + from_x * PIXEL_BYTES,
          PIXEL_BYTES);
      }
      result = channel_write(out, row, (size_t)turned_width * PIXEL_BYTES);
    }
  }
  sws_freeContext(scaler);
  av_free(pixels);
  av_free(row);
  return result;
}

static void fit(int width, int height, int *out_width, int *out_height) {
  const int by_width = (long long)width * *out_height > (long long)height * *out_width;
  if (width <= *out_width && height <= *out_height) {
    *out_width = width;
    *out_height = height;
  } else if (by_width) *out_height = FFMAX(1, (int)((long long)height * *out_width / width));
  else *out_width = FFMAX(1, (int)((long long)width * *out_height / height));
}

static unsigned two_bytes(const uint8_t *at) {
  return (unsigned)at[0] << 8 | at[1];
}

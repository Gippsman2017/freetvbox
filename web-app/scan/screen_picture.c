#include <string.h>
#include <libavcodec/avcodec.h>
#include "screen_picture.h"

#define BMP_HEADER_SIZE 54
#define BMP_WIDTH_AT 18
#define BMP_HEIGHT_AT 22
#define BMP_BITS_AT 28
#define PIXEL_BYTES 4
#define PIXEL_BITS 32
#define LARGEST_SIDE 1920
#define SMALLEST_SIDE 64

struct picture_source {
  const uint8_t *pixels;
  int width;
  int height;
};

struct jpeg_encoder {
  AVCodecContext *context;
  AVFrame *frame;
  AVPacket *packet;
};

static const int qualities[] = {3, 6, 12, 24};

static int read_source(const uint8_t *bmp, size_t size, struct picture_source *source);
static int32_t number_at(const uint8_t *bytes);
static int open_encoder(struct jpeg_encoder *encoder, int width, int height);
static void close_encoder(struct jpeg_encoder *encoder);
static void fill_frame(const struct picture_source *source, AVFrame *frame);
static void shrunk_pixel(const struct picture_source *source, int x, int y, int out[3]);
static size_t encode_at(struct jpeg_encoder *encoder, int quality, uint8_t *jpeg, size_t limit);
static uint8_t clip(int value);

size_t screen_picture_jpeg(const uint8_t *bmp, size_t bmp_size, uint8_t *jpeg, size_t limit) {
  struct picture_source source;
  struct jpeg_encoder encoder = {NULL, NULL, NULL};
  size_t length = 0;
  if (read_source(bmp, bmp_size, &source)) return 0;
  if (!open_encoder(&encoder, source.width / 4 * 3, source.height / 4 * 3)) {
    fill_frame(&source, encoder.frame);
    for (size_t i = 0; !length && i < sizeof qualities / sizeof qualities[0]; i++) {
      length = encode_at(&encoder, qualities[i], jpeg, limit);
    }
  }
  close_encoder(&encoder);
  return length;
}

static int read_source(const uint8_t *bmp, size_t size, struct picture_source *source) {
  if (size < BMP_HEADER_SIZE || memcmp(bmp, "BM", 2)) return -1;
  const int width = number_at(bmp + BMP_WIDTH_AT);
  const int height = -number_at(bmp + BMP_HEIGHT_AT);
  const int bits = bmp[BMP_BITS_AT] | bmp[BMP_BITS_AT + 1] << 8;
  if (bits != PIXEL_BITS || width < SMALLEST_SIDE || width > LARGEST_SIDE || width % 8) return -1;
  if (height < SMALLEST_SIDE || height > LARGEST_SIDE || height % 8) return -1;
  if (size - BMP_HEADER_SIZE < (size_t)width * (size_t)height * PIXEL_BYTES) return -1;
  *source = (struct picture_source){bmp + BMP_HEADER_SIZE, width, height};
  return 0;
}

static int32_t number_at(const uint8_t *bytes) {
  return (int32_t)((uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
    (uint32_t)bytes[3] << 24);
}

static int open_encoder(struct jpeg_encoder *encoder, int width, int height) {
  const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
  encoder->context = codec ? avcodec_alloc_context3(codec) : NULL;
  encoder->frame = av_frame_alloc();
  encoder->packet = av_packet_alloc();
  if (!encoder->context || !encoder->frame || !encoder->packet) return -1;
  encoder->context->width = width;
  encoder->context->height = height;
  encoder->context->pix_fmt = AV_PIX_FMT_YUVJ420P;
  encoder->context->color_range = AVCOL_RANGE_JPEG;
  encoder->context->time_base = (AVRational){1, 25};
  encoder->context->flags |= AV_CODEC_FLAG_QSCALE;
  encoder->context->thread_count = 1;
  if (avcodec_open2(encoder->context, codec, NULL) < 0) return -1;
  encoder->frame->format = AV_PIX_FMT_YUVJ420P;
  encoder->frame->color_range = AVCOL_RANGE_JPEG;
  encoder->frame->width = width;
  encoder->frame->height = height;
  return av_frame_get_buffer(encoder->frame, 0) < 0 ? -1 : 0;
}

static void close_encoder(struct jpeg_encoder *encoder) {
  avcodec_free_context(&encoder->context);
  av_frame_free(&encoder->frame);
  av_packet_free(&encoder->packet);
}

static void fill_frame(const struct picture_source *source, AVFrame *frame) {
  for (int y = 0; y < frame->height; y += 2) {
    uint8_t *blue_row = frame->data[1] + y / 2 * frame->linesize[1];
    uint8_t *red_row = frame->data[2] + y / 2 * frame->linesize[2];
    for (int x = 0; x < frame->width; x += 2) {
      int sum[3] = {0, 0, 0};
      for (int i = 0; i < 4; i++) {
        int pixel[3];
        shrunk_pixel(source, x + i % 2, y + i / 2, pixel);
        frame->data[0][(y + i / 2) * frame->linesize[0] + x + i % 2] =
          clip((29 * pixel[0] + 150 * pixel[1] + 77 * pixel[2] + 128) >> 8);
        for (int colour = 0; colour < 3; colour++) sum[colour] += pixel[colour];
      }
      blue_row[x / 2] = clip(((128 * sum[0] - 85 * sum[1] - 43 * sum[2] + 512) >> 10) + 128);
      red_row[x / 2] = clip(((-21 * sum[0] - 107 * sum[1] + 128 * sum[2] + 512) >> 10) + 128);
    }
  }
}

static void shrunk_pixel(const struct picture_source *source, int x, int y, int out[3]) {
  const int right_share = x % 3 + 1;
  const int lower_share = y % 3 + 1;
  const size_t pitch = (size_t)source->width * PIXEL_BYTES;
  const uint8_t *upper = source->pixels + (size_t)(y / 3 * 4 + y % 3) * pitch +
    (size_t)(x / 3 * 4 + x % 3) * PIXEL_BYTES;
  const uint8_t *lower = upper + pitch;
  for (int i = 0; i < 3; i++) {
    const int above = upper[i] * (4 - right_share) + upper[i + PIXEL_BYTES] * right_share;
    const int below = lower[i] * (4 - right_share) + lower[i + PIXEL_BYTES] * right_share;
    out[i] = (above * (4 - lower_share) + below * lower_share + 8) >> 4;
  }
}

static size_t encode_at(struct jpeg_encoder *encoder, int quality, uint8_t *jpeg, size_t limit) {
  encoder->frame->quality = quality * FF_QP2LAMBDA;
  encoder->frame->pict_type = AV_PICTURE_TYPE_I;
  encoder->frame->pts++;
  if (avcodec_send_frame(encoder->context, encoder->frame) < 0) return 0;
  if (avcodec_receive_packet(encoder->context, encoder->packet) < 0) return 0;
  const size_t length = encoder->packet->size > 0 ? (size_t)encoder->packet->size : 0;
  const int fits = length && length <= limit;
  if (fits) memcpy(jpeg, encoder->packet->data, length);
  av_packet_unref(encoder->packet);
  return fits ? length : 0;
}

static uint8_t clip(int value) {
  return (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value);
}

#include <stdlib.h>
#include <string.h>
#include <libavcodec/avcodec.h>
#include "small_picture.h"
#include "../../freetvboxd/recording_pictures_file.h"

#define WIDTH PICTURES_WIDTH
#define HEIGHT PICTURES_HEIGHT
#define HD_HEIGHT 720
#define INTERLACED_HEIGHT 400

struct area {
  int left;
  int top;
  int width;
  int height;
};

struct plane {
  const uint8_t *data;
  int pitch;
  int width;
  int height;
  int line_step;
};

struct colour_rule {
  int red_v;
  int green_u;
  int green_v;
  int blue_u;
};

struct small_picture_encoder {
  AVCodecContext *context;
  AVFrame *frame;
  AVPacket *packet;
  uint8_t rgb[HEIGHT][WIDTH][3];
};

static const struct colour_rule standard_colour = {409, 100, 208, 516};
static const struct colour_rule high_definition_colour = {459, 55, 136, 541};
static const int qualities[] = {4, 9, 20};

static struct area shape_area(const AVFrame *frame);
static void shrink(const AVFrame *frame, uint8_t rgb[HEIGHT][WIDTH][3]);
static int average(const struct plane *plane, int x, int y, const struct area *area);
static void fill_frame(uint8_t rgb[HEIGHT][WIDTH][3], AVFrame *frame);
static int encode_at(struct small_picture_encoder *encoder, int quality, uint8_t *bytes,
  int limit);
static int clip(int value);

struct small_picture_encoder *small_picture_encoder_open(void) {
  const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
  struct small_picture_encoder *encoder = calloc(1, sizeof *encoder);
  if (!codec || !encoder) return NULL;
  encoder->context = avcodec_alloc_context3(codec);
  encoder->frame = av_frame_alloc();
  encoder->packet = av_packet_alloc();
  if (!encoder->context || !encoder->frame || !encoder->packet) return NULL;
  encoder->context->width = WIDTH;
  encoder->context->height = HEIGHT;
  encoder->context->pix_fmt = AV_PIX_FMT_YUVJ420P;
  encoder->context->color_range = AVCOL_RANGE_JPEG;
  encoder->context->time_base = (AVRational){1, 25};
  encoder->context->flags |= AV_CODEC_FLAG_QSCALE;
  encoder->context->thread_count = 1;
  if (avcodec_open2(encoder->context, codec, NULL) < 0) return NULL;
  encoder->frame->format = AV_PIX_FMT_YUVJ420P;
  encoder->frame->color_range = AVCOL_RANGE_JPEG;
  encoder->frame->width = WIDTH;
  encoder->frame->height = HEIGHT;
  return av_frame_get_buffer(encoder->frame, 0) < 0 ? NULL : encoder;
}

int small_picture_encode(struct small_picture_encoder *encoder, const AVFrame *frame,
  uint8_t *bytes, int limit) {
  shrink(frame, encoder->rgb);
  for (size_t i = 0; i < sizeof qualities / sizeof qualities[0]; i++) {
    if (av_frame_make_writable(encoder->frame) < 0) return 0;
    fill_frame(encoder->rgb, encoder->frame);
    const int length = encode_at(encoder, qualities[i], bytes, limit);
    if (length) return length;
  }
  return 0;
}

static struct area shape_area(const AVFrame *frame) {
  const AVRational pixel = frame->sample_aspect_ratio;
  const int known = pixel.num > 0 && pixel.den > 0;
  const int64_t across = (int64_t)frame->width * (known ? pixel.num : 1);
  const int64_t down = (int64_t)frame->height * (known ? pixel.den : 1);
  if (!known && frame->height < HD_HEIGHT) return (struct area){0, 0, WIDTH, HEIGHT};
  const int64_t fitted_width = across * HEIGHT / down;
  const int64_t fitted_height = down * WIDTH / across;
  if (llabs(fitted_width - WIDTH) <= WIDTH / 40) return (struct area){0, 0, WIDTH, HEIGHT};
  const int width = fitted_width < WIDTH ? (int)fitted_width : WIDTH;
  const int height = fitted_width < WIDTH ? HEIGHT : (int)fitted_height;
  const int kept_width = width > 16 ? width : 16;
  const int kept_height = height > 16 ? height : 16;
  return (struct area){(WIDTH - kept_width) / 2, (HEIGHT - kept_height) / 2, kept_width,
    kept_height};
}

static void shrink(const AVFrame *frame, uint8_t rgb[HEIGHT][WIDTH][3]) {
  const struct colour_rule *rule = frame->height >= HD_HEIGHT
    ? &high_definition_colour
    : &standard_colour;
  const struct area area = shape_area(frame);
  const int step = frame->height >= INTERLACED_HEIGHT ? 2 : 1;
  const struct plane light = {frame->data[0], frame->linesize[0], frame->width, frame->height,
    step};
  const struct plane blue = {frame->data[1], frame->linesize[1], frame->width / 2,
    frame->height / 2, step};
  const struct plane red = {frame->data[2], frame->linesize[2], frame->width / 2,
    frame->height / 2, step};
  memset(rgb, 0, sizeof(uint8_t[HEIGHT][WIDTH][3]));
  for (int y = 0; y < area.height; y++) {
    for (int x = 0; x < area.width; x++) {
      const int c = 298 * (average(&light, x, y, &area) - 16) + 128;
      const int u = average(&blue, x, y, &area) - 128;
      const int v = average(&red, x, y, &area) - 128;
      uint8_t *pixel = rgb[area.top + y][area.left + x];
      pixel[0] = (uint8_t)clip((c + rule->red_v * v) >> 8);
      pixel[1] = (uint8_t)clip((c - rule->green_u * u - rule->green_v * v) >> 8);
      pixel[2] = (uint8_t)clip((c + rule->blue_u * u) >> 8);
    }
  }
}

static int average(const struct plane *plane, int x, int y, const struct area *area) {
  const int left = x * plane->width / area->width;
  const int right = (x + 1) * plane->width / area->width;
  const int top = y * plane->height / area->height / plane->line_step * plane->line_step;
  const int bottom = (y + 1) * plane->height / area->height;
  unsigned sum = 0;
  unsigned count = 0;
  int line = top;
  do {
    const uint8_t *row = plane->data + line * plane->pitch;
    int column = left;
    do {
      sum += row[column++];
      count++;
    } while (column < right);
    line += plane->line_step;
  } while (line < bottom);
  return (int)(sum / count);
}

static void fill_frame(uint8_t rgb[HEIGHT][WIDTH][3], AVFrame *frame) {
  for (int y = 0; y < HEIGHT; y++) {
    uint8_t *light = frame->data[0] + y * frame->linesize[0];
    for (int x = 0; x < WIDTH; x++) {
      const uint8_t *pixel = rgb[y][x];
      light[x] = (uint8_t)((77 * pixel[0] + 150 * pixel[1] + 29 * pixel[2] + 128) >> 8);
    }
  }
  for (int y = 0; y < HEIGHT / 2; y++) {
    uint8_t *blue = frame->data[1] + y * frame->linesize[1];
    uint8_t *red = frame->data[2] + y * frame->linesize[2];
    for (int x = 0; x < WIDTH / 2; x++) {
      int sum[3] = {0, 0, 0};
      for (int i = 0; i < 4; i++) {
        const uint8_t *pixel = rgb[y * 2 + i / 2][x * 2 + i % 2];
        for (int channel = 0; channel < 3; channel++) sum[channel] += pixel[channel];
      }
      blue[x] = (uint8_t)clip(((-43 * sum[0] - 85 * sum[1] + 128 * sum[2] + 512) >> 10) + 128);
      red[x] = (uint8_t)clip(((128 * sum[0] - 107 * sum[1] - 21 * sum[2] + 512) >> 10) + 128);
    }
  }
}

static int encode_at(struct small_picture_encoder *encoder, int quality, uint8_t *bytes,
  int limit) {
  encoder->frame->quality = quality * FF_QP2LAMBDA;
  encoder->frame->pict_type = AV_PICTURE_TYPE_I;
  encoder->frame->pts++;
  if (avcodec_send_frame(encoder->context, encoder->frame) < 0) return 0;
  if (avcodec_receive_packet(encoder->context, encoder->packet) < 0) return 0;
  const int length = encoder->packet->size;
  const int fits = length > 0 && length <= limit;
  if (fits) memcpy(bytes, encoder->packet->data, (size_t)length);
  av_packet_unref(encoder->packet);
  return fits ? length : 0;
}

static int clip(int value) {
  return value < 0 ? 0 : value > 255 ? 255 : value;
}

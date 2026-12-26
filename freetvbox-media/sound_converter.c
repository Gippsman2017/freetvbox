#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include "sound_converter.h"

#define OUTPUT_RATE 48000
#define STEREO_BITS 320000
#define SURROUND_BITS 448000
#define GAP_SAMPLES (OUTPUT_RATE / 10)
#define BAD_PACKET_LIMIT 200

struct sound_converter {
  AVCodecContext *decoder;
  AVCodecContext *encoder;
  SwrContext *resampler;
  AVAudioFifo *waiting;
  AVFrame *decoded;
  AVFrame *encoded;
  AVPacket *packet;
  AVRational time_base;
  int64_t next_sample;
  int clock_known;
  int bad_packets;
};

static int open_decoder(struct sound_converter *converter, const AVCodecParameters *from);
static int open_encoder(struct sound_converter *converter, int with_picture);
static int take_frame(struct sound_converter *converter);
static int set_up_resampler(struct sound_converter *converter);
static int encode_waiting(struct sound_converter *converter, sound_converter_packet deliver,
  void *context);
static void follow_clock(struct sound_converter *converter);

struct sound_converter *sound_converter_open(const AVCodecParameters *from,
  AVRational time_base, int with_picture) {
  struct sound_converter *converter = av_mallocz(sizeof *converter);
  if (!converter) return NULL;
  converter->time_base = time_base;
  converter->decoded = av_frame_alloc();
  converter->encoded = av_frame_alloc();
  converter->packet = av_packet_alloc();
  const int ready = converter->decoded && converter->encoded && converter->packet &&
    !open_decoder(converter, from) && !open_encoder(converter, with_picture);
  if (!ready) sound_converter_close(&converter);
  return converter;
}

const AVCodecContext *sound_converter_output(const struct sound_converter *converter) {
  return converter->encoder;
}

int sound_converter_take(struct sound_converter *converter, const AVPacket *packet,
  sound_converter_packet deliver, void *context) {
  if (avcodec_send_packet(converter->decoder, packet) < 0) {
    return ++converter->bad_packets > BAD_PACKET_LIMIT ? AVERROR_INVALIDDATA : 0;
  }
  while (!avcodec_receive_frame(converter->decoder, converter->decoded)) {
    converter->bad_packets = 0;
    const int failed = take_frame(converter);
    av_frame_unref(converter->decoded);
    if (failed < 0) return failed;
    const int result = encode_waiting(converter, deliver, context);
    if (result < 0) return result;
  }
  return 0;
}

void sound_converter_close(struct sound_converter **converter) {
  struct sound_converter *closing = *converter;
  if (!closing) return;
  avcodec_free_context(&closing->decoder);
  avcodec_free_context(&closing->encoder);
  swr_free(&closing->resampler);
  if (closing->waiting) av_audio_fifo_free(closing->waiting);
  av_frame_free(&closing->decoded);
  av_frame_free(&closing->encoded);
  av_packet_free(&closing->packet);
  av_freep(converter);
}

static int open_decoder(struct sound_converter *converter, const AVCodecParameters *from) {
  const AVCodec *codec = avcodec_find_decoder(from->codec_id);
  converter->decoder = codec ? avcodec_alloc_context3(codec) : NULL;
  if (!converter->decoder) return -1;
  if (avcodec_parameters_to_context(converter->decoder, from) < 0) return -1;
  converter->decoder->pkt_timebase = converter->time_base;
  return avcodec_open2(converter->decoder, codec, NULL) < 0;
}

static int open_encoder(struct sound_converter *converter, int with_picture) {
  const AVCodec *codec = avcodec_find_encoder(with_picture ? AV_CODEC_ID_EAC3 : AV_CODEC_ID_MP2);
  converter->encoder = codec ? avcodec_alloc_context3(codec) : NULL;
  if (!converter->encoder) return -1;
  AVCodecContext *encoder = converter->encoder;
  const int surround = with_picture && converter->decoder->ch_layout.nb_channels > 2;
  encoder->sample_rate = OUTPUT_RATE;
  encoder->sample_fmt = with_picture ? AV_SAMPLE_FMT_FLTP : AV_SAMPLE_FMT_S16;
  encoder->bit_rate = surround ? SURROUND_BITS : STEREO_BITS;
  encoder->time_base = (AVRational){1, OUTPUT_RATE};
  encoder->ch_layout = surround
    ? (AVChannelLayout)AV_CHANNEL_LAYOUT_5POINT1
    : (AVChannelLayout)AV_CHANNEL_LAYOUT_STEREO;
  if (avcodec_open2(encoder, codec, NULL) < 0) return -1;
  converter->waiting = av_audio_fifo_alloc(encoder->sample_fmt, encoder->ch_layout.nb_channels,
    OUTPUT_RATE);
  AVFrame *frame = converter->encoded;
  frame->nb_samples = encoder->frame_size;
  frame->format = encoder->sample_fmt;
  frame->sample_rate = OUTPUT_RATE;
  if (av_channel_layout_copy(&frame->ch_layout, &encoder->ch_layout) < 0) return -1;
  return !converter->waiting || av_frame_get_buffer(frame, 0) < 0;
}

static int take_frame(struct sound_converter *converter) {
  AVChannelLayout *layout = &converter->decoded->ch_layout;
  if (layout->order == AV_CHANNEL_ORDER_UNSPEC) {
    av_channel_layout_default(layout, layout->nb_channels);
  }
  if (!converter->resampler && set_up_resampler(converter)) return AVERROR_INVALIDDATA;
  AVFrame *decoded = converter->decoded;
  follow_clock(converter);
  AVFrame *changed = av_frame_alloc();
  if (!changed) return AVERROR(ENOMEM);
  changed->sample_rate = OUTPUT_RATE;
  changed->format = converter->encoder->sample_fmt;
  av_channel_layout_copy(&changed->ch_layout, &converter->encoder->ch_layout);
  int result = swr_convert_frame(converter->resampler, changed, decoded);
  if (result == AVERROR_INPUT_CHANGED) {
    swr_free(&converter->resampler);
    result = set_up_resampler(converter)
      ? AVERROR_INVALIDDATA
      : swr_convert_frame(converter->resampler, changed, decoded);
  }
  if (result >= 0) {
    result = av_audio_fifo_write(converter->waiting, (void **)changed->extended_data,
      changed->nb_samples);
  }
  av_frame_free(&changed);
  return result < 0 ? result : 0;
}

static void follow_clock(struct sound_converter *converter) {
  const int64_t stamp = converter->decoded->best_effort_timestamp;
  if (stamp == AV_NOPTS_VALUE) return;
  const int64_t sample = av_rescale_q(stamp, converter->time_base, (AVRational){1, OUTPUT_RATE});
  const int64_t expected = converter->next_sample + av_audio_fifo_size(converter->waiting);
  if (converter->clock_known && llabs(sample - expected) < GAP_SAMPLES) return;
  av_audio_fifo_reset(converter->waiting);
  converter->next_sample = sample;
  converter->clock_known = 1;
}

static int set_up_resampler(struct sound_converter *converter) {
  const AVFrame *decoded = converter->decoded;
  const AVCodecContext *encoder = converter->encoder;
  const int failed = swr_alloc_set_opts2(&converter->resampler, &encoder->ch_layout,
    encoder->sample_fmt, OUTPUT_RATE, &decoded->ch_layout, decoded->format, decoded->sample_rate,
    0, NULL);
  return failed < 0 || swr_init(converter->resampler) < 0;
}

static int encode_waiting(struct sound_converter *converter, sound_converter_packet deliver,
  void *context) {
  AVFrame *frame = converter->encoded;
  while (av_audio_fifo_size(converter->waiting) >= frame->nb_samples) {
    if (av_frame_make_writable(frame) < 0) return AVERROR(ENOMEM);
    av_audio_fifo_read(converter->waiting, (void **)frame->extended_data, frame->nb_samples);
    frame->pts = converter->next_sample;
    converter->next_sample += frame->nb_samples;
    int result = avcodec_send_frame(converter->encoder, frame);
    while (result >= 0 && !avcodec_receive_packet(converter->encoder, converter->packet)) {
      converter->packet->time_base = converter->encoder->time_base;
      result = deliver(context, converter->packet);
      av_packet_unref(converter->packet);
    }
    if (result < 0) return result;
  }
  return 0;
}

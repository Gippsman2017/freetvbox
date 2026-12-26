#include <stdlib.h>
#include <string.h>
#include <libavutil/avutil.h>
#include <libavutil/mathematics.h>
#include "sound_groups.h"

#define SAMPLES_PER_FRAME 1536

static int follows(const struct sound_groups *groups, const AVPacket *packet);
static int64_t length_of(const struct sound_groups *groups, int frames);
static int append(AVPacket *waiting, const AVPacket *packet);

int sound_groups_open(struct sound_groups *groups, int sample_rate, AVRational time_base) {
  *groups = (struct sound_groups){av_packet_alloc(), time_base, sample_rate, 0};
  return groups->waiting ? 0 : -1;
}

int sound_groups_take(struct sound_groups *groups, const AVPacket *packet,
  sound_groups_packet deliver, void *context) {
  int result = 0;
  if (groups->frames && !follows(groups, packet)) {
    result = sound_groups_finish(groups, deliver, context);
  }
  if (result < 0) return result;
  result = groups->frames ? append(groups->waiting, packet)
    : av_packet_ref(groups->waiting, packet);
  if (result < 0) return result;
  if (++groups->frames < SOUND_GROUP_FRAMES) return 0;
  return sound_groups_finish(groups, deliver, context);
}

int sound_groups_finish(struct sound_groups *groups, sound_groups_packet deliver, void *context) {
  if (!groups->frames) return 0;
  groups->frames = 0;
  const int result = deliver(context, groups->waiting);
  av_packet_unref(groups->waiting);
  return result;
}

void sound_groups_close(struct sound_groups *groups) {
  av_packet_free(&groups->waiting);
  groups->frames = 0;
}

static int follows(const struct sound_groups *groups, const AVPacket *packet) {
  if (packet->pts == AV_NOPTS_VALUE) return 1;
  if (groups->waiting->pts == AV_NOPTS_VALUE) return 0;
  const int64_t expected = groups->waiting->pts + length_of(groups, groups->frames);
  return llabs(packet->pts - expected) <= length_of(groups, 1) / 2;
}

static int64_t length_of(const struct sound_groups *groups, int frames) {
  return av_rescale_q((int64_t)frames * SAMPLES_PER_FRAME, (AVRational){1, groups->sample_rate},
    groups->time_base);
}

static int append(AVPacket *waiting, const AVPacket *packet) {
  const int used = waiting->size;
  const int result = av_grow_packet(waiting, packet->size);
  if (result < 0) return result;
  memcpy(waiting->data + used, packet->data, (size_t)packet->size);
  waiting->duration += packet->duration;
  return 0;
}
